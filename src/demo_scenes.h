// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Scene dell'ambiente dimostrativo lolin_d32_demo (§9.1 della specifica
// v0.6): dati finti per controllare i casi rari con la vera impaginazione.

#pragma once

#include <stdint.h>

#include "day_layout.h"

namespace demo_scenes {

constexpr uint8_t kCount = 8;

// Prepara i dati della scena number, da 1 a kCount. Il risultato punta a una
// lista statica: vale fino alla chiamata successiva. Richiede il fuso
// italiano già impostato.
day_layout::Input build(uint8_t number);

}  // namespace demo_scenes
