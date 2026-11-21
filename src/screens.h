// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Schermate del display (§6 della specifica).
//
// Ogni funzione esegue un ciclo completo con la driver board accesa solo
// per il tempo del refresh: PWR alto, inizializzazione, disegno, refresh
// completo, ibernazione, PWR basso. Un errore del display viene stampato in
// seriale (con la lista di controllo della v0.1) ma non ferma il firmware.

#pragma once

#include <Arduino.h>

#include "connectivity_check.h"

namespace screens {

// Esito di un refresh completo.
enum class RefreshOutcome {
  kOk,           // riuscito
  kBusyTimeout,  // BUSY ancora basso alla fine: la libreria è andata in timeout
  kTooShort,     // BUSY libero, ma il refresh è durato troppo poco per essere vero
};

// Modalità pulizia schermo: tutto il pannello bianco.
RefreshOutcome showBlank();

// Schermata 1 "Istruzioni": nome e password dell'hotspot, indirizzo della pagina.
RefreshOutcome showInstructions(const String& apSsid, const String& apPass);

// Schermata 2 "Esito" della prova di connettività sulla rete wifiSsid.
RefreshOutcome showResult(const String& wifiSsid, const connectivity_check::Result& result);

// Schermata 3 "Configurazione non completata".
RefreshOutcome showNotConfigured();

}  // namespace screens
