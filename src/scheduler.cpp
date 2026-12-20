// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "scheduler.h"

#include <Arduino.h>
#include <esp_sleep.h>

#include "cycle_state.h"
#include "display_power.h"
#include "time_sync.h"

namespace scheduler {

namespace {

constexpr int64_t kUs = 1000000LL;

// Fattore tra durata programmata (o misurata dall'ora interna, che conta con
// lo stesso oscillatore) e durata reale: 1 + deriva.
double driftFactor(double driftPct) {
  return 1.0 + driftPct / 100.0;
}

int64_t roundToInt64(double value) {
  return static_cast<int64_t>(value < 0 ? value - 0.5 : value + 0.5);
}

}  // namespace

int64_t nextReferenceS(int64_t nowUs, const CycleTiming& timing) {
  const int64_t interval = timing.intervalS;
  // Primo multiplo dell'intervallo strettamente dopo l'istante attuale.
  // nowUs è sempre positivo (dopo il 1970), quindi la divisione intera
  // arrotonda verso il basso.
  const int64_t nowS = nowUs / kUs;
  int64_t refS = (nowS / interval + 1) * interval;
  const int64_t leftUs = refS * kUs - nowUs;

  // Veglia poco prima di un multiplo (timer in anticipo oltre la
  // correzione): vale come aggiornamento di quel multiplo, si dorme fino al
  // successivo.
  if (leftUs <= static_cast<int64_t>(timing.toleranceS) * kUs) {
    refS += interval;
  }
  // Sonno troppo breve: si salta al multiplo successivo. Le regole valgono
  // per l'ora piena; il margine si aggiunge dopo (§5.2 della v0.3.1).
  if (refS * kUs - nowUs < static_cast<int64_t>(timing.minSleepS) * kUs) {
    refS += interval;
  }
  return refS;
}

int64_t wakeForReferenceUs(int64_t referenceS, const CycleTiming& timing) {
  return (referenceS + static_cast<int64_t>(timing.marginS)) * kUs;
}

int64_t programmedSleepUs(int64_t realUs, double driftPct) {
  return roundToInt64(static_cast<double>(realUs) * driftFactor(driftPct));
}

DriftUpdate updateDriftEstimate(bool hasEstimate, float estimatePct, float measuredPct) {
  DriftUpdate u;
  u.anomalous = measuredPct > DRIFT_MAX_PLAUSIBLE_PCT || measuredPct < -DRIFT_MAX_PLAUSIBLE_PCT;
  if (u.anomalous) {
    u.estimatePct = estimatePct;
  } else if (!hasEstimate) {
    // La prima misura sostituisce la stima iniziale (0, nessuna correzione):
    // una media con lo zero sottostimerebbe la deriva per molte ore.
    u.estimatePct = measuredPct;
  } else {
    // Media mobile esponenziale: segue i cambi lenti (temperatura) e smorza
    // l'errore di una singola misura.
    u.estimatePct = estimatePct + DRIFT_EMA_WEIGHT * (measuredPct - estimatePct);
  }
  return u;
}

int64_t estimateRealWakeUs(int64_t sleepStartRealUs, int64_t measuredSleepUs, double driftPct) {
  // L'ora interna ha contato il sonno con l'oscillatore del timer, che corre
  // avanti della deriva: la durata reale è quella misurata divisa per
  // (1 + deriva).
  return sleepStartRealUs +
         roundToInt64(static_cast<double>(measuredSleepUs) / driftFactor(driftPct));
}

AfterSyncCheck checkAfterSync(int64_t nowUs, int64_t referenceS, uint8_t shortSleeps,
                              double driftPct, const CycleTiming& timing) {
  AfterSyncCheck c = {false, 0, false, 0, 0};
  if (referenceS == 0) {
    return c;
  }
  c.earlyUs = referenceS * kUs - nowUs;
  c.early = c.earlyUs > 0;
  if (!c.early || shortSleeps >= MAX_SHORT_SLEEPS) {
    return c;
  }
  // Stessa ora piena di riferimento: il sonno arriva al suo margine, con la
  // deriva stimata appena aggiornata dalla misura di questa veglia.
  c.shortSleep = true;
  c.shortSleepRealUs = wakeForReferenceUs(referenceS, timing) - nowUs;
  c.shortSleepProgrammedUs = programmedSleepUs(c.shortSleepRealUs, driftPct);
  return c;
}

void sleepUntil(int64_t wakeAtUs) {
  cycle_state::State& st = cycle_state::state();
  const int64_t internalNowUs = time_sync::nowUs();
  const int64_t realNowUs = internalNowUs - st.internalAheadUs;
  int64_t realSleepUs = wakeAtUs - realNowUs;
  // Non dovrebbe succedere (il sonno minimo supera la durata di una
  // veglia), ma un timer a zero o negativo farebbe svegliare subito in un
  // ciclo continuo di riavvii.
  if (realSleepUs < kUs) {
    realSleepUs = kUs;
    wakeAtUs = realNowUs + realSleepUs;
  }
  const double driftPct = st.driftEstimateValid ? st.driftEstimatePct : 0.0;
  int64_t sleepUs = programmedSleepUs(realSleepUs, driftPct);
  if (sleepUs < kUs) {
    sleepUs = kUs;
  }

  // Annotati in memoria RTC per il prossimo risveglio: istante previsto
  // (puntualità), inizio del sonno in ora interna e in ora reale stimata
  // (stima dell'ora reale al risveglio) e sonno programmato (deriva, §5.5 della
  // v0.3: lo scarto dell'ora interna si accumula sulla durata programmata).
  st.expectedWakeUs = wakeAtUs;
  st.sleepStartUs = internalNowUs;
  st.sleepStartRealUs = realNowUs;
  st.sleepSinceSyncUs += sleepUs;
  ++st.sleepsSinceSync;
  char realText[16];
  char sleepText[16];
  time_sync::formatDecimal(realText, sizeof(realText), static_cast<double>(realSleepUs) / 1e6, 1);
  time_sync::formatDecimal(sleepText, sizeof(sleepText), static_cast<double>(sleepUs) / 1e6, 1);
  char wakeText[16];
  time_sync::formatLocal(wakeText, sizeof(wakeText), static_cast<time_t>(wakeAtUs / kUs),
                         "%H:%M:%S");

  // La driver board è già spenta alla fine di ogni schermata; qui il pin
  // PWR viene bloccato basso per tutta la durata del deep sleep (§3).
  display_power::holdOffDuringSleep();
  Serial.printf("Deep sleep per %s s reali, %s s programmati: risveglio dal timer alle %s\n",
                realText, sleepText, wakeText);
  Serial.flush();  // aspetta che l'ultimo messaggio sia uscito dalla seriale

  // Una sola sorgente di risveglio: il timer RTC. Durante il deep sleep
  // conta con l'oscillatore interno lento (la LOLIN D32 non ha il quarzo da
  // 32,768 kHz), calibrato all'avvio ma soggetto a deriva: per questo la
  // durata programmata è corretta con la deriva stimata. Lo stesso
  // orologio porta avanti l'ora interna.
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
