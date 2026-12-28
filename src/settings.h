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

#include "weather_source.h"

namespace settings {

struct Settings {
  String wifiSsid;  // nome della rete di casa (fino a 32 byte, anche non ASCII)
  String wifiPass;  // password della rete di casa: non va MAI stampata né inviata alla pagina
  String apPass;    // password dell'hotspot della cornice
  // Collegamento al calendario (v0.4): presenti entrambi o nessuno. Come la
  // password, non vanno MAI stampati né inviati alla pagina.
  String calUrl;  // URL dello script, senza # e chiave
  String calKey;  // chiave dello script
  // Località del meteo (v0.5): nome e coordinate presenti tutti o nessuno. Il
  // nome si può stampare, le coordinate no.
  String placeName;  // "Frosinone (FR, Lazio)"
  weather_source::Location place = {0, 0};

  bool hasWifi() const { return wifiSsid.length() > 0; }
  bool hasCalendar() const { return calUrl.length() > 0 && calKey.length() > 0; }
  bool hasPlace() const { return placeName.length() > 0; }
};

// Legge le impostazioni. I campi mancanti restano stringhe vuote. Un
// collegamento al calendario o una località incompleti o rovinati valgono
// come assenti e si segnalano in seriale.
Settings load();

// Salva nome e password della rete di casa (da chiamare solo dopo che la
// prova di connettività ha superato i passi 1 e 2).
bool saveWifi(const String& ssid, const String& pass);

// Salva la password dell'hotspot.
bool saveApPass(const String& apPass);

// Salva il collegamento al calendario (URL e chiave già controllati).
bool saveCalendar(const String& url, const String& key);

// Rimuove il collegamento al calendario.
bool clearCalendar();

// Salva la località del meteo, scelta dall'utente nell'elenco.
bool savePlace(const String& name, const weather_source::Location& place);

// Rimuove la località del meteo.
bool clearPlace();

}  // namespace settings
