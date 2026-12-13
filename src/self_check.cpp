// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "self_check.h"

#ifdef ALMANACCO_FAST_CYCLE

#include <Arduino.h>

#include <string.h>
#include <time.h>

#include "board_pins.h"
#include "scheduler.h"
#include "time_sync.h"

namespace self_check {

namespace {

// Gli istanti sono scritti in secondi UTC dal 1/1/1970, calcolati fuori dal
// firmware (comando `date -u` del computer). Ogni caso controlla anche che
// l'istante corrisponda all'ora locale della tabella della specifica: un
// errore di trascrizione darebbe ERRORE, non un falso OK.
constexpr const char* kLocalFormat = "%d/%m/%Y %H:%M:%S %Z";

struct TzCase {
  int64_t utcS;
  const char* expectedLocal;
};

// §5.4.1, ora legale: istanti a cavallo dei cambi d'ora del 2027.
constexpr TzCase kTzCases[] = {
    {1806195599, "28/03/2027 01:59:59 CET"},   // 2027-03-28 00:59:59 UTC
    {1806195600, "28/03/2027 03:00:00 CEST"},  // 2027-03-28 01:00:00 UTC
    {1824944399, "31/10/2027 02:59:59 CEST"},  // 2027-10-31 00:59:59 UTC
    {1824944400, "31/10/2027 02:00:00 CET"},   // 2027-10-31 01:00:00 UTC
};

struct SleepCase {
  const char* name;
  const CycleTiming* timing;
  int64_t nowUs;             // istante della veglia (UTC, microsecondi)
  const char* nowLocal;      // la stessa veglia in ora locale (controllo dell'istante)
  const char* expectedWake;  // prossimo risveglio atteso, in ora locale
  int64_t expectedSleepUs;   // sonno atteso
};

constexpr int64_t kUs = 1000000LL;

constexpr SleepCase kSleepCases[] = {
    // §5.4.1, costanti dell'ambiente normale (60 min, tolleranza 5 min, minimo 60 s).
    {"orario", &HOURLY_TIMING, 1797228040 * kUs, "14/12/2026 07:00:40 CET",
     "14/12/2026 08:00:00 CET", 3560 * kUs},
    {"orario, tolleranza", &HOURLY_TIMING, 1797227850 * kUs, "14/12/2026 06:57:30 CET",
     "14/12/2026 08:00:00 CET", 3750 * kUs},
    {"orario", &HOURLY_TIMING, 1797227640 * kUs, "14/12/2026 06:54:00 CET",
     "14/12/2026 07:00:00 CET", 360 * kUs},
    {"orario, tolleranza", &HOURLY_TIMING, 1797289170 * kUs, "14/12/2026 23:59:30 CET",
     "15/12/2026 01:00:00 CET", 3630 * kUs},
    {"orario, ora legale", &HOURLY_TIMING, 1806193800 * kUs, "28/03/2027 01:30:00 CET",
     "28/03/2027 03:00:00 CEST", 1800 * kUs},
    {"orario, ora solare", &HOURLY_TIMING, 1824942600 * kUs, "31/10/2027 02:30:00 CEST",
     "31/10/2027 02:00:00 CET", 1800 * kUs},
    // Casi aggiunti: veglia esattamente all'ora piena e mezzo secondo prima.
    {"orario, ora piena", &HOURLY_TIMING, 1797231600 * kUs, "14/12/2026 08:00:00 CET",
     "14/12/2026 09:00:00 CET", 3600 * kUs},
    {"orario, tolleranza", &HOURLY_TIMING, 1797231599 * kUs + 500000, "14/12/2026 07:59:59 CET",
     "14/12/2026 09:00:00 CET", 3600 * kUs + 500000},
    // Casi aggiunti: costanti della prova rapida (2 min, tolleranza 10 s, minimo 20 s).
    {"rapido", &FAST_TIMING, 1797238923 * kUs, "14/12/2026 10:02:03 CET",
     "14/12/2026 10:04:00 CET", 117 * kUs},
    {"rapido, tolleranza", &FAST_TIMING, 1797238915 * kUs, "14/12/2026 10:01:55 CET",
     "14/12/2026 10:04:00 CET", 125 * kUs},
    {"rapido, sonno minimo", &FAST_TIMING, 1797238905 * kUs, "14/12/2026 10:01:45 CET",
     "14/12/2026 10:04:00 CET", 135 * kUs},
};

}  // namespace

int run() {
  int ok = 0;
  int errors = 0;
  Serial.println("Verifiche automatiche (par. 5.4.1 della specifica)");

  for (const TzCase& c : kTzCases) {
    char local[40];
    time_sync::formatLocal(local, sizeof(local), static_cast<time_t>(c.utcS), kLocalFormat);
    const bool pass = strcmp(local, c.expectedLocal) == 0;
    pass ? ++ok : ++errors;
    Serial.printf("Verifica ora legale: UTC %lld -> %s, atteso %s: %s\n",
                  static_cast<long long>(c.utcS), local, c.expectedLocal,
                  pass ? "OK" : "ERRORE");
  }

  for (const SleepCase& c : kSleepCases) {
    char nowLocal[40];
    time_sync::formatLocal(nowLocal, sizeof(nowLocal), static_cast<time_t>(c.nowUs / kUs),
                           kLocalFormat);
    const int64_t wakeS = scheduler::nextAlignedWakeS(c.nowUs, *c.timing);
    const int64_t sleepUs = wakeS * kUs - c.nowUs;
    char wakeLocal[40];
    time_sync::formatLocal(wakeLocal, sizeof(wakeLocal), static_cast<time_t>(wakeS), kLocalFormat);
    char sleepText[16];
    char expectedSleepText[16];
    time_sync::formatDecimal(sleepText, sizeof(sleepText), sleepUs / 1e6, 1);
    time_sync::formatDecimal(expectedSleepText, sizeof(expectedSleepText),
                             c.expectedSleepUs / 1e6, 1);
    const bool pass = strcmp(nowLocal, c.nowLocal) == 0 && strcmp(wakeLocal, c.expectedWake) == 0 &&
                      sleepUs == c.expectedSleepUs;
    pass ? ++ok : ++errors;
    Serial.printf("Verifica sonno (%s): veglia %s -> risveglio %s, sonno %s s; atteso %s, %s s: %s\n",
                  c.name, nowLocal, wakeLocal, sleepText, c.expectedWake, expectedSleepText,
                  pass ? "OK" : "ERRORE");
  }

  Serial.printf("Verifiche: %d OK, %d ERRORE\n", ok, errors);
  return errors;
}

}  // namespace self_check

#endif  // ALMANACCO_FAST_CYCLE
