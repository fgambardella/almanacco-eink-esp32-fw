// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Calcolo del prossimo risveglio e deep sleep a tempo (§5.4 della
// specifica v0.3).
//
// Il calcolo è una funzione pura, separata dalla chiamata di deep sleep:
// riceve l'ora e le costanti del ciclo come parametri, quindi le verifiche
// automatiche (§5.4.1) la provano con istanti fissi e con le costanti orarie
// anche nell'ambiente rapido. È anche il punto dove andrà la pausa notturna
// (§10).

#pragma once

#include <stdint.h>

#include "board_pins.h"

namespace scheduler {

// Prossimo risveglio, in secondi dal 1/1/1970 UTC, per una veglia
// all'istante nowUs (microsecondi UTC) con ora sincronizzata almeno una
// volta. Si allinea ai multipli di timing.intervalS contati in UTC: gli
// scarti del fuso italiano sono di ore intere, quindi un'ora piena UTC è
// sempre un'ora piena locale, anche nei giorni del cambio d'ora.
int64_t nextAlignedWakeS(int64_t nowUs, const CycleTiming& timing);

// Deep sleep fino all'istante wakeAtUs (microsecondi UTC, ora interna), con
// risveglio dal timer. Se l'istante è già passato o troppo vicino dorme
// almeno 1 s. Da chiamare con il WiFi già spento: blocca PWR basso e non
// ritorna.
[[noreturn]] void sleepUntil(int64_t wakeAtUs);

// Deep sleep senza risveglio: solo il tasto RESET riavvia la cornice.
[[noreturn]] void sleepForever();

}  // namespace scheduler
