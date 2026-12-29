// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "day_screen.h"

#include "fonts/fonts.h"

namespace day_screen {

using day_layout::Layout;
using day_layout::Row;
using day_layout::Text;
using day_layout::TimeStyle;

namespace {

// Tela con l'origine nell'angolo della zona sicura.
struct Canvas {
  Adafruit_GFX& gfx;
  int16_t x;
  int16_t y;

  void text(const GFXfont& font, const Text& t, uint16_t color, int16_t left = 0) {
    gfx.setFont(&font);
    gfx.setTextColor(color);
    gfx.setCursor(x + left, y + t.baseline);
    gfx.print(t.text);
  }
  void rect(int16_t top, int16_t width, int16_t height, uint16_t color) {
    gfx.fillRect(x, y + top, width, height, color);
  }
};

// Icona centrata nella sua colonna.
void drawIcon(Canvas& c, fonts::Icon icon, int16_t baseline, int16_t width, uint16_t color) {
  const uint8_t code = static_cast<uint8_t>(icon);
  const GFXglyph& g = fonts::icone_42.glyph[code - fonts::icone_42.first];
  int16_t left = width - day_layout::kIconColumn + (day_layout::kIconColumn - g.width) / 2;
  // "Poco nuvoloso" è più larga della colonna: sporge solo verso il testo, mai
  // fuori dalla zona sicura.
  if (left + g.width > width) {
    left = width - g.width;
  }
  c.gfx.setFont(&fonts::icone_42);
  c.gfx.drawChar(c.x + left - g.xOffset, c.y + baseline, code, color, color, 1);
}

void drawRow(Canvas& c, const Row& row, int16_t width, uint16_t black, uint16_t white) {
  uint16_t ink = black;
  if (row.highlighted) {
    c.rect(row.top, width, row.height, black);
    ink = white;
  }
  const GFXfont* first = &fonts::ora_24;
  const GFXfont* second = &fonts::fine_17;
  switch (row.style) {
    case TimeStyle::kRange: break;
    case TimeStyle::kUntil:
      first = &fonts::piccolo_17;
      second = &fonts::ora_24;
      break;
    case TimeStyle::kOnwards: second = &fonts::piccolo_17; break;
    case TimeStyle::kAllDay: first = second = &fonts::piccolo_forte_17; break;
  }
  c.text(*first, row.time[0], ink, day_layout::kRowPaddingX);
  c.text(*second, row.time[1], ink, day_layout::kRowPaddingX);
  const GFXfont& title = row.highlighted ? fonts::evento_forte_25 : fonts::evento_25;
  for (uint8_t i = 0; i < row.titleLines; ++i) {
    c.text(title, row.title[i], ink, day_layout::kTitleX);
  }
  if (row.separator) {
    c.rect(row.top + row.height, width, 1, black);
  }
}

}  // namespace

void draw(Adafruit_GFX& gfx, const Layout& layout, uint16_t black, uint16_t white, int16_t x,
          int16_t y, int16_t width) {
  Canvas c = {gfx, x, y};
  // Gli a capo li ha già decisi day_layout.
  gfx.setTextWrap(false);

  c.text(fonts::titolo_36, layout.date, black);
  for (uint8_t i = 0; i < layout.conditionCount; ++i) {
    c.text(fonts::testo_forte_20, layout.condition[i], black);
  }
  for (uint8_t i = 0; i < layout.detailCount; ++i) {
    c.text(fonts::testo_20, layout.detail[i], black);
  }
  c.text(fonts::piccolo_17, layout.source, black);
  if (layout.hasIcon) {
    drawIcon(c, layout.icon, layout.iconBaseline, width, black);
  }
  c.rect(layout.ruleTop, width, day_layout::kRuleHeight, black);

  for (uint8_t i = 0; i < layout.rowCount; ++i) {
    drawRow(c, layout.rows[i], width, black, white);
  }
  c.text(fonts::testo_20, layout.others, black, day_layout::kTitleX);
  for (uint8_t i = 0; i < layout.messageLines; ++i) {
    c.text(fonts::grande_44, layout.message[i], black);
  }
  c.text(fonts::piccolo_forte_17, layout.notice, black);
  c.text(fonts::piccolo_17, layout.update, black);
  c.text(fonts::piccolo_17, layout.version, black, layout.versionX);
}

}  // namespace day_screen
