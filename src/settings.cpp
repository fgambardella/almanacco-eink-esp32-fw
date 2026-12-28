// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "settings.h"

#include <Preferences.h>

#include "calendar_code.h"

namespace settings {

namespace {

constexpr const char* kNamespace = "almanacco";

// Versione dello schema delle impostazioni: 1 = v0.2, 2 = v0.4 (aggiunti
// cal_url e cal_key), 3 = v0.5 (aggiunti met_nome, met_lat e met_lon). I
// campi delle versioni precedenti non cambiano, quindi si conservano senza
// nessuna migrazione.
constexpr uint16_t kSchemaVersion = 3;

// Nomi delle chiavi (NVS accetta al massimo 15 caratteri).
constexpr const char* kKeySchema = "schema";
constexpr const char* kKeyWifiSsid = "wifi_ssid";
constexpr const char* kKeyWifiPass = "wifi_pass";
constexpr const char* kKeyApPass = "ap_pass";
constexpr const char* kKeyCalUrl = "cal_url";
constexpr const char* kKeyCalKey = "cal_key";
constexpr const char* kKeyPlaceName = "met_nome";
// In centesimi di grado: la cornice conosce la posizione a circa 1 km.
constexpr const char* kKeyPlaceLat = "met_lat";
constexpr const char* kKeyPlaceLon = "met_lon";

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
  if (prefs.isKey(kKeyCalUrl)) s.calUrl = prefs.getString(kKeyCalUrl);
  if (prefs.isKey(kKeyCalKey)) s.calKey = prefs.getString(kKeyCalKey);
  const bool hasName = prefs.isKey(kKeyPlaceName);
  const bool hasLat = prefs.isKey(kKeyPlaceLat);
  const bool hasLon = prefs.isKey(kKeyPlaceLon);
  if (hasName) s.placeName = prefs.getString(kKeyPlaceName);
  if (hasLat) s.place.latCenti = prefs.getInt(kKeyPlaceLat);
  if (hasLon) s.place.lonCenti = prefs.getInt(kKeyPlaceLon);
  prefs.end();

  if ((hasName || hasLat || hasLon) &&
      !(s.placeName.length() > 0 && hasLat && hasLon && weather_source::isValidLocation(s.place))) {
    Serial.println("Impostazioni: localita' del meteo incompleta, considerata assente");
    s.placeName = "";
    s.place = {0, 0};
  }

  const bool anyCalendar = s.calUrl.length() > 0 || s.calKey.length() > 0;
  if (anyCalendar && !(calendar_code::isValidUrl(s.calUrl.c_str()) &&
                       calendar_code::isValidKey(s.calKey.c_str()))) {
    Serial.println("Impostazioni: collegamento al calendario incompleto, considerato assente");
    s.calUrl = "";
    s.calKey = "";
  }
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

bool saveCalendar(const String& url, const String& key) {
  Preferences prefs;
  if (!openForWrite(prefs)) {
    return false;
  }
  // L'URL si toglie prima e si riscrive per ultimo: se la corrente manca a
  // metà resta un collegamento incompleto, che si riconosce, e non un URL
  // nuovo con la chiave vecchia.
  prefs.remove(kKeyCalUrl);
  const bool ok = prefs.putString(kKeyCalKey, key) == key.length() &&
                  prefs.putString(kKeyCalUrl, url) == url.length();
  prefs.end();
  return ok;
}

bool clearCalendar() {
  Preferences prefs;
  if (!openForWrite(prefs)) {
    return false;
  }
  prefs.remove(kKeyCalUrl);
  prefs.remove(kKeyCalKey);
  const bool ok = !prefs.isKey(kKeyCalUrl) && !prefs.isKey(kKeyCalKey);
  prefs.end();
  return ok;
}

bool savePlace(const String& name, const weather_source::Location& place) {
  Preferences prefs;
  if (!openForWrite(prefs)) {
    return false;
  }
  // Come per il calendario: il nome si toglie prima e si riscrive per
  // ultimo, così un salvataggio interrotto si riconosce e non lascia un nome
  // con le coordinate di un altro comune.
  prefs.remove(kKeyPlaceName);
  const bool ok = prefs.putInt(kKeyPlaceLat, place.latCenti) == sizeof(int32_t) &&
                  prefs.putInt(kKeyPlaceLon, place.lonCenti) == sizeof(int32_t) &&
                  prefs.putString(kKeyPlaceName, name) == name.length();
  prefs.end();
  return ok;
}

bool clearPlace() {
  Preferences prefs;
  if (!openForWrite(prefs)) {
    return false;
  }
  prefs.remove(kKeyPlaceName);
  prefs.remove(kKeyPlaceLat);
  prefs.remove(kKeyPlaceLon);
  const bool ok =
      !prefs.isKey(kKeyPlaceName) && !prefs.isKey(kKeyPlaceLat) && !prefs.isKey(kKeyPlaceLon);
  prefs.end();
  return ok;
}

}  // namespace settings
