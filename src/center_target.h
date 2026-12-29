// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Disegno della modalità centramento (§4 della specifica "Centramento del
// display"): cinque cornici concentriche a circa 1 mm l'una dall'altra, con
// tratti diversi, per vedere di quanto e verso dove il display è spostato
// rispetto all'apertura del passe-partout.

#pragma once

#include <Adafruit_GFX.h>

namespace center_target {

// Disegna cornici, croce e legenda con il colore black. Lo sfondo deve
// essere già bianco e la rotazione quella verticale (480x800).
void draw(Adafruit_GFX& gfx, uint16_t black);

}  // namespace center_target
