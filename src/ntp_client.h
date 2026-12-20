// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Client NTP del progetto (§3 della specifica v0.3.1), scritto dalle RFC 4330
// (SNTP versione 4) e 5905 (NTP versione 4).
//
// Sostituisce il client SNTP del core, che prima della prima richiesta
// aspetta un ritardo casuale fino a 5 s: qui la richiesta parte subito, una
// sola per server, e la radio resta accesa solo il tempo della risposta.
//
// Le funzioni sul formato del pacchetto sono pure (nessuna rete): le
// verifiche automatiche dell'ambiente rapido le provano con pacchetti
// costruiti a mano (§7).

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace ntp_client {

// Lunghezza del pacchetto NTP senza campi di estensione (RFC 5905, §7.3).
constexpr size_t kPacketSize = 48;

// Timestamp NTP a 64 bit: secondi dal 1/1/1900 sui 32 bit alti, frazioni di
// secondo (1/2^32 s) sui 32 bit bassi (RFC 5905, §6).
struct Timestamp {
  uint32_t seconds;
  uint32_t fraction;

  bool operator==(const Timestamp& o) const {
    return seconds == o.seconds && fraction == o.fraction;
  }
};

// Esito della validazione di una risposta (§3.2).
enum class Verdict : uint8_t {
  kOk,
  kTooShort,        // meno di 48 byte
  kNotServer,       // modalità diversa da "server"
  kBadVersion,      // versione diversa da 3 o 4
  kKissOfDeath,     // strato 0: il server chiede di smettere o rallentare
  kUnsynchronized,  // indicatore di salto "orologio non sincronizzato"
  kBadStratum,      // strato oltre 15
  kOriginMismatch,  // non è la risposta alla nostra richiesta
  kZeroTransmit,    // timestamp di trasmissione del server a zero
};

struct Reply {
  Verdict verdict = Verdict::kTooShort;
  uint8_t stratum = 0;
  // Codice kiss-o'-death di quattro caratteri, solo se ASCII stampabile;
  // stringa vuota altrimenti.
  char kissCode[5] = {};
  Timestamp transmit = {0, 0};  // timestamp di trasmissione del server
};

// Converte un istante (microsecondi dal 1/1/1970 UTC) in timestamp NTP. Dopo
// il 7/2/2036 i secondi ripartono da zero (era 1), come vuole la RFC.
Timestamp fromUnixUs(int64_t unixUs);

// Converte un timestamp NTP in microsecondi dal 1/1/1970 UTC con la regola
// della RFC 4330 (§3): bit più significativo a 1 = era 0 (1968-2036),
// a 0 = era 1 (2036-2104).
int64_t toUnixUs(const Timestamp& t);

// Scrive in packet (kPacketSize byte) una richiesta client SNTPv4 con il
// timestamp di trasmissione dato.
void buildRequest(uint8_t* packet, const Timestamp& transmit);

// Valida una risposta di len byte alla richiesta inviata con il timestamp
// di trasmissione sent. Il controllo dell'indirizzo e della porta del
// mittente lo fa chi riceve il pacchetto.
Reply parseReply(const uint8_t* data, size_t len, const Timestamp& sent);

// Motivo dello scarto, solo ASCII, per la seriale.
const char* verdictText(Verdict verdict);

struct QueryResult {
  bool ok = false;
  uint32_t durationMs = 0;  // dall'inizio della sincronizzazione alla risposta (o all'errore)
  // Ora NTP (microsecondi dal 1/1/1970 UTC) all'istante monoUs del timer
  // monotono esp_timer: timestamp di trasmissione del server più metà
  // dell'andata e ritorno. Validi solo se ok.
  int64_t utcUs = 0;
  int64_t monoUs = 0;
};

// Interroga il server principale e, se non va, una volta quello di riserva
// (§3.1). Bloccante, al massimo NTP_SYNC_MAX_MS. Richiede la cornice
// collegata alla rete. Non tocca l'ora interna: la imposta time_sync.
// Stampa in seriale una riga per tentativo.
QueryResult query();

}  // namespace ntp_client
