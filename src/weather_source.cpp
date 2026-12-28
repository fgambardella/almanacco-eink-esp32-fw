// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "weather_source.h"

#include <Arduino.h>

#include <stdio.h>
#include <time.h>

#include "time_sync.h"

namespace weather_source {

bool isValidLocation(const Location& l) {
  return l.latCenti >= -9000 && l.latCenti <= 9000 && l.lonCenti >= -18000 && l.lonCenti <= 18000;
}

Visibility classifyVisibility(float meters) {
  if (meters < VISIBILITY_VERY_DENSE_M) return Visibility::kVeryDense;
  if (meters < VISIBILITY_DENSE_M) return Visibility::kDense;
  if (meters < VISIBILITY_FOG_M) return Visibility::kFog;
  if (meters <= VISIBILITY_MIST_MAX_M) return Visibility::kMist;
  return Visibility::kGood;
}

void formatError(char* out, size_t size, Error error, int httpStatus) {
  const char* text = "?";
  switch (error) {
    case Error::kNone: text = "nessuno"; break;
    case Error::kConnection: text = "connessione"; break;
    case Error::kTimeout: text = "tempo scaduto"; break;
    case Error::kQuota: text = "quota esaurita"; break;
    case Error::kHttpStatus: snprintf(out, size, "HTTP %d", httpStatus); return;
    case Error::kInvalidResponse: text = "risposta non valida"; break;
  }
  snprintf(out, size, "%s", text);
}

void print(const Result& r, const Forecast& f) {
  Serial.printf("Meteo: scaricamento, connessione %lu ms, totale %lu ms, %u byte\n",
                static_cast<unsigned long>(r.connectMs), static_cast<unsigned long>(r.totalMs),
                static_cast<unsigned>(r.bytes));
  Serial.printf("Meteo: memoria libera minima %lu KB\n",
                static_cast<unsigned long>(r.minFreeHeap / 1024));
  if (!r.ok) {
    char error[32];
    formatError(error, sizeof(error), r.error, r.httpStatus);
    Serial.printf("Meteo: ERRORE (%s)\n", error);
    return;
  }
  char until[24];
  time_sync::formatLocal(until, sizeof(until),
                         static_cast<time_t>(f.baseS + (f.count - 1) * 3600LL), "%d/%m/%Y %H:%M");
  Serial.printf("Meteo: OK, dati fino al %s\n", until);
}

int64_t localMidnight(int64_t t, int days) {
  const time_t when = static_cast<time_t>(t);
  struct tm local;
  localtime_r(&when, &local);
  local.tm_mday += days;  // mktime() sistema i giorni oltre la fine del mese
  local.tm_hour = 0;
  local.tm_min = 0;
  local.tm_sec = 0;
  local.tm_isdst = -1;  // ora legale o solare: la decide il fuso
  return static_cast<int64_t>(mktime(&local));
}

uint32_t localDate(int64_t t) {
  const time_t when = static_cast<time_t>(t);
  struct tm local;
  localtime_r(&when, &local);
  return static_cast<uint32_t>((local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 +
                               local.tm_mday);
}

}  // namespace weather_source
