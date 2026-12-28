// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Verifiche automatiche all'avvio, solo nell'ambiente lolin_d32_fast
// (§5.4.1 della specifica v0.3, §7 della v0.3.1).
//
// Il collaudo al banco usa il ciclo di 2 minuti, quindi la logica con le
// costanti orarie e i cambi d'ora si verifica con istanti fissi: conversione
// in ora locale a cavallo dei cambi d'ora del 2027, calcolo del prossimo
// risveglio con le costanti dell'ambiente normale, correzione con la deriva
// stimata, stima dell'ora reale, controllo dopo l'NTP e validazione dei
// pacchetti NTP costruiti a mano. Dalla v0.4 anche la logica degli eventi
// (self_check_events, §8.1 della specifica v0.4), dalla v0.5 meteo e località
// (self_check_weather, §9 della v0.5).

#pragma once

#ifdef ALMANACCO_FAST_CYCLE

namespace self_check {

// Stampa una riga per caso (calcolato, atteso, OK o ERRORE) e il totale.
// Restituisce il numero di ERRORE.
int run();

}  // namespace self_check

#endif  // ALMANACCO_FAST_CYCLE
