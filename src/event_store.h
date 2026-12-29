// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Lista degli eventi da cui si disegna sempre la schermata della giornata
// (§5 della specifica v0.6), con i titoli già nella codifica dei font.

#pragma once

#include <stdint.h>

#include "board_pins.h"
#include "event_source.h"

namespace event_store {

struct Event {
  int16_t startMin;  // come in event_source::Event
  int16_t endMin;
  bool allDay;
  char title[EVENT_STORED_TITLE_CHARS + 1];  // codifica di text_encoding.h
};

// Circa 1,3 KB. Niente costruttori: sta in memoria RTC, e tutta a zero vale
// come "nessuna lista".
struct List {
  char date[event_source::kDateSize];  // vuota se non c'è una lista
  uint16_t total;                      // eventi del giorno, anche oltre quelli conservati
  uint8_t ignored;                     // calendari non letti
  uint8_t count;
  Event events[EVENTS_MAX_COUNT];
};

// Copia una risposta valida.
void store(List& out, const event_source::EventList& list);

// true se la lista è del giorno dell'ora piena di riferimento. Senza
// riferimento (0) vale qualunque lista ricevuta.
bool isValidFor(const List& list, int64_t referenceS);

}  // namespace event_store
