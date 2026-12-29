// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Misura dei testi e a capo, calcolati sulle tabelle dei font senza il
// display. I testi sono nella codifica a un byte di text_encoding.h.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <gfxfont.h>

namespace text_layout {

// Larghezza in pixel: somma degli avanzamenti, come li usa Adafruit GFX.
int16_t width(const GFXfont& font, const char* text);
int16_t width(const GFXfont& font, const char* text, size_t length);

// Copia in line la prima riga di text larga al massimo maxWidth e restituisce
// il resto, senza gli spazi del punto di a capo. Si va a capo tra le parole;
// una parola più larga di una riga intera si spezza.
const char* takeLine(const GFXfont& font, const char* text, int16_t maxWidth, char* line,
                     size_t lineSize);

// Copia text in line; se è più largo di maxWidth lo taglia e aggiunge "…".
void fitLine(const GFXfont& font, const char* text, int16_t maxWidth, char* line, size_t lineSize);

}  // namespace text_layout
