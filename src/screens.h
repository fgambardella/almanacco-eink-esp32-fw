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

#include "day_layout.h"
#include "setup_check.h"

namespace screens {

// Esito di un refresh completo.
enum class RefreshOutcome {
  kOk,           // riuscito
  kBusyTimeout,  // BUSY ancora basso alla fine: la libreria è andata in timeout
  kTooShort,     // BUSY libero, ma il refresh è durato troppo poco per essere vero
};

// Modalità pulizia schermo: tutto il pannello bianco.
RefreshOutcome showBlank();

// Modalità centramento: cinque cornici di prova, croce e legenda.
RefreshOutcome showCenterTarget();

// Schermata della giornata (§6 della v0.6): impagina, disegna e ne scrive il
// riassunto in seriale.
RefreshOutcome showDay(const day_layout::Input& input);

// Schermata 1 "Istruzioni": nome e password dell'hotspot, indirizzo della pagina.
RefreshOutcome showInstructions(const String& apSsid, const String& apPass);

// Schermata 2 "Esito" della prova sulla rete wifiSsid, calendario compreso.
// weatherLine è la riga "Meteo: ..." (§8.1 della v0.5).
// timeLine dice se l'ora è arrivata (vuota se la prova è fallita prima);
// nextUpdateLine è la riga "Prossimo aggiornamento: ..." (§6 della v0.3).
RefreshOutcome showResult(const String& wifiSsid, const setup_check::Outcome& result,
                          const String& weatherLine, const String& timeLine,
                          const String& nextUpdateLine);

// Schermata 3 "Configurazione non completata".
RefreshOutcome showNotConfigured();

}  // namespace screens
