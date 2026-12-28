// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "weather_source_openmeteo.h"

#include <Arduino.h>
#include <ArduinoJson.h>

#include <math.h>
#include <string.h>
#include <time.h>

#include <memory>
#include <new>

#include "http_reader.h"
#include "https_client.h"

namespace weather_source_openmeteo {

using weather_source::Day;
using weather_source::Error;
using weather_source::Forecast;
using weather_source::kMissing;
using weather_source::kMissingTemp;
using weather_source::Point;
using weather_source::Visibility;

namespace {

constexpr const char* kHost = "api.open-meteo.com";

// Codici WMO documentati da Open-Meteo.
bool isKnownCode(int code) {
  static constexpr uint8_t kCodes[] = {0,  1,  2,  3,  45, 48, 51, 53, 55, 56, 57, 61, 63, 65, 66,
                                       67, 71, 73, 75, 77, 80, 81, 82, 85, 86, 95, 96, 97, 99};
  for (const uint8_t known : kCodes) {
    if (code == known) {
      return true;
    }
  }
  return false;
}

// Numero facoltativo: null vale "manca" (*present false); un altro tipo o un
// valore fuori dai limiti rende non valida tutta la risposta.
bool readNumber(JsonVariantConst value, float min, float max, bool* present, float* out) {
  *present = !value.isNull();
  if (!*present) {
    return true;
  }
  if (!value.is<float>()) {
    return false;
  }
  *out = value.as<float>();
  return *out >= min && *out <= max;
}

bool readPoint(JsonVariantConst code, JsonVariantConst probability, JsonVariantConst visibility,
               Point* p) {
  *p = {kMissing, kMissing, Visibility::kMissing};
  bool present = false;
  float value = 0.0f;
  if (!readNumber(code, 0.0f, 1000.0f, &present, &value)) {
    return false;
  }
  if (present) {
    const int number = static_cast<int>(value);
    if (static_cast<float>(number) == value && isKnownCode(number)) {
      p->code = static_cast<uint8_t>(number);
    } else {
      // L'ora si ignora, le altre restano buone (§6.2).
      Serial.printf("Meteo: codice %d sconosciuto, ignorato\n", number);
    }
  }
  if (!readNumber(probability, 0.0f, 100.0f, &present, &value)) {
    return false;
  }
  if (present) {
    p->probability = static_cast<uint8_t>(lroundf(value));
  }
  if (!readNumber(visibility, 0.0f, 1e6f, &present, &value)) {
    return false;
  }
  if (present) {
    p->visibility = weather_source::classifyVisibility(value);
  }
  return true;
}

bool readTemp(JsonVariantConst value, int8_t* out) {
  bool present = false;
  float celsius = 0.0f;
  if (!readNumber(value, -WEATHER_MAX_TEMP_C, WEATHER_MAX_TEMP_C, &present, &celsius)) {
    return false;
  }
  // Intero: -0,4 diventa 0 e non "-0".
  *out = present ? static_cast<int8_t>(lroundf(celsius)) : kMissingTemp;
  return true;
}

// Data di un valore giornaliero. Qui l'istante NON si converte con il fuso
// della cornice: Open-Meteo fa cominciare i giorni con lo scarto da UTC del
// momento della richiesta, che il giorno del cambio dell'ora è un altro. Con
// il fuso vero la mezzanotte diventerebbe le 23 del giorno prima.
uint32_t dailyDate(int64_t t, int32_t utcOffsetS) {
  const time_t shifted = static_cast<time_t>(t + utcOffsetS);
  struct tm utc;
  gmtime_r(&shifted, &utc);
  return static_cast<uint32_t>((utc.tm_year + 1900) * 10000 + (utc.tm_mon + 1) * 100 + utc.tm_mday);
}

bool readHourly(JsonVariantConst hourly, int64_t referenceS, Forecast& f) {
  const JsonArrayConst times = hourly["time"];
  const JsonArrayConst codes = hourly["weather_code"];
  const JsonArrayConst probabilities = hourly["precipitation_probability"];
  const JsonArrayConst visibilities = hourly["visibility"];
  const size_t n = times.size();
  // Un elenco assente ha dimensione 0.
  if (n == 0 || codes.size() != n || probabilities.size() != n || visibilities.size() != n) {
    return false;
  }
  // Gli elenchi di ArduinoJson sono catene: si scorrono insieme, perché
  // l'accesso per posizione ripartirebbe ogni volta dall'inizio.
  auto code = codes.begin();
  auto probability = probabilities.begin();
  auto visibility = visibilities.begin();
  int64_t previous = 0;
  int64_t first = 0;
  int64_t last = 0;
  for (JsonVariantConst value : times) {
    if (!value.is<uint32_t>()) {
      return false;
    }
    const int64_t t = value.as<uint32_t>();
    if (previous == 0) {
      // Si conservano solo oggi e domani, mezzanotte finale compresa.
      const int64_t day = referenceS != 0 ? referenceS : t;
      first = weather_source::localMidnight(day, 0);
      last = weather_source::localMidnight(day, 2);
    } else if (t - previous != 3600) {
      return false;
    }
    previous = t;
    // Si controllano tutti i valori, anche quelli che non si conservano.
    Point p;
    if (!readPoint(*code, *probability, *visibility, &p)) {
      return false;
    }
    if (t >= first && t <= last && f.count < WEATHER_POINTS) {
      if (f.count == 0) {
        f.baseS = t;
      }
      f.points[f.count++] = p;
    }
    ++code;
    ++probability;
    ++visibility;
  }
  return f.count > 0;
}

bool readDaily(JsonVariantConst daily, int32_t utcOffsetS, Forecast& f) {
  const JsonArrayConst times = daily["time"];
  const JsonArrayConst maxima = daily["temperature_2m_max"];
  const JsonArrayConst minima = daily["temperature_2m_min"];
  const size_t n = times.size();
  if (n == 0 || maxima.size() != n || minima.size() != n) {
    return false;
  }
  const uint32_t wanted[2] = {weather_source::localDate(f.baseS),
                              weather_source::localDate(weather_source::localMidnight(f.baseS, 1))};
  auto maximum = maxima.begin();
  auto minimum = minima.begin();
  for (JsonVariantConst value : times) {
    Day day = {};
    if (!value.is<uint32_t>() || !readTemp(*minimum, &day.minC) || !readTemp(*maximum, &day.maxC)) {
      return false;
    }
    day.date = dailyDate(value.as<uint32_t>(), utcOffsetS);
    for (int i = 0; i < 2; ++i) {
      if (day.date == wanted[i]) {
        f.days[i] = day;
      }
    }
    ++maximum;
    ++minimum;
  }
  return true;
}

// input: tutto ciò che deserializeJson() accetta, testo o connessione.
template <typename... Input>
Error parse(int64_t referenceS, Forecast& out, Input&&... input) {
  // Il filtro lascia in memoria solo i campi che servono.
  JsonDocument filter;
  filter["error"] = true;
  filter["utc_offset_seconds"] = true;
  JsonObject hourly = filter["hourly"].to<JsonObject>();
  hourly["time"] = true;
  hourly["weather_code"] = true;
  hourly["precipitation_probability"] = true;
  hourly["visibility"] = true;
  JsonObject daily = filter["daily"].to<JsonObject>();
  daily["time"] = true;
  daily["temperature_2m_max"] = true;
  daily["temperature_2m_min"] = true;

  JsonDocument doc;
  if (deserializeJson(doc, std::forward<Input>(input)..., DeserializationOption::Filter(filter),
                      DeserializationOption::NestingLimit(4))) {
    return Error::kInvalidResponse;
  }
  const JsonVariantConst root = doc.as<JsonVariantConst>();
  if (root["error"].as<bool>() || !root["utc_offset_seconds"].is<int32_t>()) {
    return Error::kInvalidResponse;
  }
  // Si riempie una copia: una risposta non valida non deve rovinare i dati
  // già in memoria.
  std::unique_ptr<Forecast> f(new (std::nothrow) Forecast());
  if (!f || !readHourly(root["hourly"], referenceS, *f) ||
      !readDaily(root["daily"], root["utc_offset_seconds"].as<int32_t>(), *f)) {
    return Error::kInvalidResponse;
  }
  f->valid = true;
  out = *f;
  return Error::kNone;
}

// Centesimi di grado come "45.46" o "-0.05".
void appendCenti(String& out, int32_t centi) {
  char text[16];
  const unsigned value = static_cast<unsigned>(centi < 0 ? -centi : centi);
  snprintf(text, sizeof(text), "%s%u.%02u", centi < 0 ? "-" : "", value / 100, value % 100);
  out += text;
}

Error request(const weather_source::Location& location, int64_t referenceS,
              const https_client::Deadline& deadline, Forecast& out, weather_source::Result& r) {
  std::unique_ptr<http_reader::Reader> reader(new (std::nothrow)
                                                  http_reader::Reader(WEATHER_MAX_BODY_BYTES));
  if (!reader) {
    return Error::kConnection;
  }
  String text;
  text.reserve(384);
  text += "GET /v1/forecast?latitude=";
  appendCenti(text, location.latCenti);
  text += "&longitude=";
  appendCenti(text, location.lonCenti);
  text += "&hourly=weather_code,precipitation_probability,visibility"
          "&daily=temperature_2m_max,temperature_2m_min"
          "&timezone=Europe%2FRome&timeformat=unixtime&forecast_days=3 HTTP/1.1\r\nHost: ";
  text += kHost;
  text += "\r\nUser-Agent: Almanacco\r\nConnection: close\r\n\r\n";

  https_client::Connection connection("Meteo", deadline, *reader);
  https_client::Status status = connection.open(kHost, text);
  r.connectMs = connection.connectMs();
  r.httpStatus = reader->status();
  Error error = Error::kNone;
  if (status == https_client::Status::kOk) {
    if (reader->status() != 200) {
      // Anche un reindirizzamento: non si segue mai.
      return reader->status() == 429 ? Error::kQuota : Error::kHttpStatus;
    }
    error = parse(referenceS, out, connection);
    r.bytes = reader->bodyTotal();
    status = connection.status();
  }
  switch (status) {
    // Se la connessione è caduta a metà, il JSON incompleto è solo la
    // conseguenza: il motivo vero è quello della connessione.
    case https_client::Status::kOk: return error;
    case https_client::Status::kConnection: return Error::kConnection;
    case https_client::Status::kTimeout: return Error::kTimeout;
    case https_client::Status::kInvalidResponse: break;
  }
  return Error::kInvalidResponse;
}

}  // namespace

Error parseResponse(const char* body, size_t len, int64_t referenceS, Forecast& out) {
  return parse(referenceS, out, body, len);
}

}  // namespace weather_source_openmeteo

// --- Interfaccia generica ----------------------------------------------------

namespace weather_source {

Result fetch(const Location& location, int64_t referenceS, int64_t nowS, Forecast& out) {
  Result r;
  const https_client::Deadline deadline(WEATHER_TOTAL_TIMEOUT_MS);
  r.error = weather_source_openmeteo::request(location, referenceS, deadline, out, r);
  r.ok = r.error == Error::kNone;
  r.totalMs = deadline.elapsed();
  r.minFreeHeap = ESP.getMinFreeHeap();
  if (r.ok) {
    out.location = location;
    out.fetchedS = nowS;
    out.fetchedForS = referenceS;
  }
  return r;
}

}  // namespace weather_source
