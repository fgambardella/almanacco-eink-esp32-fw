// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Funzioni pure della fonte Open-Meteo, esposte solo per le verifiche
// automatiche: il resto del firmware usa weather_source.h.

#pragma once

#include "weather_source.h"

namespace weather_source_openmeteo {

// Interpreta una risposta della Forecast API (§6.2) e riempie out, che
// cambia solo se il risultato è kNone. Della località e degli istanti di
// scaricamento si occupa chi chiama.
weather_source::Error parseResponse(const char* body, size_t len, int64_t referenceS,
                                    weather_source::Forecast& out);

}  // namespace weather_source_openmeteo
