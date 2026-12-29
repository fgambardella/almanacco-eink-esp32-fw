// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Come si presentano gli eventi: filtro di quelli conclusi, testi degli
// orari, titoli in ASCII per il display, elenco in seriale (§5.6 e §6 della
// specifica v0.4). Non dipende dalla fonte degli eventi né dal display.

#pragma once

#include "event_source.h"

namespace event_view {

// true se l'evento è finito all'ora piena di riferimento (refMin, minuti
// dalla mezzanotte; -1 = riferimento mancante, nulla è concluso).
bool isConcluded(const event_source::Event& e, int16_t refMin);
bool isConcluded(bool allDay, int16_t startMin, int16_t endMin, int16_t refMin);

// Eventi da mostrare sul display.
struct Visible {
  uint8_t index[EVENTS_SHOWN_MAX];  // posizioni nella lista
  uint8_t shown;                    // quanti sono in index
  uint8_t concluded;                // nascosti perché conclusi
  uint16_t others;                  // né mostrati né conclusi: "... e altri N"
};
// maxShown: quanti eventi al massimo, mai più di EVENTS_SHOWN_MAX.
Visible select(const event_source::EventList& list, int16_t refMin,
               size_t maxShown = EVENTS_SHOWN_MAX);

// "Nessun evento oggi", "Nessun altro evento oggi", oppure nullptr se c'è
// qualcosa da mostrare.
const char* emptyText(const event_source::EventList& list, const Visible& v);

// Orario per il display: "Tutto il giorno", "fino alle 11:00",
// "dalle 21:00", "15:30-16:15".
void formatWhen(char* out, size_t size, const event_source::Event& e);

// Copia un testo UTF-8 sostituendo ogni carattere non ASCII con UN "?": i
// font fino alla v0.6 hanno solo l'ASCII.
void toAscii(char* out, size_t size, const char* utf8);

// Stampa in seriale misure, esito ed elenco completo, con "(concluso)"
// accanto agli eventi nascosti dal display. Titoli in UTF-8.
void print(const event_source::Result& r, const event_source::EventList& list, int16_t refMin);

}  // namespace event_view
