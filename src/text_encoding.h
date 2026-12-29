// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Dai testi UTF-8 alla codifica interna a un byte dei font (§4.2 della
// specifica v0.6). È l'unico punto del firmware che converte.
//
// Adafruit GFX disegna un byte alla volta, quindi ogni carattere deve stare
// in un byte. I 202 caratteri dell'insieme hanno i codici di Windows-1252:
// - 0x20-0x7E: ASCII stampabile;
// - 0xA0-0xFF: Latin-1, stesso numero del codice Unicode;
// - 0x80-0x9F: solo gli undici caratteri di kExtraCodes.
// tools/genera_font.py usa la stessa tabella: se cambia una, cambia l'altra.
//
// Solo funzioni pure, senza Arduino.

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace text_encoding {

// Codici usati anche dall'impaginazione.
constexpr char kEllipsis = static_cast<char>(0x85);
constexpr char kNoBreakSpace = static_cast<char>(0xA0);

// Converte un testo. out riceve al massimo size - 1 caratteri e il
// terminatore; il risultato non è mai più lungo in byte dell'originale.
// Restituisce la lunghezza.
//
// - carattere dell'insieme: il suo codice;
// - lettera U+0100-U+017F fuori dall'insieme: la lettera base;
// - accento scritto come carattere a parte (U+0300-U+036F): si unisce alla
//   lettera prima ("o" + accento grave = "ò"); se la lettera accentata non è
//   nell'insieme resta la lettera base;
// - spazi speciali, tabulazioni e a capo: spazio; trattino U+2011: "-";
// - emoji, simboli grafici e caratteri invisibili: omessi, insieme allo
//   spazio che resterebbe doppio o in fondo;
// - tutto il resto, byte UTF-8 non validi compresi: un "?".
size_t encode(char* out, size_t size, const char* utf8);

// Come encode(), per il titolo di un evento: senza spazi all'inizio e alla
// fine, "(senza titolo)" se non resta nulla, e tagliato a maxChars caratteri
// con "…" compreso nel conto. size deve essere almeno maxChars + 1.
size_t encodeTitle(char* out, size_t size, const char* utf8, size_t maxChars);

}  // namespace text_encoding
