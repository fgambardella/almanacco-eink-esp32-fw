// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "center_target.h"

#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSans9pt7b.h>

#include "board_pins.h"

namespace center_target {

namespace {

// --- Misure delle cornici (§4.1) -------------------------------------------
//
// Margini e tratti si cambiano solo qui. Scala del pannello: 4,902 px/mm;
// apertura misurata del passe-partout: 90x140 mm, circa 441x686 px. Tutto il
// disegno è poi spostato di MAT_OFFSET_X_PX e MAT_OFFSET_Y_PX (board_pins.h),
// per seguire l'apertura quando il display è montato fuori centro.

constexpr int16_t kThickness = 2;  // spessore delle linee
constexpr uint8_t kDot = 2;        // punto
constexpr uint8_t kDash = 12;      // trattino
constexpr uint8_t kGap = 4;        // spazio
constexpr uint8_t kLongDash = 24;  // trattino della cornice 3, più lungo per
constexpr uint8_t kLongGap = 6;    // distinguerla dalle vicine, e suo spazio

// Tratto: lunghezze alternate nero, bianco, nero... di un periodo. Il primo
// elemento va al centro del lato e gli altri si ripetono specchiati verso le
// due estremità, quindi la sua lunghezza deve essere pari. count = 0: linea
// continua.
constexpr uint8_t kMaxElements = 6;
struct Stroke {
  uint8_t count;
  uint8_t length[kMaxElements];
};

struct Frame {
  int16_t marginX;       // dal bordo dell'area attiva al lato esterno, sx e dx
  int16_t marginY;       // lo stesso, sopra e sotto
  Stroke stroke;
  const char* position;  // testo della legenda
};

constexpr Frame kFrames[] = {
    {15, 52, {0, {}}, "1 mm fuori"},
    {20, 57, {2, {kDot, kGap}}, "sul bordo"},
    {25, 62, {2, {kLongDash, kLongGap}}, "1 mm dentro"},
    {30, 67, {4, {kDash, kGap, kDot, kGap}}, "2 mm dentro"},
    {35, 72, {6, {kDash, kGap, kDot, kGap, kDot, kGap}}, "3 mm dentro"},
};

static_assert(MAT_OFFSET_X_PX >= -kFrames[0].marginX && MAT_OFFSET_X_PX <= kFrames[0].marginX &&
                  MAT_OFFSET_Y_PX >= -kFrames[0].marginY && MAT_OFFSET_Y_PX <= kFrames[0].marginY,
              "Con questo spostamento la cornice 1 esce dall'area attiva");

// --- Misure della parte centrale (§4.2) ------------------------------------
//
// Tutto sta nei 300x400 px centrati: x da 90 a 389, y da 200 a 599, prima
// dello spostamento.

constexpr int16_t kCrossSize = 40;
constexpr int16_t kTopTextBaseline = 350;
constexpr int16_t kLegendTop = 465;     // centro della prima riga
constexpr int16_t kLegendLine = 30;     // interlinea
constexpr int16_t kNumberX = 103;
constexpr int16_t kSampleX = 122;
// Con 144 px ogni tratto, disegnato a elementi interi, occupa almeno i
// 120 px chiesti dalla specifica (il più corto è quello a punti, 134 px).
constexpr int16_t kSampleLength = 144;
constexpr int16_t kPositionX = 280;
constexpr int16_t kTextHalfHeight = 6;  // mezza altezza delle cifre da 9 punti

// Linea orizzontale o verticale con l'angolo in alto a sinistra in (x, y).
// length è pari, quindi il centro cade tra due pixel e le due metà sono
// identiche. Un elemento che non sta intero prima dell'estremità si omette:
// tagliato, un trattino potrebbe sembrare un punto.
void drawLine(Adafruit_GFX& gfx, int16_t x, int16_t y, int16_t length, bool vertical,
              const Stroke& stroke, uint16_t color) {
  const auto segment = [&](int16_t from, int16_t size) {
    if (vertical) {
      gfx.fillRect(x, y + from, kThickness, size, color);
    } else {
      gfx.fillRect(x + from, y, size, kThickness, color);
    }
  };

  if (stroke.count == 0) {
    segment(0, length);
    return;
  }

  const int16_t half = length / 2;
  int16_t distance = stroke.length[0] / 2;  // dal centro all'elemento successivo
  segment(half - distance, stroke.length[0]);
  for (uint8_t i = 1; distance < half; i = (i + 1) % stroke.count) {
    const int16_t size = stroke.length[i];
    const bool black = i % 2 == 0;
    if (black && distance + size <= half) {
      segment(half + distance, size);
      segment(half - distance - size, size);
    }
    distance += size;
  }
}

void drawFrame(Adafruit_GFX& gfx, const Frame& frame, uint16_t color) {
  const int16_t left = frame.marginX + MAT_OFFSET_X_PX;
  const int16_t top = frame.marginY + MAT_OFFSET_Y_PX;
  const int16_t right = gfx.width() - frame.marginX - kThickness + MAT_OFFSET_X_PX;
  const int16_t bottom = gfx.height() - frame.marginY - kThickness + MAT_OFFSET_Y_PX;
  const int16_t width = gfx.width() - 2 * frame.marginX;
  const int16_t height = gfx.height() - 2 * frame.marginY;
  drawLine(gfx, left, top, width, false, frame.stroke, color);
  drawLine(gfx, left, bottom, width, false, frame.stroke, color);
  drawLine(gfx, left, top, height, true, frame.stroke, color);
  drawLine(gfx, right, top, height, true, frame.stroke, color);
}

void drawCross(Adafruit_GFX& gfx, uint16_t color) {
  const int16_t cx = gfx.width() / 2 + MAT_OFFSET_X_PX;
  const int16_t cy = gfx.height() / 2 + MAT_OFFSET_Y_PX;
  gfx.fillRect(cx - kCrossSize / 2, cy - kThickness / 2, kCrossSize, kThickness, color);
  gfx.fillRect(cx - kThickness / 2, cy - kCrossSize / 2, kThickness, kCrossSize, color);
}

// Scritta "ALTO" sopra la croce: dice qual è il verso giusto del display.
void drawTopText(Adafruit_GFX& gfx) {
  const char* text = "ALTO";
  int16_t x1 = 0;
  int16_t y1 = 0;
  uint16_t w = 0;
  uint16_t h = 0;
  gfx.setFont(&FreeSans12pt7b);
  gfx.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
  gfx.setCursor((gfx.width() - static_cast<int16_t>(w)) / 2 - x1 + MAT_OFFSET_X_PX,
                kTopTextBaseline + MAT_OFFSET_Y_PX);
  gfx.print(text);
}

void drawLegend(Adafruit_GFX& gfx, uint16_t color) {
  gfx.setFont(&FreeSans9pt7b);
  int16_t y = kLegendTop + MAT_OFFSET_Y_PX;
  int number = 1;
  for (const Frame& frame : kFrames) {
    gfx.setCursor(kNumberX + MAT_OFFSET_X_PX, y + kTextHalfHeight);
    gfx.print(number);
    drawLine(gfx, kSampleX + MAT_OFFSET_X_PX, y - kThickness / 2, kSampleLength, false,
             frame.stroke, color);
    gfx.setCursor(kPositionX + MAT_OFFSET_X_PX, y + kTextHalfHeight);
    gfx.print(frame.position);
    y += kLegendLine;
    ++number;
  }
}

}  // namespace

void draw(Adafruit_GFX& gfx, uint16_t black) {
  for (const Frame& frame : kFrames) {
    drawFrame(gfx, frame, black);
  }
  drawCross(gfx, black);
  gfx.setTextColor(black);
  drawTopText(gfx);
  drawLegend(gfx, black);
}

}  // namespace center_target
