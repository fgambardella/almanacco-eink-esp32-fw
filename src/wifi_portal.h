// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Hotspot della cornice, captive portal (DNS) e pagina di configurazione,
// con lo spegnimento per inattività (§5.2-5.4 della specifica).

#pragma once

#include <Arduino.h>

#include "connectivity_check.h"
#include "settings.h"

namespace wifi_portal {

struct Outcome {
  // true se dalla pagina è arrivata una rete che ha superato i passi 1-2
  // della prova: in quel caso è già stata salvata e check contiene l'esito.
  bool configured = false;
  String ssid;
  connectivity_check::Result check;
};

// Accende la radio in modalità AP+STA e, se manca, genera e salva la
// password dell'hotspot (§5.1 passo 4).
void startRadio(settings::Settings& s);

// Apre l'hotspot, disegna la schermata 1 e serve la pagina finché l'hotspot
// non si spegne (inattività, tetto massimo o configurazione riuscita).
// All'uscita l'hotspot e i server sono spenti e la radio resta in modalità
// STA (collegata alla rete di casa se configured è true). Aggiorna s se una
// nuova rete viene salvata.
Outcome run(settings::Settings& s);

}  // namespace wifi_portal
