// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Impostazioni salvate nella flash (NVS) tramite Preferences.
//
// Tutte le impostazioni stanno nel namespace "almanacco", con una chiave di
// versione dello schema: le versioni successive aggiungono campi senza
// toccare quelli esistenti, e se un giorno servirà cambiare il formato di un
// campo la versione dirà quale migrazione fare.

#pragma once

#include <Arduino.h>

namespace settings {

struct Settings {
  String wifiSsid;  // nome della rete di casa (fino a 32 byte, anche non ASCII)
  String wifiPass;  // password della rete di casa: non va MAI stampata né inviata alla pagina
  String apPass;    // password dell'hotspot della cornice

  bool hasWifi() const { return wifiSsid.length() > 0; }
};

// Legge le impostazioni. I campi mancanti restano stringhe vuote.
Settings load();

// Salva nome e password della rete di casa (da chiamare solo dopo che la
// prova di connettività ha superato i passi 1 e 2).
bool saveWifi(const String& ssid, const String& pass);

// Salva la password dell'hotspot.
bool saveApPass(const String& apPass);

}  // namespace settings
