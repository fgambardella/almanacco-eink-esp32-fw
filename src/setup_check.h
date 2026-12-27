// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Prova completa con il portale (§5.2 della specifica v0.4): associazione,
// IP e DNS, poi la richiesta degli eventi se c'è un collegamento al
// calendario, altrimenti generate_204 come nella v0.3.

#pragma once

#include "connectivity_check.h"
#include "event_source.h"

namespace setup_check {

struct Outcome {
  connectivity_check::Result net;
  bool linked = false;       // la prova aveva un collegamento al calendario
  bool eventsTried = false;  // richiesta fatta (il DNS era riuscito)
  event_source::Result events;
  uint16_t eventsTotal = 0;  // eventi di oggi, se events.ok
  uint8_t ignored = 0;       // calendari non letti, se events.ok

  // Passo "internet" riuscito: generate_204, oppure almeno una connessione
  // sicura a Google durante la richiesta degli eventi.
  bool internetOk() const { return linked ? eventsTried && events.connected : net.ok; }
};

// Bloccante. link nullptr = nessun collegamento. La richiesta è senza data:
// in questo momento l'ora può non essere sincronizzata.
Outcome run(const char* ssid, const char* pass, const event_source::Link* link,
            connectivity_check::StepCallback onStep = nullptr);

}  // namespace setup_check
