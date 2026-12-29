// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Font e icone del display (§4 della specifica v0.6), nel formato GFXfont.
// I file .cpp di questa cartella sono generati da tools/genera_font.py.
//
// I font vogliono testi nella codifica a un byte di text_encoding.h, non in
// UTF-8. Il numero nel nome è il corpo in pixel.

#pragma once

#include <stdint.h>

#include <gfxfont.h>

namespace fonts {

extern const GFXfont titolo_36;         // data e titoli delle altre schermate
extern const GFXfont grande_44;         // messaggi al posto degli eventi, solo le loro lettere
extern const GFXfont ora_24;            // ora principale, solo cifre e due punti
extern const GFXfont fine_17;           // ora di fine, solo cifre e due punti
extern const GFXfont evento_25;         // titoli degli eventi
extern const GFXfont evento_forte_25;   // titolo dell'evento evidenziato
extern const GFXfont testo_20;          // meteo, testi delle altre schermate
extern const GFXfont testo_forte_20;    // condizioni del meteo
extern const GFXfont piccolo_17;        // riga di aggiornamento, fonte del meteo
extern const GFXfont piccolo_forte_17;  // "Tutto il giorno", avvisi

// Icone del meteo: il codice del carattere è il valore di Icon. L'ordine è
// quello di precedenza del §4.3, dalla condizione più importante.
extern const GFXfont icone_42;
enum class Icon : uint8_t {
  kThunderstorm,
  kSleet,
  kSnow,
  kRain,
  kSprinkle,
  kFog,
  kCloudy,
  kDayCloudy,
  kDaySunny,
};

}  // namespace fonts
