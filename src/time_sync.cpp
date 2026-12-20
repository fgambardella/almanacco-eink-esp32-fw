// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "time_sync.h"

#include <Arduino.h>
#include <esp_timer.h>
#include <sys/time.h>

#include "board_pins.h"
#include "ntp_client.h"

namespace time_sync {

void applyTimeZone() {
  setenv("TZ", TIME_ZONE_POSIX, 1);
  tzset();
}

int64_t nowUs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return static_cast<int64_t>(tv.tv_sec) * 1000000LL + tv.tv_usec;
}

SyncResult sync() {
  SyncResult r;
  const ntp_client::QueryResult q = ntp_client::query();
  r.durationMs = q.durationMs;
  if (!q.ok) {
    Serial.printf("NTP: ERRORE ora non ricevuta, %lu ms\n", static_cast<unsigned long>(r.durationMs));
    return r;
  }

  // Ora NTP adesso: quella all'arrivo della risposta più il tempo passato da
  // allora sul timer monotono (esp_timer, dal quarzo da 40 MHz). Ora interna
  // e timer si leggono uno dopo l'altro, così lo scarto non dipende da
  // quanto è passato dall'arrivo della risposta.
  const int64_t internalUs = nowUs();
  const int64_t ntpUs = q.utcUs + (esp_timer_get_time() - q.monoUs);
  struct timeval tv;
  tv.tv_sec = static_cast<time_t>(ntpUs / 1000000LL);
  tv.tv_usec = static_cast<suseconds_t>(ntpUs % 1000000LL);
  settimeofday(&tv, nullptr);
  r.ok = true;
  // Positivo se l'ora interna era avanti (§5.5 della v0.3).
  r.offsetS = static_cast<double>(internalUs - ntpUs) / 1e6;

  char when[40];
  formatLocal(when, sizeof(when), tv.tv_sec, "%d/%m/%Y %H:%M:%S %Z");
  Serial.printf("NTP: OK, %lu ms, ora locale %s\n", static_cast<unsigned long>(r.durationMs), when);
  return r;
}

void formatLocal(char* out, size_t size, time_t t, const char* format) {
  struct tm local;
  localtime_r(&t, &local);
  strftime(out, size, format, &local);
}

void formatDayDate(char* out, size_t size, time_t t) {
  // Abbreviazioni italiane senza accenti (§6): strftime("%a") darebbe
  // quelle inglesi. tm_wday conta da 0 = domenica.
  static constexpr const char* kDays[7] = {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"};
  struct tm local;
  localtime_r(&t, &local);
  snprintf(out, size, "%s %02d/%02d/%04d", kDays[local.tm_wday % 7], local.tm_mday,
           local.tm_mon + 1, local.tm_year + 1900);
}

void formatDecimal(char* out, size_t size, double value, int decimals, bool withSign) {
  if (size == 0) {
    return;
  }
  snprintf(out, size, withSign ? "%+.*f" : "%.*f", decimals, value);
  // Un valore piccolo negativo arrotondato a zero darebbe "-0,0": il segno
  // non ha senso, quindi diventa "0,0" (o "+0,0").
  bool allZero = true;
  for (const char* p = out; *p != '\0'; ++p) {
    if (*p >= '1' && *p <= '9') {
      allZero = false;
    }
  }
  if (allZero && out[0] == '-') {
    if (withSign) {
      out[0] = '+';
    } else {
      memmove(out, out + 1, strlen(out));  // sposta anche il terminatore
    }
  }
  for (char* p = out; *p != '\0'; ++p) {
    if (*p == '.') {
      *p = ',';
    }
  }
}

}  // namespace time_sync
