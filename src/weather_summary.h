// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Calcolo delle condizioni peggiori da adesso a fine giornata, testi che ne
// derivano e regola degli scaricamenti (§6.1, §7 e §8 della specifica v0.5).
//
// Solo funzioni pure: non conoscono rete, display né orologio. Ora di
// riferimento e dati arrivano come parametri, così le verifiche automatiche
// le provano con istanti fissi.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_pins.h"
#include "fonts/fonts.h"
#include "weather_source.h"

namespace weather_summary {

// Livelli di ogni categoria, dal migliore al peggiore: l'ordine conta.
enum class Sky : uint8_t {
  kClear,
  kPartlyCloudy,
  kOvercast,
  kDrizzle,
  kRain,
  kFreezingRain,
  kThunderstorm,
};
enum class Snow : uint8_t { kLight, kModerate, kHeavy };
enum class Fog : uint8_t { kMist, kFog, kThin, kDense, kVeryDense };

// Condizione peggiore di una categoria nelle ore rimanenti.
struct Worst {
  bool present;
  uint8_t level;      // valore di Sky, Snow o Fog
  uint8_t intensity;  // solo per il cielo: a parità di livello vince la maggiore
  uint8_t hour;       // ora locale in cui comincia
  // Lo stesso livello in tutte le ore rimanenti con un dato valido, e le ore
  // rimanenti sono più di una.
  bool untilEvening;
};

struct Summary {
  bool available;      // almeno un'ora rimanente con un codice valido
  uint8_t firstHour;   // ore rimanenti: da firstHour...
  uint8_t hoursLeft;   // ...per hoursLeft ore (23 o 25 il giorno del cambio d'ora)
  Worst sky;
  Worst snow;
  Worst fog;
  bool hasProbability;
  uint8_t probability;
  bool hasTemps;
  int8_t minC;
  int8_t maxC;
};

// Calcola il riepilogo all'ora di riferimento referenceS.
Summary compute(const weather_source::Forecast& forecast, int64_t referenceS);

// --- Uso dei dati in memoria ---------------------------------------------------

// true se i dati si possono usare: stessa località, meno di WEATHER_MAX_AGE_S
// e almeno un'ora rimanente del giorno di riferimento (§6.3).
bool isUsable(const weather_source::Forecast& forecast, const weather_source::Location& location,
              int64_t referenceS, int64_t nowS);

// true se a questa ora di riferimento è previsto uno scaricamento (§6.1).
bool isDownloadTime(int64_t referenceS, uint32_t intervalS);

// Regola completa del §6.1: ora prevista, ultimo scaricamento fallito oppure
// nessun dato utilizzabile (dopo un RESET, un altro giorno, un'altra
// località).
bool shouldDownload(int64_t referenceS, uint32_t intervalS, bool lastFailed, bool usable);

// Prossima ora di riferimento con uno scaricamento previsto, dopo referenceS.
int64_t nextDownloadS(int64_t referenceS, uint32_t intervalS);

// true se dopo questi dati era previsto un altro scaricamento, che non è
// riuscito: la schermata dice di che ora sono.
bool isStale(const weather_source::Forecast& forecast, int64_t referenceS, uint32_t intervalS);

// --- Testi -----------------------------------------------------------

constexpr size_t kLineSize = 48;
constexpr size_t kMaxLines = 7;

struct Line {
  char text[kLineSize];
  bool indented;
};

struct Lines {
  uint8_t count;
  Line line[kMaxLines];
};

// Blocco del meteo della schermata 4 (§8.2). staleTime è l'ora dei dati
// ("HH:MM") se sono vecchi, altrimenti nullptr.
Lines buildLines(const Summary& summary, const char* staleTime);

// Testi del meteo per la schermata della giornata (§6.2 della v0.6), in
// UTF-8. Una stringa vuota è una parte da omettere.
struct DayTexts {
  bool available;            // false: solo "Meteo non disponibile"
  uint8_t count;             // condizioni, al massimo tre
  char condition[3][40];     // "pioggia alle 17", iniziale minuscola
  fonts::Icon icon;          // valida se count > 0
  char temps[24];            // "Min 3°, max 11°"
  char rain[32];             // "Pioggia fino al 70%"
  char source[40];           // "da Open-Meteo, dati delle 06:00"
};
// staleTime come in buildLines().
DayTexts buildDayTexts(const Summary& summary, const char* staleTime);

// "ore rimanenti 14-24: temporale ore 17, pioggia 70%", per la seriale (§8.3).
void formatSerial(char* out, size_t size, const Summary& summary);

}  // namespace weather_summary
