// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Disegno della schermata della giornata, già impaginata da day_layout. Non
// decide nulla: traduce testi e posizioni in chiamate ad Adafruit GFX.

#pragma once

#include <Adafruit_GFX.h>

#include "day_layout.h"

namespace day_screen {

// Disegna con l'angolo in alto a sinistra della zona sicura in (x, y), larga
// width pixel. black e white sono i colori del display.
void draw(Adafruit_GFX& gfx, const day_layout::Layout& layout, uint16_t black, uint16_t white,
          int16_t x = SAFE_X, int16_t y = SAFE_Y, int16_t width = SAFE_WIDTH);

}  // namespace day_screen
