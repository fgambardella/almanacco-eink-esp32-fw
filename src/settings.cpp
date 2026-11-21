// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "settings.h"

#include <Preferences.h>

namespace settings {

namespace {

constexpr const char* kNamespace = "almanacco";

// Versione dello schema delle impostazioni. v0.2 = 1. Aggiungere un campo
// non richiede di cambiarla: si cambia solo se un campo esistente cambia
// significato o formato, e allora load() farà la migrazione.
constexpr uint16_t kSchemaVersion = 1;

// Nomi delle chiavi (NVS accetta al massimo 15 caratteri).
constexpr const char* kKeySchema = "schema";
constexpr const char* kKeyWifiSsid = "wifi_ssid";
constexpr const char* kKeyWifiPass = "wifi_pass";
constexpr const char* kKeyApPass = "ap_pass";

// Apre il namespace in scrittura e, se è la prima volta, registra la
// versione dello schema. Le chiavi già presenti non vengono toccate.
bool openForWrite(Preferences& prefs) {
  if (!prefs.begin(kNamespace, false)) {
    Serial.println("Impostazioni: impossibile aprire la flash (NVS)");
    return false;
  }
  if (prefs.getUShort(kKeySchema, 0) != kSchemaVersion) {
    prefs.putUShort(kKeySchema, kSchemaVersion);
  }
  return true;
}

}  // namespace

Settings load() {
  Settings s;
  Preferences prefs;
  // In sola lettura: se il namespace non esiste ancora (flash appena
  // cancellata) begin() fallisce e restituiamo impostazioni vuote.
  if (!prefs.begin(kNamespace, true)) {
    return s;
  }
  // isKey() evita che getString() stampi un errore per le chiavi mancanti.
  if (prefs.isKey(kKeyWifiSsid)) s.wifiSsid = prefs.getString(kKeyWifiSsid);
  if (prefs.isKey(kKeyWifiPass)) s.wifiPass = prefs.getString(kKeyWifiPass);
  if (prefs.isKey(kKeyApPass)) s.apPass = prefs.getString(kKeyApPass);
  prefs.end();
  return s;
}

bool saveWifi(const String& ssid, const String& pass) {
  Preferences prefs;
  if (!openForWrite(prefs)) {
    return false;
  }
  // putString() restituisce il numero di byte scritti: 0 è un errore solo
  // se la stringa non era vuota (rete aperta = password vuota).
  const bool ok = prefs.putString(kKeyWifiSsid, ssid) == ssid.length() &&
                  prefs.putString(kKeyWifiPass, pass) == pass.length();
  prefs.end();
  return ok;
}

bool saveApPass(const String& apPass) {
  Preferences prefs;
  if (!openForWrite(prefs)) {
    return false;
  }
  const bool ok = prefs.putString(kKeyApPass, apPass) == apPass.length();
  prefs.end();
  return ok;
}

}  // namespace settings
