// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "scheduler.h"

#include <Arduino.h>
#include <esp_sleep.h>

#include "cycle_state.h"
#include "display_power.h"
#include "time_sync.h"

namespace scheduler {

int64_t nextAlignedWakeS(int64_t nowUs, const CycleTiming& timing) {
  const int64_t interval = timing.intervalS;
  // Primo multiplo dell'intervallo strettamente dopo l'istante attuale.
  // nowUs è sempre positivo (dopo il 1970), quindi la divisione intera
  // arrotonda verso il basso.
  const int64_t nowS = nowUs / 1000000LL;
  int64_t wakeS = (nowS / interval + 1) * interval;
  const int64_t leftUs = wakeS * 1000000LL - nowUs;

  // Veglia poco prima di un multiplo (timer in anticipo): vale come
  // aggiornamento di quel multiplo, si dorme fino al successivo.
  if (leftUs <= static_cast<int64_t>(timing.toleranceS) * 1000000LL) {
    wakeS += interval;
  }
  // Sonno troppo breve: si salta al multiplo successivo.
  if (wakeS * 1000000LL - nowUs < static_cast<int64_t>(timing.minSleepS) * 1000000LL) {
    wakeS += interval;
  }
  return wakeS;
}

void sleepUntil(int64_t wakeAtUs) {
  const int64_t nowUs = time_sync::nowUs();
  int64_t sleepUs = wakeAtUs - nowUs;
  // Non dovrebbe succedere (il sonno minimo supera la durata di una
  // veglia), ma un timer a zero o negativo farebbe svegliare subito in un
  // ciclo continuo di riavvii.
  if (sleepUs < 1000000LL) {
    sleepUs = 1000000LL;
    wakeAtUs = nowUs + sleepUs;
  }

  // Annotati in memoria RTC per il prossimo risveglio: istante previsto
  // (puntualità) e sonno programmato (deriva, §5.5).
  cycle_state::State& st = cycle_state::state();
  st.expectedWakeUs = wakeAtUs;
  st.sleepStartUs = nowUs;
  st.sleepSinceSyncUs += sleepUs;
  ++st.sleepsSinceSync;
  char sleepText[16];
  time_sync::formatDecimal(sleepText, sizeof(sleepText), static_cast<double>(sleepUs) / 1e6, 1);
  char wakeText[16];
  time_sync::formatLocal(wakeText, sizeof(wakeText), static_cast<time_t>(wakeAtUs / 1000000LL),
                         "%H:%M:%S");

  // La driver board è già spenta alla fine di ogni schermata; qui il pin
  // PWR viene bloccato basso per tutta la durata del deep sleep (§3).
  display_power::holdOffDuringSleep();
  Serial.printf("Deep sleep per %s s, risveglio dal timer alle %s\n", sleepText, wakeText);
  Serial.flush();  // aspetta che l'ultimo messaggio sia uscito dalla seriale

  // Una sola sorgente di risveglio: il timer RTC. Durante il deep sleep
  // conta con l'oscillatore interno lento (la LOLIN D32 non ha il quarzo da
  // 32,768 kHz), calibrato all'avvio ma soggetto a deriva: è quella che la
  // v0.3 misura (§5.5). Lo stesso orologio porta avanti l'ora interna.
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(sleepUs));
  esp_deep_sleep_start();
}

void sleepForever() {
  display_power::holdOffDuringSleep();
  Serial.println("Deep sleep senza risveglio: premi RESET per ripartire");
  Serial.flush();
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_deep_sleep_start();
}

}  // namespace scheduler
