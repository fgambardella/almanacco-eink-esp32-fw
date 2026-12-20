// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "ntp_client.h"

#include <Arduino.h>
#include <esp_timer.h>
#include <lwip/sockets.h>
#include <string.h>
#include <sys/time.h>

#include "board_pins.h"
#include "connectivity_check.h"

namespace ntp_client {

namespace {

constexpr int64_t kUs = 1000000LL;

// Secondi tra l'inizio dell'era NTP (1/1/1900) e quello dell'ora Unix
// (1/1/1970): 70 anni, 17 dei quali bisestili (RFC 5905, Figura 4).
constexpr int64_t kNtpToUnixS = 2208988800LL;

// Durata di un'era NTP: i secondi stanno su 32 bit.
constexpr int64_t kEraS = 1LL << 32;

// Campi del pacchetto (RFC 5905, §7.3), come posizione del primo byte.
constexpr size_t kOffsetFlags = 0;         // indicatore di salto, versione, modalità
constexpr size_t kOffsetStratum = 1;
constexpr size_t kOffsetReferenceId = 12;  // con strato 0: codice kiss-o'-death
constexpr size_t kOffsetOrigin = 24;
constexpr size_t kOffsetTransmit = 40;

// Valori dei campi del primo byte.
constexpr uint8_t kLeapUnsynchronized = 3;  // "orologio non sincronizzato"
constexpr uint8_t kVersion = 4;
constexpr uint8_t kModeClient = 3;
constexpr uint8_t kModeServer = 4;
constexpr uint8_t kMaxStratum = 15;  // 16 vuol dire "non sincronizzato"

// Una risposta NTP con campi di estensione o autenticazione può superare i
// 48 byte: ci servono solo i primi, il resto viene ignorato.
constexpr size_t kReceiveBufferSize = 128;

// I campi del pacchetto sono in ordine di rete (big-endian).
uint32_t readBe32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

void writeBe32(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v >> 24);
  p[1] = static_cast<uint8_t>(v >> 16);
  p[2] = static_cast<uint8_t>(v >> 8);
  p[3] = static_cast<uint8_t>(v);
}

Timestamp readTimestamp(const uint8_t* p) {
  return Timestamp{readBe32(p), readBe32(p + 4)};
}

// Tempo rimasto per un passo (nome o risposta) del tentativo in corso: al
// massimo NTP_SERVER_TIMEOUT_MS, e mai oltre il tetto complessivo.
uint32_t stepTimeoutMs(uint32_t syncStartMs) {
  const uint32_t elapsed = millis() - syncStartMs;
  if (elapsed >= NTP_SYNC_MAX_MS) {
    return 0;
  }
  const uint32_t left = NTP_SYNC_MAX_MS - elapsed;
  return left < NTP_SERVER_TIMEOUT_MS ? left : NTP_SERVER_TIMEOUT_MS;
}

// Un tentativo con un server: nome, richiesta, risposta. true se la
// risposta è valida; in quel caso riempie utcUs e monoUs di r.
bool queryServer(const char* host, uint32_t syncStartMs, QueryResult& r) {
  // 1. Nome del server, con lo stesso client DNS della prova di connettività.
  const uint32_t dnsStart = millis();
  uint32_t addr = 0;
  if (!connectivity_check::resolveName(host, stepTimeoutMs(syncStartMs), false, &addr)) {
    Serial.printf("NTP: %s: nome non risolto (%lu ms)\n", host,
                  static_cast<unsigned long>(millis() - dnsStart));
    return false;
  }
  const String ip = IPAddress(addr).toString();

  // 2. Richiesta. Il socket UDP non si lega a una porta: lwIP gli assegna
  //    una porta locale libera al primo invio.
  const int sock = lwip_socket(AF_INET, SOCK_DGRAM, 0);
  if (sock < 0) {
    Serial.printf("NTP: %s -> %s: socket UDP non disponibile\n", host, ip.c_str());
    return false;
  }
  struct sockaddr_in server = {};
  server.sin_family = AF_INET;
  server.sin_port = htons(NTP_PORT);
  server.sin_addr.s_addr = addr;

  // Timestamp di trasmissione: l'ora interna, come chiede la RFC 4330 (§5).
  // Il server lo ricopia nel timestamp di origine della risposta: è così
  // che riconosciamo la risposta a QUESTA richiesta (§3.2). Non serve che
  // l'ora sia giusta (dopo un RESET è il 1970).
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  const Timestamp sent =
      fromUnixUs(static_cast<int64_t>(tv.tv_sec) * kUs + static_cast<int64_t>(tv.tv_usec));
  uint8_t request[kPacketSize];
  buildRequest(request, sent);

  // L'andata e ritorno si misura con il timer monotono esp_timer (dal quarzo
  // da 40 MHz): l'ora interna potrebbe cambiare nel frattempo, il timer no.
  const int64_t sendMonoUs = esp_timer_get_time();
  const int sentLen = lwip_sendto(sock, request, sizeof(request), 0,
                                  reinterpret_cast<const struct sockaddr*>(&server), sizeof(server));
  if (sentLen != static_cast<int>(sizeof(request))) {
    lwip_close(sock);
    Serial.printf("NTP: %s -> %s: invio non riuscito\n", host, ip.c_str());
    return false;
  }

  // 3. Attesa della risposta, al massimo NTP_SERVER_TIMEOUT_MS: recvfrom()
  //    resta in attesa con il timeout di ricezione del socket e ritorna
  //    appena arriva un pacchetto, quindi l'istante di arrivo è preciso,
  //    senza attese a passi fissi.
  const uint32_t waitMs = stepTimeoutMs(syncStartMs);
  struct timeval wait;
  wait.tv_sec = static_cast<time_t>(waitMs / 1000);
  wait.tv_usec = static_cast<suseconds_t>((waitMs % 1000) * 1000);
  uint8_t buffer[kReceiveBufferSize];
  struct sockaddr_in from = {};
  socklen_t fromLen = sizeof(from);
  int len = -1;
  if (waitMs > 0 && lwip_setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait)) == 0) {
    len = lwip_recvfrom(sock, buffer, sizeof(buffer), 0, reinterpret_cast<struct sockaddr*>(&from),
                        &fromLen);
  }
  const int64_t recvMonoUs = esp_timer_get_time();
  lwip_close(sock);
  if (len < 0) {
    // Timeout scaduto (o, raramente, errore del socket): nessuna risposta.
    Serial.printf("NTP: %s -> %s: nessuna risposta entro %lu ms\n", host, ip.c_str(),
                  static_cast<unsigned long>(waitMs));
    return false;
  }

  // 4. Validazione (§3.2): prima il mittente, poi il contenuto.
  if (from.sin_addr.s_addr != addr || from.sin_port != htons(NTP_PORT)) {
    Serial.printf("NTP: %s -> %s: risposta scartata (mittente diverso dal server)\n", host,
                  ip.c_str());
    return false;
  }
  const Reply reply = parseReply(buffer, static_cast<size_t>(len), sent);
  if (reply.verdict == Verdict::kKissOfDeath) {
    if (reply.kissCode[0] != '\0') {
      Serial.printf("NTP: %s -> %s: kiss-o'-death %s\n", host, ip.c_str(), reply.kissCode);
    } else {
      Serial.printf("NTP: %s -> %s: kiss-o'-death (codice non stampabile)\n", host, ip.c_str());
    }
    return false;
  }
  if (reply.verdict != Verdict::kOk) {
    Serial.printf("NTP: %s -> %s: risposta scartata (%s)\n", host, ip.c_str(),
                  verdictText(reply.verdict));
    return false;
  }

  // 5. Ora all'arrivo della risposta: il server l'ha scritta alla partenza,
  //    che stimiamo a metà dell'andata e ritorno (percorsi di andata e di
  //    ritorno di durata simile). L'errore è al massimo metà dell'andata e
  //    ritorno, poche decine di millisecondi: la specifica chiede i decimi.
  const int64_t rttUs = recvMonoUs - sendMonoUs;
  r.utcUs = toUnixUs(reply.transmit) + rttUs / 2;
  r.monoUs = recvMonoUs;
  Serial.printf("NTP: %s -> %s, strato %u, andata e ritorno %ld ms\n", host, ip.c_str(),
                static_cast<unsigned>(reply.stratum), static_cast<long>((rttUs + 500) / 1000));
  return true;
}

}  // namespace

Timestamp fromUnixUs(int64_t unixUs) {
  // L'ora interna non è mai prima del 1970: le divisioni intere arrotondano
  // verso il basso come serve.
  const int64_t unixS = unixUs / kUs;
  const int64_t restUs = unixUs % kUs;
  Timestamp t;
  // Il troncamento a 32 bit è la regola delle ere: dal 7/2/2036 i secondi
  // ripartono da zero.
  t.seconds = static_cast<uint32_t>(unixS + kNtpToUnixS);
  t.fraction = static_cast<uint32_t>((static_cast<uint64_t>(restUs) << 32) / kUs);
  return t;
}

int64_t toUnixUs(const Timestamp& t) {
  // Bit più significativo a zero: il contatore è ripartito, siamo nell'era
  // successiva (dal 7/2/2036 06:28:16 UTC). Vale fino al 2104, ben oltre la
  // vita della cornice.
  const int64_t era = (t.seconds & 0x80000000UL) != 0 ? 0 : 1;
  const int64_t unixS = static_cast<int64_t>(t.seconds) + era * kEraS - kNtpToUnixS;
  const int64_t fracUs = static_cast<int64_t>((static_cast<uint64_t>(t.fraction) * kUs) >> 32);
  return unixS * kUs + fracUs;
}

void buildRequest(uint8_t* packet, const Timestamp& transmit) {
  memset(packet, 0, kPacketSize);
  // Primo byte: indicatore di salto 0 (nessun avviso), versione 4,
  // modalità 3 (client). Tutti gli altri campi a zero (RFC 4330, §5),
  // tranne il timestamp di trasmissione.
  packet[kOffsetFlags] = static_cast<uint8_t>((0 << 6) | (kVersion << 3) | kModeClient);
  writeBe32(packet + kOffsetTransmit, transmit.seconds);
  writeBe32(packet + kOffsetTransmit + 4, transmit.fraction);
}

Reply parseReply(const uint8_t* data, size_t len, const Timestamp& sent) {
  Reply r;
  if (len < kPacketSize) {
    r.verdict = Verdict::kTooShort;
    return r;
  }
  const uint8_t flags = data[kOffsetFlags];
  const uint8_t leap = flags >> 6;
  const uint8_t version = (flags >> 3) & 0x07;
  const uint8_t mode = flags & 0x07;
  r.stratum = data[kOffsetStratum];
  r.transmit = readTimestamp(data + kOffsetTransmit);

  if (mode != kModeServer) {
    r.verdict = Verdict::kNotServer;
    return r;
  }
  if (version != 3 && version != 4) {
    r.verdict = Verdict::kBadVersion;
    return r;
  }
  // Strato 0 prima dell'indicatore di salto: un kiss-o'-death di solito ha
  // anche l'indicatore "non sincronizzato", ma va riconosciuto come tale
  // per stamparne il codice (RFC 5905, §7.4).
  if (r.stratum == 0) {
    r.verdict = Verdict::kKissOfDeath;
    bool printable = true;
    for (size_t i = 0; i < 4; ++i) {
      const uint8_t c = data[kOffsetReferenceId + i];
      printable = printable && c >= 0x20 && c <= 0x7E;
    }
    if (printable) {
      memcpy(r.kissCode, data + kOffsetReferenceId, 4);
      r.kissCode[4] = '\0';
    }
    return r;
  }
  if (leap == kLeapUnsynchronized) {
    r.verdict = Verdict::kUnsynchronized;
    return r;
  }
  if (r.stratum > kMaxStratum) {
    r.verdict = Verdict::kBadStratum;
    return r;
  }
  // Il server ricopia nel timestamp di origine quello di trasmissione della
  // richiesta: se non coincide, la risposta è vecchia (di una richiesta
  // precedente) o non richiesta.
  if (!(readTimestamp(data + kOffsetOrigin) == sent)) {
    r.verdict = Verdict::kOriginMismatch;
    return r;
  }
  if (r.transmit.seconds == 0 && r.transmit.fraction == 0) {
    r.verdict = Verdict::kZeroTransmit;
    return r;
  }
  r.verdict = Verdict::kOk;
  return r;
}

const char* verdictText(Verdict verdict) {
  switch (verdict) {
    case Verdict::kOk: return "valida";
    case Verdict::kTooShort: return "meno di 48 byte";
    case Verdict::kNotServer: return "modalita' diversa da server";
    case Verdict::kBadVersion: return "versione diversa da 3 o 4";
    case Verdict::kKissOfDeath: return "kiss-o'-death";
    case Verdict::kUnsynchronized: return "server non sincronizzato";
    case Verdict::kBadStratum: return "strato oltre 15";
    case Verdict::kOriginMismatch: return "origine diversa dalla richiesta";
    case Verdict::kZeroTransmit: return "timestamp di trasmissione a zero";
  }
  return "?";
}

QueryResult query() {
  QueryResult r;
  const uint32_t start = millis();
  // Una sola richiesta per server, inviata subito; il server di riserva una
  // volta sola, se il principale non va (§3.1).
  static constexpr const char* kServers[] = {NTP_SERVER_PRIMARY, NTP_SERVER_BACKUP};
  for (const char* host : kServers) {
    if (stepTimeoutMs(start) == 0) {
      Serial.printf("NTP: %s non interrogato, tetto di %lu ms raggiunto\n", host,
                    static_cast<unsigned long>(NTP_SYNC_MAX_MS));
      break;
    }
    if (queryServer(host, start, r)) {
      r.ok = true;
      break;
    }
  }
  r.durationMs = millis() - start;
  return r;
}

}  // namespace ntp_client
