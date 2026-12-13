// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Almanacco firmware v0.3.0 "Ora e risveglio orario".
//
// Dopo un'accensione o un RESET la cornice apre il portale di
// configurazione della v0.2. Alla chiusura, se c'è una rete salvata,
// sincronizza l'ora con NTP ed entra nel ciclo di aggiornamento: deep sleep,
// risveglio dal timer allo scoccare di ogni ora (ogni 2 minuti
// nell'ambiente di prova rapida lolin_d32_fast), prova di connettività,
// sincronizzazione dell'ora, schermata di prova, di nuovo deep sleep. Ai
// risvegli dal timer il portale non si apre. A ogni risveglio la seriale
// riporta i tempi della connessione e la deriva del timer del deep sleep.
//
// Compilato con ALMANACCO_CLEAR_SCREEN (ambiente lolin_d32_clear) diventa la
// "modalità pulizia schermo": riporta il display tutto a bianco, senza
// accendere il WiFi, da fare prima di lasciare il pannello inutilizzato a
// lungo.

#include <Arduino.h>
#include <esp_mac.h>
#include <esp_sleep.h>
#include <esp_system.h>

#ifndef ALMANACCO_CLEAR_SCREEN
#include <WiFi.h>
#include <esp_timer.h>

#include "connectivity_check.h"
#include "cycle_state.h"
#include "self_check.h"
#include "settings.h"
#include "time_sync.h"
#include "wifi_portal.h"
#endif

#include "board_pins.h"
#include "display_power.h"
#include "scheduler.h"
#include "screens.h"

namespace {

constexpr const char* kFirmwareBanner = "Almanacco firmware v0.3.0 ora-risveglio";

const char* resetReasonText(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:
      // Sull'ESP32 il tasto RESET agisce sul pin EN, che riavvia il chip
      // esattamente come un'accensione: per questo i due casi coincidono.
      return "accensione o tasto RESET";
    case ESP_RST_EXT:
      return "reset da pin esterno";
    case ESP_RST_SW:
      return "reset software";
    case ESP_RST_PANIC:
      return "reset dopo un errore del firmware (panic)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
      return "reset del watchdog";
    case ESP_RST_DEEPSLEEP:
      return "risveglio dal deep sleep";
    case ESP_RST_BROWNOUT:
      return "calo di tensione (brownout)";
    default:
      return "altra causa";
  }
}

const char* wakeupCauseText(esp_sleep_wakeup_cause_t cause) {
  switch (cause) {
    case ESP_SLEEP_WAKEUP_UNDEFINED:
      // Avvio che non viene da un deep sleep (accensione, RESET, caricamento).
      return "nessuna (non da deep sleep)";
    case ESP_SLEEP_WAKEUP_TIMER:
      return "timer del deep sleep";
    default:
      return "altra sorgente";
  }
}

void printBootInfo(esp_sleep_wakeup_cause_t wakeCause) {
  Serial.println(kFirmwareBanner);

  Serial.printf("Chip: %s, revisione %u\n", ESP.getChipModel(),
                static_cast<unsigned>(ESP.getChipRevision()));
  Serial.printf("Flash: %u MB\n",
                static_cast<unsigned>(ESP.getFlashChipSize() / (1024 * 1024)));

  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  Serial.printf("MAC: %02X:%02X:%02X:%02X:%02X:%02X\n", mac[0], mac[1],
                mac[2], mac[3], mac[4], mac[5]);

  const esp_reset_reason_t reason = esp_reset_reason();
  Serial.printf("Causa dell'avvio: %s (codice %d)\n", resetReasonText(reason),
                static_cast<int>(reason));
  Serial.printf("Causa del risveglio: %s (codice %d)\n", wakeupCauseText(wakeCause),
                static_cast<int>(wakeCause));
}

#ifndef ALMANACCO_CLEAR_SCREEN

constexpr int64_t kUs = 1000000LL;

// Spegne la radio (§3 della v0.3): sempre prima del refresh del display,
// così radio e driver board non restano accese insieme.
void radioOff() {
  WiFi.mode(WIFI_OFF);
  Serial.println("WiFi spento");
}

// Istante del prossimo risveglio (§5.4): allineato ai multipli
// dell'intervallo se l'ora è stata sincronizzata almeno una volta, anche se
// questa volta la sincronizzazione è fallita (si usa l'ora interna);
// altrimenti sonno fisso, perché non si sa che ore sono.
int64_t planNextWakeUs(const cycle_state::State& st) {
  const int64_t now = time_sync::nowUs();
  if (st.everSynced) {
    return scheduler::nextAlignedWakeS(now, CYCLE_TIMING) * kUs;
  }
  return now + static_cast<int64_t>(CYCLE_TIMING.fallbackSleepS) * kUs;
}

// Riga "Prossimo aggiornamento" delle schermate 2 e 4 (§6).
String nextUpdateLine(const cycle_state::State& st, int64_t wakeAtUs) {
  char line[48];
  if (st.everSynced) {
    char hhmm[8];
    time_sync::formatLocal(hhmm, sizeof(hhmm), static_cast<time_t>(wakeAtUs / kUs), "%H:%M");
    snprintf(line, sizeof(line), "Prossimo aggiornamento: %s", hhmm);
  } else {
    const unsigned minutes = CYCLE_TIMING.fallbackSleepS / 60;
    snprintf(line, sizeof(line), "Prossimo aggiornamento: tra %u %s", minutes,
             minutes == 1 ? "minuto" : "minuti");
  }
  return String(line);
}

// Ora locale di un istante in microsecondi, con i decimi di secondo:
// "10:02:03,4". Serve a confrontare a colpo d'occhio risvegli e scarti.
void formatTimeTenths(char* out, size_t size, int64_t us) {
  char hms[12];
  time_sync::formatLocal(hms, sizeof(hms), static_cast<time_t>(us / kUs), "%H:%M:%S");
  snprintf(out, size, "%s,%d", hms, static_cast<int>((us % kUs) / 100000));
}

// Dopo una sincronizzazione riuscita a un risveglio: deriva del timer
// (§5.5) e puntualità del risveglio rispetto all'istante previsto.
void measureAfterSync(cycle_state::State& st, const time_sync::SyncResult& sync) {
  // L'istante del risveglio in ora NTP: ora attuale meno il tempo da
  // quando il chip si è avviato (esp_timer parte da zero a ogni avvio; il
  // caricamento del firmware dalla flash, prima, dura qualche decimo).
  const int64_t wakeNtpUs = time_sync::nowUs() - esp_timer_get_time();
  char wakeText[16];
  char expectedText[16];
  char deltaText[16];
  formatTimeTenths(wakeText, sizeof(wakeText), wakeNtpUs);
  formatTimeTenths(expectedText, sizeof(expectedText), st.expectedWakeUs);
  const double deltaS = static_cast<double>(wakeNtpUs - st.expectedWakeUs) / 1e6;
  time_sync::formatDecimal(deltaText, sizeof(deltaText), deltaS < 0 ? -deltaS : deltaS, 1);
  Serial.printf("Puntualita': risveglio alle %s (ora NTP, circa), previsto alle %s: %s s %s\n",
                wakeText, expectedText, deltaText, deltaS < 0 ? "in anticipo" : "in ritardo");

  // Lo scarto dell'ora interna si è accumulato su tutti i sonni dall'ultima
  // sincronizzazione riuscita (uno solo, se l'ultima veglia l'ha ricevuta).
  // Mentre la cornice è sveglia l'ora interna la conta il quarzo da 40 MHz,
  // che non deriva in modo apprezzabile.
  const double sleptS = static_cast<double>(st.sleepSinceSyncUs) / 1e6;
  if (sleptS <= 0.0) {
    Serial.println("Deriva: non misurabile (nessun sonno dall'ultima sincronizzazione)");
    return;
  }
  const double driftPct = sync.offsetS / sleptS * 100.0;
  char offsetText[16];
  char sleptText[16];
  char driftText[16];
  time_sync::formatDecimal(offsetText, sizeof(offsetText),
                           sync.offsetS < 0 ? -sync.offsetS : sync.offsetS, 1);
  time_sync::formatDecimal(sleptText, sizeof(sleptText), sleptS, 0);
  time_sync::formatDecimal(driftText, sizeof(driftText), driftPct, 2, true);
  Serial.printf("Deriva: ora interna %s di %s s su %s s di sonno (%s %%)",
                sync.offsetS < 0 ? "indietro" : "avanti", offsetText, sleptText, driftText);
  if (st.sleepsSinceSync > 1) {
    Serial.printf(", %lu sonni dall'ultima sincronizzazione",
                  static_cast<unsigned long>(st.sleepsSinceSync));
  }
  Serial.println();

  st.stats.driftPct.add(static_cast<float>(driftPct));
  st.lastDriftValid = true;
  st.lastDriftPct = static_cast<float>(driftPct);
}

// Registra una sincronizzazione riuscita: da qui riparte il conto dei sonni
// per la prossima misura della deriva.
void recordSync(cycle_state::State& st) {
  st.everSynced = true;
  st.lastSyncS = time_sync::nowUs() / kUs;
  st.sleepSinceSyncUs = 0;
  st.sleepsSinceSync = 0;
}

// Riga riassuntiva del risveglio (§5.6), solo ASCII.
void printWakeSummary(const cycle_state::State& st, const time_sync::SyncResult& sync,
                      bool syncTried, bool driftMeasured, int64_t wakeAtUs) {
  char radioText[16];
  time_sync::formatDecimal(radioText, sizeof(radioText), st.lastRadioMs / 1000.0, 1);
  char ntpText[32];
  if (!syncTried) {
    snprintf(ntpText, sizeof(ntpText), "NTP non tentato");
  } else if (sync.ok) {
    snprintf(ntpText, sizeof(ntpText), "NTP OK %lu ms", static_cast<unsigned long>(sync.durationMs));
  } else {
    snprintf(ntpText, sizeof(ntpText), "NTP ERRORE");
  }
  char driftText[32];
  if (driftMeasured) {
    char value[16];
    time_sync::formatDecimal(value, sizeof(value), st.lastDriftPct, 2, true);
    snprintf(driftText, sizeof(driftText), "deriva %s %%", value);
  } else {
    snprintf(driftText, sizeof(driftText), "deriva non misurata");
  }
  char resultText[48];
  if (st.lastOutcome == cycle_state::Outcome::kOk) {
    snprintf(resultText, sizeof(resultText), "OK");
  } else {
    snprintf(resultText, sizeof(resultText), "errore (%s)",
             cycle_state::outcomeText(st.lastOutcome));
  }
  char wakeText[12];
  time_sync::formatLocal(wakeText, sizeof(wakeText), static_cast<time_t>(wakeAtUs / kUs),
                         "%H:%M:%S");
  const long sleepS = static_cast<long>((wakeAtUs - time_sync::nowUs() + kUs / 2) / kUs);

  Serial.printf("Risveglio %lu (falliti %lu): esito %s, %s, radio accesa %s s, %s; "
                "prossimo alle %s (sonno %ld s)\n",
                static_cast<unsigned long>(st.wakeCount), static_cast<unsigned long>(st.failedCount),
                resultText, ntpText, radioText, driftText, wakeText,
                sleepS);
}

// Percorso del portale (§5.2): dopo un'accensione, un RESET o un caricamento.
[[noreturn]] void runPortalPath() {
#ifdef ALMANACCO_FAST_CYCLE
  // Verifiche automatiche del calcolo del sonno e dell'ora legale (§5.4.1),
  // solo nell'ambiente rapido e solo all'avvio dal portale.
  self_check::run();
#endif

  // Impostazioni salvate. Il nome della rete si stampa, la password mai.
  settings::Settings s = settings::load();
  if (s.hasWifi()) {
    Serial.printf("Rete salvata: %s\n", s.wifiSsid.c_str());
  } else {
    Serial.println("Nessuna rete salvata");
  }

  // Radio accesa e password dell'hotspot (generata al primo avvio).
  wifi_portal::startRadio(s);

  // Portale con o senza rete salvata. Gli errori del display non lo fermano.
  const wifi_portal::Outcome outcome = wifi_portal::run(s);

  String ssid;
  connectivity_check::Result check;
  if (outcome.configured) {
    ssid = outcome.ssid;
    check = outcome.check;
  } else if (s.hasWifi()) {
    // Spegnimento per inattività o tetto con una rete salvata: si prova quella.
    ssid = s.wifiSsid;
    check = connectivity_check::run(s.wifiSsid.c_str(), s.wifiPass.c_str());
  } else {
    // Nessuna rete salvata: schermata 3 e nessun risveglio, come nella v0.2.
    radioOff();
    screens::showNotConfigured();
    scheduler::sleepForever();
  }

  // Da qui la cornice entra nel ciclo, anche se la prova è fallita: si
  // riprova al prossimo risveglio. Lo stato del ciclo riparte da zero.
  cycle_state::reset();
  cycle_state::State& st = cycle_state::state();

  // NTP solo se la cornice è collegata alla rete (passi 1 e 2 riusciti).
  time_sync::SyncResult sync;
  if (check.credentialsValid()) {
    sync = time_sync::sync();
    if (sync.ok) {
      recordSync(st);
    }
  }
  radioOff();

  String timeLine;
  if (sync.ok) {
    char hhmm[8];
    char date[20];
    const time_t now = static_cast<time_t>(time_sync::nowUs() / kUs);
    time_sync::formatLocal(hhmm, sizeof(hhmm), now, "%H:%M");
    time_sync::formatDayDate(date, sizeof(date), now);
    timeLine = String("Ora: ") + hhmm + ", " + date;
  } else if (check.credentialsValid()) {
    timeLine = "Ora: non ricevuta";
  }

  const int64_t wakeAtUs = planNextWakeUs(st);
  const String nextLine = nextUpdateLine(st, wakeAtUs);
  Serial.printf("Ingresso nel ciclo: %s\n", nextLine.c_str());
  screens::showResult(ssid, check, timeLine, nextLine);
  scheduler::sleepUntil(wakeAtUs);
}

// Veglia dal timer (§5.3): niente portale, un solo tentativo, poi di nuovo
// deep sleep in ogni caso.
[[noreturn]] void runCycleWake() {
  cycle_state::State& st = cycle_state::state();
  ++st.wakeCount;

  // 1. Ora interna (prima della sincronizzazione) e risveglio previsto.
  char nowText[16];
  char expectedText[16];
  char sleptAtText[16];
  formatTimeTenths(nowText, sizeof(nowText), time_sync::nowUs());
  formatTimeTenths(expectedText, sizeof(expectedText), st.expectedWakeUs);
  formatTimeTenths(sleptAtText, sizeof(sleptAtText), st.sleepStartUs);
  Serial.printf("Risveglio %lu dal timer: ora interna %s%s, risveglio previsto alle %s "
                "(addormentata alle %s)\n",
                static_cast<unsigned long>(st.wakeCount), nowText,
                st.everSynced ? "" : " (mai sincronizzata)", expectedText, sleptAtText);

  // 2. Caso anomalo: nessuna rete salvata.
  const settings::Settings s = settings::load();
  if (!s.hasWifi()) {
    Serial.println("Nessuna rete salvata: il ciclo si ferma");
    screens::showNotConfigured();
    scheduler::sleepForever();
  }

  // 3. Prova di connettività completa (passo HTTPS compreso, §5.3).
  const uint32_t radioStart = millis();
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  const connectivity_check::Result check =
      connectivity_check::run(s.wifiSsid.c_str(), s.wifiPass.c_str());

  // 4. NTP se la cornice è collegata, anche se DNS o HTTPS sono falliti:
  //    NTP usa UDP e può riuscire lo stesso.
  time_sync::SyncResult sync;
  const bool syncTried = check.credentialsValid();
  if (syncTried) {
    sync = time_sync::sync();
  }

  // 6. WiFi spento prima di tutto il resto (§3).
  radioOff();
  st.lastRadioMs = millis() - radioStart;

  // 5. Deriva e puntualità, solo con l'ora appena ricevuta. Si misura
  //    solo se l'ora era già stata sincronizzata: altrimenti l'ora interna
  //    partiva dal 1970 e lo scarto non direbbe nulla sul timer.
  bool driftMeasured = false;
  if (sync.ok) {
    if (st.everSynced) {
      measureAfterSync(st, sync);
      driftMeasured = st.sleepSinceSyncUs > 0;
    } else {
      Serial.println("Deriva: non misurabile (ora mai sincronizzata prima)");
    }
    recordSync(st);
  }

  // 7. Stato, statistiche e riga riassuntiva.
  cycle_state::Outcome outcome = cycle_state::outcomeFromCheck(check);
  if (outcome == cycle_state::Outcome::kOk && !sync.ok) {
    outcome = cycle_state::Outcome::kNoTime;
  }
  st.lastOutcome = outcome;
  st.lastWifiReason = check.wifiReason;
  st.lastAttemptS = time_sync::nowUs() / kUs;
  if (outcome != cycle_state::Outcome::kOk) {
    ++st.failedCount;
  }
  cycle_state::addCheckTimes(check);
  if (sync.ok) {
    st.stats.ntpMs.add(sync.durationMs);
  }
  st.stats.radioMs.add(st.lastRadioMs);

  const int64_t wakeAtUs = planNextWakeUs(st);
  printWakeSummary(st, sync, syncTried, driftMeasured, wakeAtUs);
  if (st.wakeCount % STATS_BLOCK_EVERY_WAKES == 0) {
    cycle_state::printStats();
  }

  // 8. Schermata 4. Un errore del display non ferma il ciclo (§6).
  screens::showCycle(st, nextUpdateLine(st, wakeAtUs));

  // 9. Deep sleep fino al prossimo risveglio, calcolato prima del refresh:
  //    il sonno si accorcia della durata del refresh.
  scheduler::sleepUntil(wakeAtUs);
}

#endif  // ALMANACCO_CLEAR_SCREEN

}  // namespace

void setup() {
  // Se arriviamo da un deep sleep, PWR è ancora bloccato basso: lo
  // sblocchiamo subito, prima di qualsiasi altro uso del pin.
  display_power::releaseHold();

  // Seriale. L'attesa vale anche ai risvegli dal timer: al banco serve al
  // monitor per riagganciarsi; con la batteria (v0.7) andrà ripensata.
  Serial.begin(SERIAL_BAUD);
  delay(SERIAL_WAIT_MS);
  Serial.println();
  const esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();
  printBootInfo(wakeCause);

#ifdef ALMANACCO_CLEAR_SCREEN
  Serial.println("Modalita' pulizia schermo: il display verra' riportato a bianco");
  screens::showBlank();
  scheduler::sleepForever();
#else
  // Il fuso serve a ogni conversione in ora locale, anche senza rete.
  time_sync::applyTimeZone();

  // Scelta del percorso (§5.1): il ciclo solo con un risveglio dal timer e
  // la memoria RTC scritta da questo firmware; in ogni altro caso il
  // portale, che dopo un RESET è l'unico modo di riconfigurare la cornice.
  const bool rtcValid = cycle_state::isValid();
  Serial.printf("Memoria RTC: %s\n", rtcValid ? "valida" : "non valida (stato azzerato)");
  if (wakeCause == ESP_SLEEP_WAKEUP_TIMER && rtcValid) {
    runCycleWake();
  }
  runPortalPath();
#endif
}

void loop() {
  // Mai raggiunto: setup() termina sempre con il deep sleep.
}
