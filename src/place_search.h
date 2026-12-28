// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Ricerca della località con la Geocoding API di Open-Meteo (§5 della
// specifica v0.5): pulizia del testo, seconda ricerca dopo un errore di
// battitura, somiglianza dei nomi.

#pragma once

#include <Arduino.h>

#include <vector>

#include "weather_source.h"

namespace place_search {

struct Place {
  String name;
  String province;  // sigla ("FR") se conosciuta, altrimenti il nome; può mancare
  String region;    // può mancare
  weather_source::Location location;
  uint32_t population;  // 0 se sconosciuta
};

struct Result {
  weather_source::Error error = weather_source::Error::kNone;  // stessi motivi del meteo
  int httpStatus = 0;
  bool suggestions = false;  // risultati della seconda ricerca: "Forse cercavi"
  std::vector<Place> places;
};

// Cerca un testo già pulito con cleanText(). Richiede rete e DNS, e
// nessun'altra connessione sicura aperta; bloccante, al massimo due volte
// PLACE_TOTAL_TIMEOUT_MS.
Result search(const String& text);

// Nome da mostrare e salvare: "Frosinone (FR, Lazio)".
String label(const Place& place);

// --- Funzioni pure, usate anche dalle verifiche automatiche -----------------------

// Toglie gli spazi ai bordi e quelli doppi.
String cleanText(const String& text);

// Numero di caratteri, non di byte.
size_t charCount(const String& text);

// true per un CAP: esattamente 5 cifre.
bool isPostcode(const String& text);

// Testo della seconda ricerca (§5.3): fino alla quarta lettera, o alla terza
// se le lettere sono quattro. Spazi e apostrofi non contano come lettere,
// altrimenti "San Giovanini" cercherebbe solo "San". Vuoto se il testo è già
// così corto: la ricerca sarebbe la stessa.
String prefixForRetry(const String& text);

// Distanza di edit tra due nomi, senza maiuscole e accenti.
unsigned editDistance(const String& a, const String& b);

// Ordina per somiglianza con text; a parità, prima chi ha più abitanti.
void sortBySimilarity(std::vector<Place>& places, const String& text);

// Sigla di una provincia dal nome usato da Open-Meteo ("Provincia di
// Frosinone" -> "FR"). nullptr se non è tra quelle conosciute.
const char* provinceCode(const String& name);

// Interpreta una risposta e aggiunge a out i centri abitati, senza doppioni.
weather_source::Error parseResponse(const char* body, size_t len, std::vector<Place>& out);

}  // namespace place_search
