// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Disegno delle schermate 1 "Istruzioni", 2 "Esito" e 3 "Configurazione non
// completata" (§7 della specifica v0.6), dentro la zona sicura e con i font
// nuovi. Il ciclo di accensione e refresh del pannello è in screens.

#pragma once

#include <Adafruit_GFX.h>
#include <Arduino.h>

#include "setup_check.h"

namespace setup_screens {

void drawInstructions(Adafruit_GFX& gfx, uint16_t black, const String& apSsid,
                      const String& apPass);

// Parametri come screens::showResult().
void drawResult(Adafruit_GFX& gfx, uint16_t black, const String& wifiSsid,
                const setup_check::Outcome& check, const String& weatherLine,
                const String& timeLine, const String& nextUpdateLine);

void drawNotConfigured(Adafruit_GFX& gfx, uint16_t black);

}  // namespace setup_screens
