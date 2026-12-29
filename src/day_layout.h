// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Calcoli della schermata della giornata (§6 della specifica v0.6).
//
// Funzione pura: riceve dati e ora di riferimento, restituisce testi, righe,
// posizioni ed evento evidenziato. Il disegno è in day_screen. Le coordinate
// sono relative all'angolo in alto a sinistra della zona sicura; i testi del
// risultato sono nella codifica dei font, pronti da disegnare.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_pins.h"
#include "event_store.h"
#include "weather_summary.h"

namespace day_layout {

struct Input {
  int64_t referenceS;  // ora piena di riferimento, 0 se manca

  bool linked;                    // calendario collegato
  // Lista conservata; si usa solo se è valida per il giorno di riferimento.
  const event_store::List* list;
  // L'ultimo tentativo è fallito perché Google rifiuta il codice.
  bool codeRejected;

  bool hasPlace;  // località impostata: senza, nessun blocco del meteo
  weather_summary::DayTexts weather;

  bool lastOk;          // ultimo tentativo riuscito
  bool hasUpdate;       // almeno un successo dal RESET
  int64_t lastUpdateS;  // istante dell'ultimo successo, 0 se l'ora non era nota
};

constexpr size_t kTextSize = 64;

struct Text {
  char text[kTextSize];
  int16_t baseline;
};

// Che cosa c'è nella colonna dell'orario; decide i font (§6.3).
enum class TimeStyle : uint8_t {
  kRange,    // "09:00" / "10:00", o solo la prima riga
  kUntil,    // "fino alle" / "11:00"
  kOnwards,  // "22:00" / "in poi"
  kAllDay,   // "Tutto il" / "giorno"
};

struct Row {
  int16_t top;
  int16_t height;
  bool highlighted;
  bool separator;  // filetto subito sotto la riga
  TimeStyle style;
  Text time[2];    // la seconda può essere vuota
  uint8_t titleLines;
  Text title[2];
};

struct Layout {
  Text date;

  uint8_t conditionCount;
  Text condition[3];
  uint8_t detailCount;  // temperature e pioggia; o "Meteo non disponibile"
  Text detail[2];
  Text source;          // vuota se non c'è
  bool hasIcon;
  fonts::Icon icon;
  int16_t iconBaseline;

  int16_t ruleTop;      // filetto di 3 px sotto data e meteo

  uint8_t rowCount;
  Row rows[DAY_ROWS_MAX];
  Text others;          // "e altri 2 impegni", vuota se non serve
  uint8_t messageLines;
  Text message[2];      // al posto degli eventi

  Text notice;          // avviso, vuoto se non c'è
  Text update;          // riga di aggiornamento
  Text version;         // nome e versione, a destra sulla stessa riga
  int16_t versionX;

  // Per la seriale (§8).
  uint16_t remaining;    // eventi non conclusi, anche quelli non mostrati
  uint8_t highlighted;   // riga evidenziata contata da 1, 0 se nessuna
  int16_t listBottom;    // fine dell'elenco, riga finale compresa
  int16_t listLimit;     // fine dello spazio disponibile
};

// Impagina in una zona di width x height pixel. Il risultato occupa circa
// 3 KB: chi chiama lo tiene in memoria statica, non sullo stack.
void compute(Layout& out, const Input& in, int16_t width = SAFE_WIDTH,
             int16_t height = SAFE_HEIGHT);

// Misure usate anche dal disegno.
constexpr int16_t kRowPaddingX = 8;    // spazio a sinistra e a destra nelle righe
constexpr int16_t kTitleX = 90;        // inizio dei titoli
constexpr int16_t kRuleHeight = 3;     // filetto sotto il meteo
constexpr int16_t kIconColumn = 56;    // colonna dell'icona, a destra

}  // namespace day_layout
