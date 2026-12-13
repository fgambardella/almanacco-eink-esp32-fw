// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Ora della cornice: fuso italiano e sincronizzazione NTP (§5.4 della
// specifica v0.3).
//
// L'ora interna è quella della libreria C (time(), gettimeofday()): mentre
// la cornice è sveglia la conta il timer ad alta risoluzione, durante il
// deep sleep l'orologio RTC. Sopravvive quindi al deep sleep, ma non al
// tasto RESET né all'accensione, che la riportano al 1970.

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

namespace time_sync {

struct SyncResult {
  bool ok = false;          // true solo se in questa veglia è arrivata una risposta NTP valida
  uint32_t durationMs = 0;  // dall'avvio del client SNTP alla risposta (o al timeout)
  // Ora interna prima della sincronizzazione meno ora NTP, in secondi:
  // positivo se l'ora interna era avanti. Valido solo se ok.
  double offsetS = 0.0;
};

// Imposta il fuso italiano: va chiamata all'avvio, prima di ogni conversione
// in ora locale (anche quando non c'è rete).
void applyTimeZone();

// Sincronizza l'ora con NTP. Richiede la cornice collegata alla rete (passi
// 1-2 della prova di connettività riusciti). Bloccante, al massimo
// NTP_TIMEOUT_MS. Alla fine il client SNTP viene fermato, così non lascia
// timer attivi prima dello spegnimento del WiFi.
SyncResult sync();

// Ora interna attuale in microsecondi dal 1/1/1970 UTC.
int64_t nowUs();

// Scrive l'istante t in ora locale con il formato di strftime().
void formatLocal(char* out, size_t size, time_t t, const char* format);

// Scrive giorno della settimana e data in ora locale, solo ASCII:
// "Dom 13/12/2026".
void formatDayDate(char* out, size_t size, time_t t);

// Scrive un numero con la virgola decimale all'italiana ("1,4"). Con
// withSign i positivi hanno il "+" davanti ("+1,25").
void formatDecimal(char* out, size_t size, double value, int decimals, bool withSign = false);

}  // namespace time_sync
