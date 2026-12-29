// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "text_encoding.h"

#include <string.h>

namespace text_encoding {

namespace {

// Caratteri dell'insieme fuori da ASCII e Latin-1.
struct Extra {
  uint16_t unicode;
  uint8_t code;
};
constexpr Extra kExtraCodes[] = {
    {0x20AC, 0x80},  // €
    {0x2026, 0x85},  // …
    {0x0152, 0x8C},  // Œ
    {0x2018, 0x91},  // ‘
    {0x2019, 0x92},  // ’
    {0x201C, 0x93},  // “
    {0x201D, 0x94},  // ”
    {0x2022, 0x95},  // •
    {0x2013, 0x96},  // –
    {0x2014, 0x97},  // —
    {0x0153, 0x9C},  // œ
};

// Lettere base di U+0100-U+017F, una per codice (blocco Unicode "Latin
// Extended-A"). Œ e œ (U+0152 e U+0153) sono nell'insieme e non arrivano qui.
constexpr char kLatinExtendedBase[] =
    "AaAaAaCcCcCcCcDd"   // U+0100
    "DdEeEeEeEeEeGgGg"   // U+0110
    "GgGgHhHhIiIiIiIi"   // U+0120
    "IiIiJjKkkLlLlLlL"   // U+0130
    "lLlNnNnNnnNnOoOo"   // U+0140
    "OoOoRrRrRrSsSsSs"   // U+0150
    "SsTtTtTtUuUuUuUu"   // U+0160
    "UuUuWwYyYZzZzZzs";  // U+0170
static_assert(sizeof(kLatinExtendedBase) == 0x80 + 1, "Una lettera per codice");

// Accenti che si combinano con la lettera prima (blocco Unicode "Combining
// Diacritical Marks"). bases e composed vanno di pari passo; composed è in
// Latin-1, quindi già nella codifica interna.
struct Accent {
  uint16_t unicode;
  const char* bases;
  const char* composed;
};
constexpr Accent kAccents[] = {
    {0x0300, "AEIOUaeiou", "\xC0\xC8\xCC\xD2\xD9\xE0\xE8\xEC\xF2\xF9"},  // grave
    {0x0301, "AEIOUYaeiouy",
     "\xC1\xC9\xCD\xD3\xDA\xDD\xE1\xE9\xED\xF3\xFA\xFD"},              // acuto
    {0x0302, "AEIOUaeiou", "\xC2\xCA\xCE\xD4\xDB\xE2\xEA\xEE\xF4\xFB"},  // circonflesso
    {0x0303, "ANOano", "\xC3\xD1\xD5\xE3\xF1\xF5"},                      // tilde
    {0x0308, "AEIOUaeiouy",
     "\xC4\xCB\xCF\xD6\xDC\xE4\xEB\xEF\xF6\xFC\xFF"},                  // dieresi
    {0x030A, "Aa", "\xC5\xE5"},                                          // anello
    {0x0327, "Cc", "\xC7\xE7"},                                          // cediglia
};

bool isCombiningAccent(uint32_t c) {
  return c >= 0x0300 && c <= 0x036F;
}

// Lettera base con l'accento, oppure la stessa lettera se nell'insieme non
// c'è quella accentata.
char compose(char base, uint32_t accent) {
  for (const Accent& a : kAccents) {
    if (a.unicode == accent) {
      const char* found = strchr(a.bases, base);
      return found != nullptr && base != '\0' ? a.composed[found - a.bases] : base;
    }
  }
  return base;
}

struct Range {
  uint32_t first;
  uint32_t last;
};

template <size_t N>
bool inRanges(const Range (&ranges)[N], uint32_t c) {
  for (const Range& r : ranges) {
    if (c >= r.first && c <= r.last) {
      return true;
    }
  }
  return false;
}

// Spazi diversi da U+0020, e i caratteri di controllo che vanno a capo o
// incolonnano. U+00A0 è nell'insieme e conserva il suo codice.
constexpr Range kSpaces[] = {
    {0x0009, 0x000D}, {0x0085, 0x0085}, {0x1680, 0x1680}, {0x2000, 0x200A},
    {0x2028, 0x2029}, {0x202F, 0x202F}, {0x205F, 0x205F}, {0x3000, 0x3000},
};

// Emoji e simboli grafici (blocchi Unicode interi), selettori di variante e
// caratteri che non si vedono.
constexpr Range kOmitted[] = {
    {0x200B, 0x200F},    // larghezza zero, U+200D compreso, e verso del testo
    {0x202A, 0x202E},    // verso del testo
    {0x203C, 0x203C},    // !! emoji
    {0x2049, 0x2049},    // !? emoji
    {0x2060, 0x206F},    // caratteri di formato invisibili
    {0x20D0, 0x20FF},    // segni che si combinano con i simboli (tasti emoji)
    {0x2122, 0x2122},    // TM emoji
    {0x2139, 0x2139},    // i emoji
    {0x2190, 0x21FF},    // frecce
    {0x2300, 0x23FF},    // simboli tecnici: orologi, clessidre
    {0x24C2, 0x24C2},    // M cerchiata emoji
    {0x2500, 0x27BF},    // linee, forme, simboli vari, dingbat
    {0x2900, 0x297F},    // altre frecce
    {0x2B00, 0x2BFF},    // stelle, quadrati, frecce
    {0x3030, 0x3030},    // emoji isolati del blocco giapponese
    {0x303D, 0x303D},
    {0x3297, 0x3297},
    {0x3299, 0x3299},
    {0xFE00, 0xFE0F},    // selettori di variante
    {0xFEFF, 0xFEFF},    // indicatore dell'ordine dei byte
    {0x1F000, 0x1FAFF},  // emoji
    {0xE0000, 0xE01EF},  // etichette delle bandiere, altri selettori
};

constexpr uint32_t kInvalid = 0xFFFFFFFF;

// Legge un carattere e sposta p oltre i byte usati. Se la sequenza non è
// valida consuma solo i byte che potevano farne parte, quindi il chiamante
// ottiene un kInvalid per ogni carattere rovinato. p non è alla fine.
uint32_t nextCodePoint(const uint8_t*& p) {
  const uint8_t lead = *p++;
  if (lead < 0x80) {
    return lead;
  }
  uint8_t extra = 0;
  uint32_t value = 0;
  // Limiti del secondo byte: escludono forme troppo lunghe, surrogati e
  // valori oltre U+10FFFF (tabella 3-7 dello standard Unicode).
  uint8_t low = 0x80;
  uint8_t high = 0xBF;
  if (lead >= 0xC2 && lead <= 0xDF) {
    extra = 1;
    value = lead & 0x1F;
  } else if (lead >= 0xE0 && lead <= 0xEF) {
    extra = 2;
    value = lead & 0x0F;
    if (lead == 0xE0) low = 0xA0;
    if (lead == 0xED) high = 0x9F;
  } else if (lead >= 0xF0 && lead <= 0xF4) {
    extra = 3;
    value = lead & 0x07;
    if (lead == 0xF0) low = 0x90;
    if (lead == 0xF4) high = 0x8F;
  } else {
    return kInvalid;
  }
  for (; extra > 0; --extra) {
    // Il terminatore è fuori dai limiti: non si va mai oltre la fine.
    if (*p < low || *p > high) {
      return kInvalid;
    }
    value = (value << 6) | (*p++ & 0x3F);
    low = 0x80;
    high = 0xBF;
  }
  return value;
}

// Codice interno di un carattere; 0 se va omesso.
char toCode(uint32_t c) {
  if ((c >= 0x20 && c <= 0x7E) || (c >= 0xA0 && c <= 0xFF)) {
    return static_cast<char>(c);
  }
  for (const Extra& e : kExtraCodes) {
    if (e.unicode == c) {
      return static_cast<char>(e.code);
    }
  }
  if (c >= 0x0100 && c <= 0x017F) {
    return kLatinExtendedBase[c - 0x0100];
  }
  if (c == 0x2011) {
    return '-';
  }
  if (inRanges(kSpaces, c)) {
    return ' ';
  }
  return inRanges(kOmitted, c) ? '\0' : '?';
}

bool isBlank(char c) {
  return c == ' ' || c == kNoBreakSpace;
}

}  // namespace

size_t encode(char* out, size_t size, const char* utf8) {
  if (size == 0) {
    return 0;
  }
  size_t n = 0;
  // Vero dopo un carattere omesso, finché non ne arriva uno visibile: solo lì
  // si tolgono gli spazi di troppo. Quelli scritti apposta, per esempio nel
  // nome di una rete, restano.
  bool omitted = false;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(utf8);
  while (*p != 0 && n + 1 < size) {
    const uint32_t c = nextCodePoint(p);
    if (isCombiningAccent(c)) {
      // Dopo un'emoji omessa l'accento non appartiene alla lettera prima.
      if (n > 0 && !omitted) {
        out[n - 1] = compose(out[n - 1], c);
      }
      continue;
    }
    const char code = toCode(c);
    if (code == '\0') {
      omitted = true;
      continue;
    }
    if (code == ' ' && omitted && (n == 0 || out[n - 1] == ' ')) {
      continue;
    }
    if (code != ' ') {
      omitted = false;
    }
    out[n++] = code;
  }
  if (omitted && n > 0 && out[n - 1] == ' ') {
    --n;
  }
  out[n] = '\0';
  return n;
}

size_t encodeTitle(char* out, size_t size, const char* utf8, size_t maxChars) {
  // Il testo si converte un pezzo più lungo del massimo: serve a sapere se
  // va tagliato. I titoli arrivano già limitati da EVENT_TITLE_MAX_BYTES.
  char text[384];
  size_t n = encode(text, sizeof(text), utf8);
  while (n > 0 && isBlank(text[n - 1])) {
    --n;
  }
  size_t start = 0;
  while (start < n && isBlank(text[start])) {
    ++start;
  }
  n -= start;
  if (n == 0) {
    n = encode(text, sizeof(text), "(senza titolo)");
    start = 0;
  }
  const size_t limit = maxChars < size - 1 ? maxChars : size - 1;
  const bool cut = n > limit;
  if (cut) {
    n = limit;
  }
  memcpy(out, text + start, n);
  if (cut && n > 0) {
    out[n - 1] = kEllipsis;
  }
  out[n] = '\0';
  return n;
}

}  // namespace text_encoding
