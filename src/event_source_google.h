// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Funzioni pure della fonte Google, esposte solo per le verifiche
// automatiche: il resto del firmware usa event_source.h.

#pragma once

#include "event_source.h"

namespace event_source_google {

// Controllo della destinazione del reindirizzamento (§5.4.2 della v0.4).
// kNone se è ammessa: in quel caso *path punta al percorso dentro location
// (comincia con '/'). kAccessDenied se Google chiede di accedere,
// kInvalidResponse per ogni altra destinazione.
event_source::Error checkRedirect(const char* location, const char** path);

// Interpreta la risposta dello script (§3.4) e riempie out, valida solo se il
// risultato è kNone. requestedDate è la data inviata, nullptr se non è stata
// inviata. scriptCode (facoltativo) riceve il codice di errore dello script,
// se è uno di quelli previsti.
event_source::Error parseResponse(const char* body, size_t len, const char* requestedDate,
                                  event_source::EventList& out, const char** scriptCode = nullptr);

}  // namespace event_source_google
