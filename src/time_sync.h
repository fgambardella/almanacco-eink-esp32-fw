// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Ora della cornice: fuso italiano e sincronizzazione NTP (§5.4 della
// specifica v0.3). Dalla v0.3.1 la richiesta NTP la fa il client del
// progetto (ntp_client): qui restano il fuso, l'impostazione dell'ora
// interna e la misura dello scarto.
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
  uint32_t durationMs = 0;  // dall'inizio della sincronizzazione alla risposta (o all'errore)
  // Ora interna prima della sincronizzazione meno ora NTP, in secondi:
  // positivo se l'ora interna era avanti. Valido solo se ok.
  double offsetS = 0.0;
};

// Imposta il fuso italiano: va chiamata all'avvio, prima di ogni conversione
// in ora locale (anche quando non c'è rete).
void applyTimeZone();

// Sincronizza l'ora con NTP e la imposta con settimeofday(). Richiede la
// cornice collegata alla rete e il DNS funzionante (passo 3 della prova di
// connettività riuscito). Bloccante, al massimo NTP_SYNC_MAX_MS. Non lascia
// nulla di attivo: nessuna richiesta periodica in background.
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
