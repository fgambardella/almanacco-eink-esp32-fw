// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Filtro degli eventi conclusi (§6 della specifica v0.4) ed elenco in
// seriale (§5.6). Non dipende dalla fonte degli eventi né dal display.

#pragma once

#include "event_source.h"

namespace event_view {

// true se l'evento è finito all'ora piena di riferimento (refMin, minuti
// dalla mezzanotte; -1 = riferimento mancante, nulla è concluso).
bool isConcluded(const event_source::Event& e, int16_t refMin);
bool isConcluded(bool allDay, int16_t startMin, int16_t endMin, int16_t refMin);

// Stampa in seriale misure, esito ed elenco completo, con "(concluso)"
// accanto agli eventi nascosti dal display. Titoli in UTF-8.
void print(const event_source::Result& r, const event_source::EventList& list, int16_t refMin);

}  // namespace event_view
