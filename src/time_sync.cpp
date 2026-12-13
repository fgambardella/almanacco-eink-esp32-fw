// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "time_sync.h"

#include <Arduino.h>
#include <esp_sntp.h>
#include <esp_timer.h>
#include <sys/time.h>

#include <atomic>

#include "board_pins.h"

namespace time_sync {

namespace {

// La risposta NTP arriva nel task di rete di lwIP, non in quello che
// aspetta: per questo il segnale è atomico.
std::atomic<bool> g_synced{false};

// Chiamata dal client SNTP subito DOPO aver impostato l'ora interna con
// quella ricevuta (modalità immediata, la predefinita).
void onTimeSynced(struct timeval* /*tv*/) {
  g_synced.store(true);
}

}  // namespace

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
  Serial.printf("NTP: richiesta a %s (riserva %s)\n", NTP_SERVER_PRIMARY, NTP_SERVER_BACKUP);

  // Per misurare lo scarto serve l'ora interna "come sarebbe stata" al
  // momento della risposta. Annotiamo ora interna e timer monotono
  // (esp_timer, dal quarzo da 40 MHz, che la sincronizzazione non tocca):
  // all'arrivo della risposta l'ora interna senza correzione sarebbe
  // internalBefore + tempo trascorso sul timer monotono.
  const int64_t internalBeforeUs = nowUs();
  const int64_t monoBeforeUs = esp_timer_get_time();
  const uint32_t start = millis();

  g_synced.store(false);
  esp_sntp_set_time_sync_notification_cb(onTimeSynced);
  // Il router può proporre i propri server NTP via DHCP (opzione 42): li
  // ignoriamo, così i server usati sono sempre quelli della specifica.
  esp_sntp_servermode_dhcp(false);
  esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
  esp_sntp_setservername(0, NTP_SERVER_PRIMARY);
  esp_sntp_setservername(1, NTP_SERVER_BACKUP);
  esp_sntp_init();

  // Conta solo una risposta arrivata in questa veglia (§5.4): l'ora interna
  // mantenuta dall'orologio RTC non è una sincronizzazione.
  while (!g_synced.load() && millis() - start < NTP_TIMEOUT_MS) {
    delay(10);
  }
  // Letti insieme, subito dopo la risposta: la loro differenza col punto di
  // partenza dà lo scarto senza dipendere da quando li leggiamo.
  const int64_t internalAfterUs = nowUs();
  const int64_t monoAfterUs = esp_timer_get_time();
  r.durationMs = millis() - start;
  r.ok = g_synced.load();

  // Fermato in ogni caso: un client SNTP ancora attivo riproverebbe da solo
  // con la radio che stiamo per spegnere.
  esp_sntp_stop();

  if (r.ok) {
    const int64_t wouldHaveBeenUs = internalBeforeUs + (monoAfterUs - monoBeforeUs);
    r.offsetS = static_cast<double>(wouldHaveBeenUs - internalAfterUs) / 1e6;
    char when[40];
    formatLocal(when, sizeof(when), static_cast<time_t>(internalAfterUs / 1000000LL),
                "%d/%m/%Y %H:%M:%S %Z");
    Serial.printf("NTP: OK, %lu ms, ora locale %s\n", static_cast<unsigned long>(r.durationMs),
                  when);
  } else {
    Serial.printf("NTP: ERRORE ora non ricevuta entro %lu ms\n",
                  static_cast<unsigned long>(r.durationMs));
  }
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
