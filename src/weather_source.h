// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Fonte del meteo: interfaccia e formato interno (§6 e §9 della specifica
// v0.5).
//
// Il resto del firmware conosce solo questo file. Chi interroga davvero il
// servizio (oggi Open-Meteo, weather_source_openmeteo) realizza fetch() ed è
// sostituibile senza toccare calcolo, ciclo e schermate.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_pins.h"

namespace weather_source {

// Coordinate in centesimi di grado (circa 1 km). Numeri interi: così due
// località si confrontano senza errori di arrotondamento.
struct Location {
  int32_t latCenti;
  int32_t lonCenti;
  bool operator==(const Location& o) const {
    return latCenti == o.latCenti && lonCenti == o.lonCenti;
  }
};

// true se le coordinate esistono sulla Terra.
bool isValidLocation(const Location& location);

// Valore di code e probability quando il dato manca.
constexpr uint8_t kMissing = 0xFF;
constexpr int8_t kMissingTemp = INT8_MIN;

// Visibilità, dalla peggiore: per il calcolo bastano le fasce (§7.2).
enum class Visibility : uint8_t {
  kVeryDense,  // sotto VISIBILITY_VERY_DENSE_M
  kDense,
  kFog,        // sotto VISIBILITY_FOG_M
  kMist,       // fino a VISIBILITY_MIST_MAX_M compresi
  kGood,
  kMissing,
};
Visibility classifyVisibility(float meters);

// Un dato orario, 3 byte.
struct Point {
  uint8_t code;         // codice WMO conosciuto, oppure kMissing
  uint8_t probability;  // 0-100, oppure kMissing
  Visibility visibility;
};

struct Day {
  uint32_t date;  // AAAAMMGG, 0 se manca
  int8_t minC;    // gradi interi, oppure kMissingTemp
  int8_t maxC;
};

// Previsioni di oggi e domani. Sta in memoria RTC (circa 200 byte): niente
// costruttori, e tutta a zero vale come "nessun dato".
struct Forecast {
  bool valid;
  uint8_t count;  // dati presenti in points
  Point points[WEATHER_POINTS];
  Day days[2];
  Location location;
  int64_t baseS;           // istante di points[0]; gli altri seguono di ora in ora
  int64_t fetchedS;        // istante dello scaricamento
  int64_t fetchedForS;     // ora piena di riferimento dello scaricamento, 0 se mancava
};

enum class Error : uint8_t {
  kNone = 0,
  kConnection,       // connessione
  kTimeout,          // tempo scaduto
  kQuota,            // quota esaurita (HTTP 429)
  kHttpStatus,       // HTTP <codice>
  kInvalidResponse,  // risposta non valida
};

struct Result {
  bool ok = false;
  Error error = Error::kNone;
  int httpStatus = 0;
  uint32_t connectMs = 0;
  uint32_t totalMs = 0;
  size_t bytes = 0;
  uint32_t minFreeHeap = 0;  // memoria libera minima dall'avvio, in byte
};

// Scarica le previsioni. Richiede rete e DNS funzionanti e nessun'altra
// connessione sicura aperta; bloccante, al massimo circa
// WEATHER_TOTAL_TIMEOUT_MS; nessun nuovo tentativo. referenceS è l'ora piena
// di riferimento (0 se manca: vale il giorno corrente secondo il servizio),
// nowS l'ora attuale. out cambia solo se il risultato è ok.
Result fetch(const Location& location, int64_t referenceS, int64_t nowS, Forecast& out);

// Testo dell'errore in ASCII, per seriale e display.
void formatError(char* out, size_t size, Error error, int httpStatus);

// Stampa misure ed esito di uno scaricamento (§8.3).
void print(const Result& r, const Forecast& forecast);

// --- Giorni locali, funzioni pure ---------------------------------------------

// Mezzanotte locale con cui comincia il giorno di t, spostata di days giorni.
// Conta sul calendario: nei cambi d'ora un giorno dura 23 o 25 ore.
int64_t localMidnight(int64_t t, int days);

// Data locale di t come AAAAMMGG.
uint32_t localDate(int64_t t);

}  // namespace weather_source
