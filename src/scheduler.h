// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Calcolo del prossimo risveglio e deep sleep a tempo (§5.4 della
// specifica v0.3, §5 della v0.3.1).
//
// I calcoli sono funzioni pure, separate dalla chiamata di deep sleep:
// ricevono l'ora, la deriva e le costanti del ciclo come parametri, quindi
// le verifiche automatiche (§7 della v0.3.1) li provano con valori fissi e
// con le costanti orarie anche nell'ambiente rapido. È anche il punto dove
// andrà la pausa notturna.

#pragma once

#include <stdint.h>

#include "board_pins.h"

namespace scheduler {

// Ora piena di riferimento del prossimo risveglio (multiplo di
// timing.intervalS), in secondi dal 1/1/1970 UTC, per una veglia
// all'istante nowUs (microsecondi UTC) con ora sincronizzata almeno una
// volta. Regole della v0.3: primo multiplo dopo l'istante, tolleranza, sonno
// minimo. I multipli si contano in UTC: gli scarti del fuso italiano sono di
// ore intere, quindi un'ora piena UTC è sempre un'ora piena locale, anche nei
// giorni del cambio d'ora.
int64_t nextReferenceS(int64_t nowUs, const CycleTiming& timing);

// Istante del risveglio per un'ora piena di riferimento: l'ora piena più il
// margine (§5.2), in microsecondi UTC.
int64_t wakeForReferenceUs(int64_t referenceS, const CycleTiming& timing);

// Durata da programmare nel timer per dormire realUs reali, con la deriva
// stimata driftPct (§5.3): il timer fa svegliare in anticipo di un fattore
// (1 + deriva), quindi si programma quel tanto in più.
int64_t programmedSleepUs(int64_t realUs, double driftPct);

// Nuova stima della deriva dopo una misura (§5.3).
struct DriftUpdate {
  bool anomalous;     // misura fuori da ±DRIFT_MAX_PLAUSIBLE_PCT: stima invariata
  float estimatePct;  // stima dopo la misura
};
DriftUpdate updateDriftEstimate(bool hasEstimate, float estimatePct, float measuredPct);

// Ora reale stimata del risveglio, in microsecondi UTC: istante reale
// (stimato) dell'addormentamento più la durata del sonno misurata dall'ora
// interna divisa per (1 + deriva). Serve a pianificare il sonno successivo
// quando l'NTP non risponde. Non può accorgersi di un risveglio in anticipo:
// timer e ora interna contano con lo stesso oscillatore, quindi la stima
// coincide con l'istante pianificato (§5.4 della v0.3.1).
int64_t estimateRealWakeUs(int64_t sleepStartRealUs, int64_t measuredSleepUs, double driftPct);

// Controllo dopo la sincronizzazione (§5.4 della v0.3.1): con l'ora vera
// nowUs, la cornice sta lavorando prima dell'ora piena di riferimento?
struct AfterSyncCheck {
  bool early;        // ora vera prima dell'ora piena di riferimento
  int64_t earlyUs;   // di quanto (se early)
  bool shortSleep;   // si corregge con un breve sonno (non ancora MAX_SHORT_SLEEPS)
  // Breve sonno fino all'ora piena di riferimento più il margine: durata
  // reale e da programmare (se shortSleep).
  int64_t shortSleepRealUs;
  int64_t shortSleepProgrammedUs;
};

// referenceS 0 (sonno non allineato): nessun controllo. shortSleeps: brevi
// sonni già fatti per questa ora piena di riferimento.
AfterSyncCheck checkAfterSync(int64_t nowUs, int64_t referenceS, uint8_t shortSleeps,
                              double driftPct, const CycleTiming& timing);

// Deep sleep fino all'istante wakeAtUs (microsecondi UTC, ora reale
// stimata), con risveglio dal timer. La durata si conta dall'ora reale
// stimata attuale e si corregge con la deriva stimata. Se l'istante è già
// passato o troppo vicino dorme almeno 1 s. Da chiamare con il WiFi già
// spento: blocca PWR basso e non ritorna.
[[noreturn]] void sleepUntil(int64_t wakeAtUs);

// Deep sleep senza risveglio: solo il tasto RESET riavvia la cornice.
[[noreturn]] void sleepForever();

}  // namespace scheduler
