// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "text_layout.h"

#include <string.h>

#include "text_encoding.h"

namespace text_layout {

namespace {

int16_t advance(const GFXfont& font, char c) {
  const uint8_t code = static_cast<uint8_t>(c);
  // Un carattere che il font non ha non si disegna e non sposta il cursore.
  return code < font.first || code > font.last ? 0 : font.glyph[code - font.first].xAdvance;
}

void copy(char* out, size_t size, const char* text, size_t length) {
  const size_t n = length < size - 1 ? length : size - 1;
  memcpy(out, text, n);
  out[n] = '\0';
}

// Quanti caratteri di text, contati dall'inizio, stanno in maxWidth.
size_t fitting(const GFXfont& font, const char* text, int16_t maxWidth) {
  size_t n = 0;
  int32_t total = 0;
  while (text[n] != '\0') {
    total += advance(font, text[n]);
    if (total > maxWidth) {
      break;
    }
    ++n;
  }
  return n;
}

}  // namespace

int16_t width(const GFXfont& font, const char* text, size_t length) {
  int32_t total = 0;
  for (size_t i = 0; i < length; ++i) {
    total += advance(font, text[i]);
  }
  return static_cast<int16_t>(total);
}

int16_t width(const GFXfont& font, const char* text) {
  return width(font, text, strlen(text));
}

const char* takeLine(const GFXfont& font, const char* text, int16_t maxWidth, char* line,
                     size_t lineSize) {
  size_t end = fitting(font, text, maxWidth);
  // Mai più di quanto entra in line, e almeno un carattere: chi chiama in un
  // ciclo deve sempre avanzare.
  if (end > lineSize - 1) {
    end = lineSize - 1;
  }
  if (end == 0 && text[0] != '\0') {
    end = 1;
  }
  if (text[end] != '\0' && text[end] != ' ') {
    // Il taglio cade dentro una parola: si torna allo spazio prima, a meno
    // che la parola sia troppo larga anche da sola su una riga intera.
    size_t start = end;
    while (start > 0 && text[start - 1] != ' ') {
      --start;
    }
    size_t wordEnd = end;
    while (text[wordEnd] != '\0' && text[wordEnd] != ' ') {
      ++wordEnd;
    }
    if (start > 0 && width(font, text + start, wordEnd - start) <= maxWidth) {
      end = start;
    }
  }
  const char* rest = text + end;
  while (*rest == ' ') {
    ++rest;
  }
  while (end > 0 && text[end - 1] == ' ') {
    --end;
  }
  copy(line, lineSize, text, end);
  return rest;
}

void fitLine(const GFXfont& font, const char* text, int16_t maxWidth, char* line,
             size_t lineSize) {
  const size_t length = strlen(text);
  if (length < lineSize && width(font, text) <= maxWidth) {
    copy(line, lineSize, text, length);
    return;
  }
  size_t n = fitting(font, text, maxWidth - advance(font, text_encoding::kEllipsis));
  if (n > lineSize - 2) {
    n = lineSize - 2;
  }
  while (n > 0 && text[n - 1] == ' ') {
    --n;
  }
  copy(line, lineSize, text, n);
  line[n] = text_encoding::kEllipsis;
  line[n + 1] = '\0';
}

}  // namespace text_layout
