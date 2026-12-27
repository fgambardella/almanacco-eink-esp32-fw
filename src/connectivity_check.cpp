// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "connectivity_check.h"

#include <Arduino.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <lwip/dns.h>
#include <lwip/tcpip.h>

#include <atomic>

#include "board_pins.h"

namespace connectivity_check {

namespace {

// --- Eventi del WiFi -------------------------------------------------------
//
// Gli eventi arrivano da un task di sistema, non da quello che esegue la
// prova: per questo le variabili condivise sono atomiche.

std::atomic<bool> g_listening{false};
std::atomic<uint32_t> g_connectedAt{0};  // millis() dell'associazione, 0 = non ancora
std::atomic<uint32_t> g_gotIpAt{0};      // millis() dell'indirizzo IP, 0 = non ancora
std::atomic<int> g_disconnectReason{0};  // primo motivo di disconnessione, 0 = nessuno

void onWifiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  if (!g_listening.load()) {
    return;
  }
  // millis() vale 0 solo nel primo millisecondo dall'avvio: usiamo almeno 1
  // perché 0 significa "evento non ancora arrivato".
  const uint32_t now = max<uint32_t>(millis(), 1);
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_CONNECTED:
      g_connectedAt.store(now);
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      g_gotIpAt.store(now);
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: {
      const int reason = info.wifi_sta_disconnected.reason;
      // WIFI_REASON_ASSOC_LEAVE è la disconnessione chiesta da noi stessi
      // (per esempio quella di un tentativo precedente, che può arrivare in
      // ritardo): non dice nulla sulla rete che stiamo provando.
      if (reason == WIFI_REASON_ASSOC_LEAVE) {
        break;
      }
      int expected = 0;
      g_disconnectReason.compare_exchange_strong(expected, reason);
      break;
    }
    default:
      break;
  }
}

void ensureEventHandler() {
  static bool registered = false;
  if (!registered) {
    WiFi.onEvent(onWifiEvent);
    registered = true;
  }
}

// Traduce il motivo di disconnessione di ESP-IDF nei tre casi della specifica.
Error classifyDisconnect(int reason) {
  switch (reason) {
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
      return Error::kNetworkNotFound;
    // Con WPA2 una password sbagliata fa fallire lo scambio di chiavi in
    // quattro passaggi (4-way handshake): il router smette di rispondere e
    // la cornice vede un timeout, non un rifiuto esplicito.
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE:
      return Error::kWrongPassword;
    default:
      return Error::kAssociationOther;
  }
}

const char* errorName(Error error) {
  switch (error) {
    case Error::kNone: return "nessuno";
    case Error::kNetworkNotFound: return "rete non trovata";
    case Error::kWrongPassword: return "password errata";
    case Error::kAssociationOther: return "associazione non riuscita";
    case Error::kAssociationTimeout: return "nessuna risposta dal router";
    case Error::kNoIpAddress: return "nessun indirizzo IP ricevuto";
    case Error::kDnsFailed: return "nome non risolto";
    case Error::kTlsFailed: return "errore TLS o di certificato";
    case Error::kUnexpectedStatus: return "risposta inattesa";
  }
  return "?";
}

void notify(StepCallback onStep, Step step) {
  if (onStep != nullptr) {
    onStep(step);
  }
}

// --- Passi 1 e 2: associazione e indirizzo IP -------------------------------

bool runWifiSteps(const char* ssid, const char* pass, Result& r) {
  ensureEventHandler();

  // Le credenziali le salva il nostro modulo settings, solo se funzionano:
  // senza persistent(false) ESP-IDF le scriverebbe anche nella propria area
  // della flash a ogni tentativo, comprese quelle sbagliate.
  WiFi.persistent(false);
  // Un solo tentativo: se il router rifiuta la password, riprovare da soli
  // allungherebbe l'attesa senza cambiare l'esito.
  WiFi.setAutoReconnect(false);

  g_connectedAt.store(0);
  g_gotIpAt.store(0);
  g_disconnectReason.store(0);
  g_listening.store(true);

  const uint32_t start = millis();
  // Password vuota = rete aperta: ESP-IDF vuole NULL, non una stringa vuota.
  WiFi.begin(ssid, (pass != nullptr && pass[0] != '\0') ? pass : nullptr);

  // Ci si ferma al primo rifiuto del router. Il core Arduino-ESP32, solo al
  // primo fallimento dopo l'avvio, riproverebbe da sé una volta: quel
  // tentativo viene annullato da WiFi.disconnect() in run(), così l'esito e
  // la durata non dipendono da quante prove sono già state fatte.
  //
  // Attesa con un solo timeout per i due passi (§5.5). Il ciclo controlla
  // ogni 10 ms: i tempi veri vengono dagli istanti salvati negli eventi.
  while (millis() - start < CHECK_WIFI_TIMEOUT_MS) {
    if (g_gotIpAt.load() != 0 || g_disconnectReason.load() != 0) {
      break;
    }
    delay(10);
  }
  g_listening.store(false);

  const uint32_t connectedAt = g_connectedAt.load();
  const uint32_t gotIpAt = g_gotIpAt.load();
  const int reason = g_disconnectReason.load();
  const uint32_t end = millis();

  // Passo 1.
  if (connectedAt == 0 || (gotIpAt == 0 && reason != 0)) {
    r.failedStep = Step::kAssociation;
    r.assocMs = end - start;
    r.wifiReason = reason;
    if (reason == 0) {
      r.error = Error::kAssociationTimeout;
    } else if (connectedAt != 0) {
      // Associata e poi scollegata prima dell'indirizzo: non è la password
      // (lo scambio di chiavi era riuscito), quindi "altro errore".
      r.error = Error::kAssociationOther;
    } else {
      r.error = classifyDisconnect(reason);
    }
    Serial.printf("Passo 1 (associazione): ERRORE %s (codice WiFi %d), %lu ms\n",
                  errorName(r.error), reason, static_cast<unsigned long>(r.assocMs));
    return false;
  }
  r.assocMs = connectedAt - start;
  r.channel = WiFi.channel();
  r.rssi = WiFi.RSSI();
  Serial.printf("Passo 1 (associazione): OK, %lu ms, canale %ld, segnale %ld dBm\n",
                static_cast<unsigned long>(r.assocMs), static_cast<long>(r.channel),
                static_cast<long>(r.rssi));

  // Passo 2.
  if (gotIpAt == 0) {
    r.failedStep = Step::kIpAddress;
    r.error = Error::kNoIpAddress;
    r.ipMs = end - connectedAt;
    Serial.printf("Passo 2 (indirizzo IP): ERRORE %s, %lu ms\n", errorName(r.error),
                  static_cast<unsigned long>(r.ipMs));
    return false;
  }
  r.ipMs = gotIpAt - connectedAt;
  Serial.printf("Passo 2 (indirizzo IP): OK, %lu ms, indirizzo %s\n",
                static_cast<unsigned long>(r.ipMs), WiFi.localIP().toString().c_str());
  return true;
}

// --- Passo 3: DNS ----------------------------------------------------------
//
// WiFi.hostByName() userebbe i tempi di ripetizione interni di lwIP (fino a
// una decina di secondi): chiamiamo direttamente il client DNS di lwIP, che
// risponde con una funzione di ritorno, e fissiamo noi il timeout.

std::atomic<uint32_t> g_dnsGeneration{0};
std::atomic<bool> g_dnsDone{false};
std::atomic<bool> g_dnsFound{false};
std::atomic<uint32_t> g_dnsAddr{0};

void onDnsFound(const char* /*name*/, const ip_addr_t* ipaddr, void* arg) {
  // Una risposta arrivata dopo il timeout di una prova precedente va ignorata.
  if (reinterpret_cast<uintptr_t>(arg) != g_dnsGeneration.load()) {
    return;
  }
  if (ipaddr != nullptr && IP_IS_V4(ipaddr)) {
    g_dnsAddr.store(ip_2_ip4(ipaddr)->addr);
    g_dnsFound.store(true);
  }
  g_dnsDone.store(true);
}

bool runDnsStep(Result& r) {
  const uint32_t start = millis();
  uint32_t addr = 0;
  // Svuotiamo la cache così il tempo misurato è quello di una vera
  // richiesta al server DNS, come sarà a ogni risveglio orario.
  const bool found = resolveName(CHECK_HOST, CHECK_DNS_TIMEOUT_MS, true, &addr);
  r.dnsMs = millis() - start;

  if (!found) {
    r.failedStep = Step::kDns;
    r.error = Error::kDnsFailed;
    Serial.printf("Passo 3 (DNS): ERRORE %s %s, %lu ms\n", errorName(r.error), CHECK_HOST,
                  static_cast<unsigned long>(r.dnsMs));
    return false;
  }
  Serial.printf("Passo 3 (DNS): OK, %lu ms, %s -> %s\n", static_cast<unsigned long>(r.dnsMs),
                CHECK_HOST, IPAddress(addr).toString().c_str());
  return true;
}

// --- Passo 4: HTTPS --------------------------------------------------------

bool runHttpsStep(Result& r) {
  const uint32_t start = millis();
  NetworkClientSecure client;
  // Verifica del certificato con il bundle di certificati radice incluso nel
  // core (CONFIG_MBEDTLS_CERTIFICATE_BUNDLE, elenco completo di Mozilla).
  // Disattivare la verifica è vietato dalla specifica (§5.5).
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout((CHECK_HTTPS_TIMEOUT_MS + 999) / 1000);

  if (!client.connect(CHECK_HOST, CHECK_HTTPS_PORT, CHECK_HTTPS_TIMEOUT_MS)) {
    char text[100] = {};
    r.tlsError = client.lastError(text, sizeof(text));
    r.httpsMs = millis() - start;
    r.failedStep = Step::kHttps;
    r.error = Error::kTlsFailed;
    Serial.printf("Passo 4 (HTTPS): ERRORE %s (codice %d: %s), %lu ms\n", errorName(r.error),
                  r.tlsError, text, static_cast<unsigned long>(r.httpsMs));
    return false;
  }

  // Richiesta minima: ci interessa solo la riga di stato della risposta.
  client.printf("GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: Almanacco\r\nConnection: close\r\n\r\n",
                CHECK_PATH, CHECK_HOST);

  // Legge la prima riga ("HTTP/1.1 204 No Content") entro il timeout del passo.
  String statusLine;
  bool lineComplete = false;
  while (!lineComplete && millis() - start < CHECK_HTTPS_TIMEOUT_MS) {
    while (client.available() > 0) {
      const char c = static_cast<char>(client.read());
      if (c == '\n' || statusLine.length() > 64) {
        lineComplete = true;
        break;
      }
      statusLine += c;
    }
    if (!lineComplete) {
      if (!client.connected()) {
        break;
      }
      delay(5);
    }
  }
  client.stop();
  r.httpsMs = millis() - start;

  // Il codice è il numero dopo il primo spazio ("HTTP/1.1 204 No Content").
  // Niente sscanf(): porterebbe nel firmware circa 9 kB di libreria.
  int status = 0;
  if (statusLine.startsWith("HTTP/")) {
    const int space = statusLine.indexOf(' ');
    if (space > 0) {
      status = statusLine.substring(space + 1).toInt();
    }
  }
  r.httpStatus = status;
  if (status != CHECK_EXPECTED_STATUS) {
    r.failedStep = Step::kHttps;
    r.error = Error::kUnexpectedStatus;
    Serial.printf("Passo 4 (HTTPS): ERRORE %s (codice HTTP %d, atteso %d), %lu ms\n",
                  errorName(r.error), status, CHECK_EXPECTED_STATUS,
                  static_cast<unsigned long>(r.httpsMs));
    return false;
  }
  Serial.printf("Passo 4 (HTTPS): OK, %lu ms, codice HTTP %d\n",
                static_cast<unsigned long>(r.httpsMs), status);
  return true;
}

void printSummary(const Result& r) {
  if (r.ok) {
    Serial.print("Connettivita': OK (");
  } else {
    Serial.printf("Connettivita': ERRORE al passo %s, %s (", stepName(r.failedStep),
                  errorName(r.error));
  }
  Serial.printf("assoc %lu ms", static_cast<unsigned long>(r.assocMs));
  if (r.failedStep == Step::kNone || r.failedStep >= Step::kIpAddress) {
    Serial.printf(", IP %lu ms", static_cast<unsigned long>(r.ipMs));
  }
  if (r.failedStep == Step::kNone || r.failedStep >= Step::kDns) {
    Serial.printf(", DNS %lu ms", static_cast<unsigned long>(r.dnsMs));
  }
  if (r.httpsTried) {
    Serial.printf(", HTTPS %lu ms", static_cast<unsigned long>(r.httpsMs));
  }
  Serial.printf(", totale %lu ms)\n", static_cast<unsigned long>(r.totalMs));
}

}  // namespace

const char* stepName(Step step) {
  switch (step) {
    case Step::kNone: return "-";
    case Step::kAssociation: return "associazione";
    case Step::kIpAddress: return "IP";
    case Step::kDns: return "DNS";
    case Step::kHttps: return "HTTPS";
  }
  return "?";
}

bool resolveName(const char* host, uint32_t timeoutMs, bool clearCache, uint32_t* ipv4Out) {
  const uint32_t generation = g_dnsGeneration.fetch_add(1) + 1;
  g_dnsDone.store(false);
  g_dnsFound.store(false);
  g_dnsAddr.store(0);

  const uint32_t start = millis();
  ip_addr_t cached;
  // Le funzioni di lwIP vanno chiamate tenendo il blocco del suo task
  // (core locking, attivo nel core Arduino-ESP32).
  LOCK_TCPIP_CORE();
  if (clearCache) {
    dns_clear_cache();
  }
  const err_t err = dns_gethostbyname_addrtype(host, &cached, onDnsFound,
                                               reinterpret_cast<void*>(static_cast<uintptr_t>(generation)),
                                               LWIP_DNS_ADDRTYPE_IPV4);
  UNLOCK_TCPIP_CORE();

  if (err == ERR_OK) {
    // Nome già in cache, oppure indirizzo scritto in cifre.
    g_dnsAddr.store(ip_2_ip4(&cached)->addr);
    g_dnsFound.store(true);
  } else if (err == ERR_INPROGRESS) {
    while (!g_dnsDone.load() && millis() - start < timeoutMs) {
      delay(5);
    }
  }
  if (!g_dnsFound.load()) {
    return false;
  }
  *ipv4Out = g_dnsAddr.load();
  return true;
}

Result run(const char* ssid, const char* pass, Step lastStep, StepCallback onStep) {
  Result r;
  // Il nome della rete si può stampare; la password mai.
  Serial.printf("Prova di connettivita' sulla rete: %s\n", ssid);
  const uint32_t start = millis();

  notify(onStep, Step::kAssociation);
  bool ok = runWifiSteps(ssid, pass, r);
  if (ok) {
    notify(onStep, Step::kDns);
    ok = runDnsStep(r);
  }
  if (ok && lastStep == Step::kHttps) {
    notify(onStep, Step::kHttps);
    r.httpsTried = true;
    ok = runHttpsStep(r);
  }
  r.ok = ok;
  r.totalMs = millis() - start;

  if (!r.credentialsValid()) {
    // Ferma il tentativo di collegamento, così la radio torna libera per
    // l'hotspot e per una nuova prova con dati diversi.
    WiFi.disconnect();
  }
  printSummary(r);
  return r;
}

}  // namespace connectivity_check
