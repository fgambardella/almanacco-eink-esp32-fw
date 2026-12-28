// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "self_check_weather.h"

#ifdef ALMANACCO_FAST_CYCLE

#include <Arduino.h>

#include <string.h>

#include <initializer_list>
#include <memory>
#include <new>
#include <vector>

#include "place_search.h"
#include "weather_source.h"
#include "weather_source_openmeteo.h"
#include "weather_summary.h"

namespace self_check {

namespace {

using place_search::Place;
using weather_source::Error;
using weather_source::Forecast;
using weather_source::kMissing;
using weather_source::kMissingTemp;
using weather_source::Point;
using weather_source::Visibility;

int* g_ok = nullptr;
int* g_errors = nullptr;

void reportText(const char* group, const char* name, const char* got, const char* expected) {
  const bool pass = strcmp(got, expected) == 0;
  ++*(pass ? g_ok : g_errors);
  Serial.printf("Verifica %s (%s): %s, atteso %s: %s\n", group, name, got, expected,
                pass ? "OK" : "ERRORE");
}

void reportBool(const char* group, const char* name, bool got, bool expected) {
  reportText(group, name, got ? "si" : "no", expected ? "si" : "no");
}

// Istanti UTC delle mezzanotti italiane, calcolati con `date -u`.
constexpr int64_t kHourS = 3600;
constexpr int64_t kDec28 = 1798412400;   // 28/12/2026 00:00 CET
constexpr int64_t kDec29 = 1798498800;   // 29/12/2026 00:00 CET
constexpr int64_t kMar28 = 1806188400;   // 28/03/2027 00:00 CET
constexpr int64_t kOct31 = 1824933600;   // 31/10/2027 00:00 CEST

constexpr float kNoVisibility = -1.0f;

struct Sample {
  int code;  // -1 = null
  float visibility;
  int probability;  // -1 = null
};

// Un solo oggetto sullo heap per tutti i casi: lo stack serve ad altro.
Forecast* g_forecast = nullptr;

// Riempie i dati a partire dalle ore 00:00 di dayS: samples[0] è il dato
// delle 00:00, che chiude il giorno prima.
void setSamples(int64_t dayS, const std::vector<Sample>& samples) {
  Forecast& f = *g_forecast;
  f = Forecast();
  f.valid = true;
  f.baseS = dayS;
  for (const Sample& s : samples) {
    Point& p = f.points[f.count++];
    p.code = s.code < 0 ? kMissing : static_cast<uint8_t>(s.code);
    p.probability = s.probability < 0 ? kMissing : static_cast<uint8_t>(s.probability);
    p.visibility = s.visibility < 0 ? Visibility::kMissing
                                    : weather_source::classifyVisibility(s.visibility);
  }
}

// Righe del blocco del meteo unite da " | ", senza attribuzione.
String linesText(int64_t referenceS) {
  const weather_summary::Lines lines =
      weather_summary::buildLines(weather_summary::compute(*g_forecast, referenceS), nullptr);
  String out;
  for (uint8_t i = 0; i < lines.count; ++i) {
    if (strcmp(lines.line[i].text, "da Open-Meteo") == 0) {
      continue;
    }
    if (out.length() > 0) {
      out += " | ";
    }
    out += lines.line[i].text;
  }
  return out;
}

#define TITLE "Condizioni peggiori previste: | "

// --- Dati reali di Milano (Appendice A) -------------------------------------------

void runMilanCases() {
  static constexpr uint8_t kCodes[48] = {
      45, 45, 45, 45, 1, 0, 0, 45, 45, 45, 45, 1, 0, 0, 0, 0, 0, 0, 0, 0,  0,  0,  0,  0,
      0,  0,  0,  0,  0, 0, 45, 45, 45, 45, 45, 45, 3, 3, 2, 2, 1, 2, 3, 45, 45, 45, 45, 45};
  static constexpr uint16_t kVisibility[48] = {
      100,   100,   180,   200,   220,   480,   3860,  980,   540,   340,   11960, 16440,
      19360, 21920, 24120, 24120, 24120, 24120, 24120, 24120, 24120, 24120, 24120, 24120,
      24140, 24140, 19380, 16460, 16460, 16460, 16460, 16460, 16480, 16480, 16440, 1900,
      2600,  6480,  6480,  5520,  7200,  16480, 12000, 220,   140,   120,   80,    80};
  std::vector<Sample> samples;
  for (int i = 0; i < 48; ++i) {
    samples.push_back({kCodes[i], static_cast<float>(kVisibility[i]), -1});
  }
  setSamples(kDec28, samples);
  struct Case {
    const char* name;
    int64_t referenceS;
    const char* expected;
  };
  static constexpr Case kCases[] = {
      {"28/12 00:00", kDec28, TITLE "nebbia fitta, ore 00"},
      {"28/12 06:00", kDec28 + 6 * kHourS, TITLE "nebbia rada, ore 06"},
      {"28/12 09:00", kDec28 + 9 * kHourS, TITLE "nebbia, ore 09"},
      {"28/12 12:00", kDec28 + 12 * kHourS, "Sereno fino a sera"},
      {"29/12 06:00", kDec29 + 6 * kHourS, TITLE "coperto, ore 11 | nebbia fitta, ore 19"},
      {"29/12 19:00", kDec29 + 19 * kHourS, "Nebbia fitta fino a sera"},
      // Aggiunto: oltre i dati in memoria.
      {"30/12 09:00", kDec29 + 33 * kHourS, "Meteo non disponibile"},
  };
  for (const Case& c : kCases) {
    reportText("meteo di Milano", c.name, linesText(c.referenceS).c_str(), c.expected);
  }
}

// --- Tabelle e ore rimanenti (§7) ----------------------------------------------------

// Un giorno di cielo sereno con alcune ore cambiate: hour è l'ora mostrata,
// quindi il dato è quello delle hour + 1.
struct Change {
  int hour;
  Sample sample;
};
String clearDayWith(std::initializer_list<Change> changes, int64_t referenceS = kDec28) {
  std::vector<Sample> samples(25, Sample{0, 20000.0f, -1});
  for (const Change& c : changes) {
    samples[static_cast<size_t>(c.hour) + 1] = c.sample;
  }
  setSamples(kDec28, samples);
  return linesText(referenceS);
}

void runConditionCases() {
  const auto check = [](const char* name, const String& got, const char* expected) {
    reportText("condizioni", name, got.c_str(), expected);
  };
  check("codice 45, visibilita' null", clearDayWith({{9, {45, kNoVisibility, -1}}}),
        TITLE "nebbia, ore 09");
  struct VisibilityCase {
    float meters;
    const char* expected;
  };
  static constexpr VisibilityCase kVisibilities[] = {
      {5001, "nebbia"},     {5000, "foschia"},     {1000, "foschia"},     {999, "nebbia rada"},
      {200, "nebbia rada"}, {199, "nebbia fitta"}, {50, "nebbia fitta"}, {49, "nebbia molto fitta"},
  };
  for (const VisibilityCase& v : kVisibilities) {
    char name[40];
    char expected[80];
    snprintf(name, sizeof(name), "codice 45, visibilita' %d m", static_cast<int>(v.meters));
    snprintf(expected, sizeof(expected), TITLE "%s, ore 09", v.expected);
    check(name, clearDayWith({{9, {45, v.meters, -1}}}), expected);
  }
  check("codice 45, 1900 m e poi 16000 m",
        clearDayWith({{9, {45, 1900, -1}}, {10, {45, 16000, -1}}}), TITLE "nebbia, ore 10");
  check("codice 0, 3860 m", clearDayWith({{9, {0, 3860, -1}}}), "Sereno fino a sera");
  // Sereno e nebbia rada nella stessa ora: si guarda il calcolo, perché la
  // schermata omette il sereno.
  clearDayWith({{23, {0, 480, -1}}});
  const weather_summary::Summary both =
      weather_summary::compute(*g_forecast, kDec28 + 23 * kHourS);
  char text[80];
  snprintf(text, sizeof(text), "cielo %d livello %u ore %u, nebbia %d livello %u ore %u",
           both.sky.present, both.sky.level, both.sky.hour, both.fog.present, both.fog.level,
           both.fog.hour);
  check("codice 0, 480 m", text, "cielo 1 livello 0 ore 23, nebbia 1 livello 2 ore 23");
  check("codici 61, 65, 80",
        clearDayWith({{9, {61, 9000, -1}}, {10, {65, 9000, -1}}, {11, {80, 9000, -1}}}),
        TITLE "pioggia, ore 10");
  check("codici 75 e 80", clearDayWith({{9, {75, 400, -1}}, {14, {80, 9000, -1}}}),
        TITLE "pioggia, ore 14 | neve forte, ore 09");
  check("neve, probabilita' 60", clearDayWith({{9, {71, 9000, 60}}, {10, {0, 20000, 20}}}),
        TITLE "neve debole, ore 09 | Pioggia o neve: fino al 60%");
  check("23:00, mezzanotte = 95", clearDayWith({{23, {95, 9000, -1}}}, kDec28 + 23 * kHourS),
        TITLE "temporale, ore 23");
  check("codice sconosciuto in un'ora", clearDayWith({{9, {-1, 100, -1}}, {10, {3, 9000, -1}}}),
        TITLE "coperto, ore 10");

  setSamples(kDec28, std::vector<Sample>(25, Sample{-1, 100, 40}));
  check("tutti i codici null", linesText(kDec28), "Meteo non disponibile");

  // Casi aggiunti.
  check("probabilita' 0 e 70", clearDayWith({{9, {0, 20000, 0}}, {15, {0, 20000, 70}}}),
        "Sereno fino a sera | Pioggia: fino al 70%");
  check("probabilita' 0", clearDayWith({{9, {0, 20000, 0}}}), "Sereno fino a sera | Pioggia: 0%");
  check("probabilita' gia' passata",
        clearDayWith({{8, {0, 20000, 90}}, {15, {0, 20000, 10}}}, kDec28 + 9 * kHourS),
        "Sereno fino a sera | Pioggia: fino al 10%");
  check("23:00, sereno", clearDayWith({}, kDec28 + 23 * kHourS), "Sereno fino a sera");
  check("riferimento 14:40", clearDayWith({{14, {63, 9000, -1}}}, kDec28 + 14 * kHourS + 2400),
        TITLE "pioggia, ore 14");
  std::vector<Sample> rainAndFog(25, Sample{61, 9000, -1});
  rainAndFog[10] = {55, 9000, -1};
  setSamples(kDec28, rainAndFog);
  check("pioggia e pioviggine", linesText(kDec28), TITLE "pioggia, ore 00");
  check("solo pioggia", linesText(kDec28 + 10 * kHourS), "Pioggia fino a sera");
  setSamples(kDec28, std::vector<Sample>(25, Sample{3, 100, -1}));
  check("coperto e nebbia sempre", linesText(kDec28),
        TITLE "coperto fino a sera | nebbia fitta fino a sera");

  struct DayCase {
    const char* name;
    int64_t referenceS;
    const char* expected;
  };
  static constexpr DayCase kDays[] = {{"28/03/2027 00:00", kMar28, "23 ore da 00"},
                                      {"31/10/2027 00:00", kOct31, "25 ore da 00"},
                                      {"28/12/2026 23:00", kDec28 + 23 * kHourS, "1 ore da 23"}};
  for (const DayCase& d : kDays) {
    setSamples(d.referenceS, {{0, 20000, -1}, {0, 20000, -1}});
    const weather_summary::Summary s = weather_summary::compute(*g_forecast, d.referenceS);
    snprintf(text, sizeof(text), "%u ore da %02u", static_cast<unsigned>(s.hoursLeft),
             static_cast<unsigned>(s.firstHour));
    reportText("ore rimanenti", d.name, text, d.expected);
  }
  // Aggiunti: l'ora mostrata è quella locale anche dopo il cambio.
  std::vector<Sample> spring(24, Sample{0, 20000, -1});
  spring[3] = {95, 9000, -1};  // terza ora del giorno: 03:00-04:00, perché le 02 non esistono
  setSamples(kMar28, spring);
  reportText("ore rimanenti", "28/03/2027, terza ora", linesText(kMar28).c_str(),
             TITLE "temporale, ore 03");
}

// --- Risposta di Open-Meteo (§6.2) ----------------------------------------------------

const char* errorText(Error e) {
  static char text[32];
  weather_source::formatError(text, sizeof(text), e, 0);
  return e == Error::kNone ? "accettata" : text;
}

String responseJson(int64_t firstS, const char* codes, const char* probabilities, const char* extra,
                    const char* maximum = "11.4", int32_t offsetS = 3600) {
  String out = "{";
  out += extra;
  out += "\"utc_offset_seconds\":";
  out += static_cast<long>(offsetS);
  out += ",\"hourly\":{\"time\":[";
  for (int i = 0; i < 3; ++i) {
    if (i > 0) out += ',';
    out += static_cast<unsigned long>(firstS + i * kHourS);
  }
  out += "],\"weather_code\":";
  out += codes;
  out += ",\"precipitation_probability\":";
  out += probabilities;
  out += ",\"visibility\":[24140.0,null,180.0]},\"daily\":{\"time\":[";
  out += static_cast<unsigned long>(firstS);
  out += "],\"temperature_2m_max\":[";
  out += maximum;
  out += "],\"temperature_2m_min\":[-3.6]}}";
  return out;
}

void runResponseCases() {
  const auto parse = [](const String& json, size_t len, int64_t referenceS) {
    return weather_source_openmeteo::parseResponse(json.c_str(), len, referenceS, *g_forecast);
  };
  const auto check = [&](const char* name, const String& json, const char* expected) {
    reportText("risposta del meteo", name, errorText(parse(json, json.length(), kDec28)), expected);
  };
  const String valid = responseJson(kDec28, "[0,45,95]", "[0,20,70]", "");
  check("valida", valid, "accettata");  // aggiunto
  char text[64];
  const Forecast& f = *g_forecast;
  snprintf(text, sizeof(text), "%u dati, codice %u, %u%%, min %d, max %d, giorno %lu",
           static_cast<unsigned>(f.count), static_cast<unsigned>(f.points[2].code),
           static_cast<unsigned>(f.points[2].probability), f.days[0].minC, f.days[0].maxC,
           static_cast<unsigned long>(f.days[0].date));
  reportText("risposta del meteo", "contenuto", text,
             "3 dati, codice 95, 70%, min -4, max 11, giorno 20261228");  // aggiunto

  constexpr const char* kInvalid = "risposta non valida";
  check("serie di lunghezza diversa", responseJson(kDec28, "[0,45]", "[0,20,70]", ""), kInvalid);
  reportText("risposta del meteo", "JSON troncato",
             errorText(parse(valid, valid.length() / 2, kDec28)), kInvalid);
  check("error: true", responseJson(kDec28, "[0,45,95]", "[0,20,70]", "\"error\":true,"), kInvalid);
  check("probabilita' 130", responseJson(kDec28, "[0,45,95]", "[0,20,130]", ""), kInvalid);
  // Aggiunti.
  check("codice come testo", responseJson(kDec28, "[0,\"45\",95]", "[0,20,70]", ""), kInvalid);
  check("massima 75 gradi", responseJson(kDec28, "[0,45,95]", "[0,20,70]", "", "75"), kInvalid);
  check("un altro giorno", responseJson(kDec28 - 48 * kHourS, "[0,45,95]", "[0,20,70]", ""), kInvalid);
  reportText("risposta del meteo", "dati precedenti intatti",
             f.count == 3 && f.points[2].code == 95 ? "si" : "no", "si");
  check("codice sconosciuto e valori null", responseJson(kDec28, "[0,42,null]", "[null,20,70]", ""),
        "accettata");
  reportText("risposta del meteo", "ore ignorate",
             f.points[1].code == kMissing && f.points[2].code == kMissing &&
                     f.points[0].probability == kMissing && f.points[0].code == 0
                 ? "si"
                 : "no",
             "si");

  check("massima -0,4", responseJson(kDec28, "[0,45,95]", "[0,20,70]", "", "-0.4"), "accettata");
  const weather_summary::Lines lines =
      weather_summary::buildLines(weather_summary::compute(f, kDec28), nullptr);
  reportText("temperature", "massima -0,4", lines.line[0].text, "Min -4, max 0");

  // Aggiunto: il 28/03 dopo il cambio Open-Meteo fa cominciare il giorno con
  // lo scarto dell'ora legale, cioè alle 23:00 vere del 27/03. La data dei
  // valori giornalieri resta il 28.
  const String spring =
      responseJson(kMar28 - kHourS, "[0,45,95]", "[0,20,70]", "", "11.4", 7200);
  parse(spring, spring.length(), kMar28 + 9 * kHourS);
  snprintf(text, sizeof(text), "%lu, primo dato %s", static_cast<unsigned long>(f.days[0].date),
           f.baseS == kMar28 ? "00:00" : "diverso");
  reportText("risposta del meteo", "giorno del cambio d'ora", text, "20270328, primo dato 00:00");
}

// --- Uso della memoria e scaricamenti (§6.1, §6.3) ---------------------------------------

void runDownloadCases() {
  constexpr uint32_t kHourly = HOURLY_TIMING.intervalS;
  constexpr uint32_t kFast = FAST_TIMING.intervalS;
  const auto check = [](const char* name, int64_t ref, uint32_t interval, bool failed, bool usable,
                        bool expected) {
    reportBool("scaricamento", name, weather_summary::shouldDownload(ref, interval, failed, usable),
               expected);
  };
  check("09:00", kDec28 + 9 * kHourS, kHourly, false, true, true);
  check("10:00, ultimo riuscito", kDec28 + 10 * kHourS, kHourly, false, true, false);
  check("10:00, ultimo fallito", kDec28 + 10 * kHourS, kHourly, true, true, true);
  check("10:00, dopo RESET", kDec28 + 10 * kHourS, kHourly, false, false, true);
  // Aggiunti: cambio d'ora e ambiente rapido.
  check("28/03/2027 03:00", kMar28 + 2 * kHourS, kHourly, false, true, true);
  check("31/10/2027 03:00", kOct31 + 4 * kHourS, kHourly, false, true, true);
  check("rapido, 10:00", kDec28 + 10 * kHourS, kFast, false, true, true);
  check("rapido, 10:02", kDec28 + 10 * kHourS + 120, kFast, false, true, false);
  check("rapido, 10:06", kDec28 + 10 * kHourS + 360, kFast, false, true, true);
  reportText("scaricamento", "prossimo dopo le 12:00",
             weather_summary::nextDownloadS(kDec28 + 12 * kHourS, kHourly) == kDec28 + 15 * kHourS
                 ? "15:00"
                 : "altro",
             "15:00");

  constexpr weather_source::Location kHere = {4164, 1334};
  constexpr weather_source::Location kElsewhere = {4546, 918};
  constexpr int64_t kNow = kDec29 + 9 * kHourS;
  setSamples(kDec28, std::vector<Sample>(49, Sample{0, 20000, -1}));
  Forecast& f = *g_forecast;
  f.location = kHere;
  f.fetchedS = kNow - (24 * kHourS - 60);
  reportBool("dati in memoria usati", "23 h 59 min",
             weather_summary::isUsable(f, kHere, kNow, kNow), true);
  f.fetchedS = kNow - 24 * kHourS;
  reportBool("dati in memoria usati", "24 h", weather_summary::isUsable(f, kHere, kNow, kNow), false);
  f.fetchedS = kNow - kHourS;
  reportBool("dati in memoria usati", "altra localita'",
             weather_summary::isUsable(f, kElsewhere, kNow, kNow), false);
  // Aggiunti.
  f.fetchedForS = kDec29 + 9 * kHourS;
  reportBool("dati vecchi", "delle 09:00 alle 11:00",
             weather_summary::isStale(f, kDec29 + 11 * kHourS, kHourly), false);
  reportBool("dati vecchi", "delle 09:00 alle 12:00",
             weather_summary::isStale(f, kDec29 + 12 * kHourS, kHourly), true);
  const weather_summary::Lines lines =
      weather_summary::buildLines(weather_summary::compute(f, kNow), "09:00");
  reportText("dati vecchi", "attribuzione", lines.line[lines.count - 1].text,
             "da Open-Meteo, dati delle 09:00");
}

// --- Località (§5) ----------------------------------------------------------------------

void runPlaceCases() {
  std::vector<Place> places = {{"Frossasco", "TO", "Piemonte", {0, 0}, 2464},
                               {"Frosolone", "IS", "Molise", {0, 0}, 1451},
                               {"Frosinone", "FR", "Lazio", {0, 0}, 44505}};
  place_search::sortBySimilarity(places, "Frosinome");
  reportText("somiglianza", "Frosinome", places[0].name.c_str(), "Frosinone");
  // Aggiunto: a parità di somiglianza, prima chi ha più abitanti.
  places = {{"Romb", "", "", {0, 0}, 10}, {"Romc", "", "", {0, 0}, 500}};
  place_search::sortBySimilarity(places, "Roma");
  reportText("somiglianza", "a parita', piu' abitanti", places[0].name.c_str(), "Romc");
  reportText("somiglianza", "accenti e maiuscole",
             String(place_search::editDistance("FORLI", "Forlì")).c_str(), "0");

  const auto kind = [](const char* text) {
    return place_search::isPostcode(place_search::cleanText(text)) ? "CAP" : "nome";
  };
  reportText("testo", "03100", kind("03100"), "CAP");
  reportText("testo", "Forlì", kind("Forlì"), "nome");
  reportText("testo", "  San   Giovanni ", place_search::cleanText("  San   Giovanni ").c_str(),
             "San Giovanni");
  // Aggiunti: testo della seconda ricerca.
  struct Prefix {
    const char* text;
    const char* expected;
  };
  static constexpr Prefix kPrefixes[] = {{"Frosinome", "Fros"}, {"Rona", "Ron"}, {"Rho", ""},
                                         {"San Giovanini", "San G"}, {"L'Aqila", "L'Aqi"},
                                         {"Cefalù", "Cefa"}, {"Forlì del Sanio", "Forl"}};
  for (const Prefix& p : kPrefixes) {
    reportText("seconda ricerca", p.text, place_search::prefixForRetry(p.text).c_str(), p.expected);
  }
  // Aggiunti: sigle, con i nomi scritti come li scrive Open-Meteo.
  static constexpr Prefix kProvinces[] = {
      {"Provincia di Frosinone", "FR"},      {"Forlì-Cesena", "FC"},
      {"Provincia dell’Aquila", "AQ"},       {"La Spezia", "SP"},
      {"Barletta - Andria - Trani", "BT"},   {"Città metropolitana di Sassari", "SS"},
      {"Provincia di Monza e Brianza", "MB"}, {"Gallura Nord-Est Sardegna", "nessuna"}};
  for (const Prefix& p : kProvinces) {
    const char* code = place_search::provinceCode(p.text);
    reportText("provincia", p.text, code != nullptr ? code : "nessuna", p.expected);
  }

  // Aggiunti: risposta della ricerca.
  static constexpr const char kResults[] =
      "{\"results\":["
      "{\"name\":\"Frosinone\",\"latitude\":41.63976,\"longitude\":13.34109,\"feature_code\":\"PPLA2\","
      "\"population\":44505,\"postcodes\":[\"1\",\"2\"],\"admin1\":\"Lazio\","
      "\"admin2\":\"Provincia di Frosinone\"},"
      "{\"name\":\"Frosinone\",\"latitude\":41.7,\"longitude\":13.3,\"feature_code\":\"PPL\","
      "\"admin1\":\"Lazio\",\"admin2\":\"Provincia di Frosinone\"},"
      "{\"name\":\"Aeroporto\",\"latitude\":41.6,\"longitude\":13.3,\"feature_code\":\"AIRP\"}],"
      "\"generationtime_ms\":0.3}";
  places.clear();
  Error error = place_search::parseResponse(kResults, sizeof(kResults) - 1, places);
  char text[96];
  snprintf(text, sizeof(text), "%s, %u, %s, %ld %ld", errorText(error),
           static_cast<unsigned>(places.size()),
           places.empty() ? "" : place_search::label(places[0]).c_str(),
           places.empty() ? 0L : static_cast<long>(places[0].location.latCenti),
           places.empty() ? 0L : static_cast<long>(places[0].location.lonCenti));
  reportText("ricerca", "doppione e aeroporto", text,
             "accettata, 1, Frosinone (FR, Lazio), 4164 1334");
  static constexpr const char kEmpty[] = "{\"generationtime_ms\":0.12}";
  places.clear();
  error = place_search::parseResponse(kEmpty, sizeof(kEmpty) - 1, places);
  reportText("ricerca", "nessun risultato", errorText(error), "accettata");
  error = place_search::parseResponse("{}", 2, places);
  reportText("ricerca", "oggetto vuoto", errorText(error), "risposta non valida");
}

}  // namespace

void runWeatherCases(int* ok, int* errors) {
  g_ok = ok;
  g_errors = errors;
  std::unique_ptr<Forecast> forecast(new (std::nothrow) Forecast());
  if (!forecast) {
    reportText("meteo", "memoria", "esaurita", "disponibile");
    return;
  }
  g_forecast = forecast.get();
  runMilanCases();
  runConditionCases();
  runResponseCases();
  runDownloadCases();
  runPlaceCases();
  g_forecast = nullptr;
}

}  // namespace self_check

#endif  // ALMANACCO_FAST_CYCLE
