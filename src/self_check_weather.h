// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Verifiche automatiche di meteo e località (§9 della specifica v0.5),
// chiamate da self_check::run(). Solo nell'ambiente lolin_d32_fast.

#pragma once

#ifdef ALMANACCO_FAST_CYCLE

namespace self_check {

// Stampa una riga per caso e aggiunge i risultati ai due contatori.
void runWeatherCases(int* ok, int* errors);

}  // namespace self_check

#endif  // ALMANACCO_FAST_CYCLE
