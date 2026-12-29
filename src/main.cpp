// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Almanacco firmware v0.6.0 "Schermata della giornata".
//
// Dopo un'accensione o un RESET la cornice apre il portale di
// configurazione della v0.2. Alla chiusura, se c'è una rete salvata,
// sincronizza l'ora con NTP ed entra nel ciclo di aggiornamento: deep sleep,
// risveglio dal timer poco dopo ogni ora piena (30 s; ogni 2 minuti, 2 s
// dopo il minuto pari, nell'ambiente di prova rapida lolin_d32_fast),
// collegamento alla rete, sincronizzazione dell'ora, eventi del giorno dal
// calendario (se collegato), meteo da Open-Meteo ogni 3 ore (se la località è
// impostata), schermata della giornata, di nuovo deep sleep. Dopo un errore
// la giornata si disegna dagli ultimi eventi ricevuti, conservati in memoria
// RTC. Ai risvegli dal timer il portale non si apre. Il sonno è corretto con la deriva stimata del timer; se dopo l'NTP risulta che la
// cornice è ancora prima dell'ora piena, torna a dormire senza aggiornare.
// A ogni risveglio la seriale riporta i tempi della connessione, il ritardo
// sull'ora piena e la deriva del timer del deep sleep.
//
// Compilato con ALMANACCO_CLEAR_SCREEN (ambiente lolin_d32_clear) diventa la
// "modalità pulizia schermo": riporta il display tutto a bianco, senza
// accendere il WiFi, da fare prima di lasciare il pannello inutilizzato a
// lungo.
//
// Compilato con ALMANACCO_CENTER_SCREEN (ambiente lolin_d32_center) diventa la
// "modalità centramento": disegna cinque cornici di prova per centrare il
// display dietro il passe-partout, sempre senza WiFi e senza toccare le
// impostazioni salvate.
//
// Compilato con ALMANACCO_DEMO_SCREEN (ambiente lolin_d32_demo) diventa
// l'"ambiente dimostrativo": mostra a rotazione otto scene con dati finti,
// una ogni 3 minuti, con la vera impaginazione della giornata, sempre senza
// WiFi e senza toccare le impostazioni salvate.

#include <Arduino.h>
#include <esp_mac.h>
#include <esp_sleep.h>
#include <esp_system.h>

// Le modalità di servizio fanno un solo refresh e dormono: niente radio,
// portale, impostazioni o ciclo.
#if defined(ALMANACCO_CLEAR_SCREEN) + defined(ALMANACCO_CENTER_SCREEN) + \
        defined(ALMANACCO_DEMO_SCREEN) > 1
#error "Le modalita' di servizio (CLEAR, CENTER, DEMO) non si usano insieme"
#endif
#if defined(ALMANACCO_CLEAR_SCREEN) || defined(ALMANACCO_CENTER_SCREEN) || \
    defined(ALMANACCO_DEMO_SCREEN)
#define ALMANACCO_SERVICE_MODE
#endif

#ifndef ALMANACCO_SERVICE_MODE
#include <WiFi.h>
#include <esp_timer.h>

#include "connectivity_check.h"
#include "cycle_state.h"
#include "day_layout.h"
#include "event_source.h"
#include "event_store.h"
#include "event_view.h"
#include "self_check.h"
#include "settings.h"
#include "setup_check.h"
#include "time_sync.h"
#include "weather_source.h"
#include "weather_summary.h"
#include "wifi_portal.h"
#endif

#ifdef ALMANACCO_DEMO_SCREEN
#include <esp_attr.h>

#include "demo_scenes.h"
#include "time_sync.h"
#endif

#include "board_pins.h"
#include "display_power.h"
#include "scheduler.h"
#include "screens.h"

#ifndef ALMANACCO_SERVICE_MODE
// Stack del task che esegue setup(): gli 8 KB predefiniti del core sono
// pochi con due connessioni TLS e la lettura del JSON nella stessa veglia.
// 12 KB come il task della prova nel portale.
SET_LOOP_TASK_STACK_SIZE(12 * 1024);
#endif

namespace {

constexpr const char* kFirmwareBanner = "Almanacco firmware v" FIRMWARE_VERSION " giornata";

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

#ifdef ALMANACCO_DEMO_SCREEN

// Scene già mostrate. In memoria RTC, che resta alimentata nel deep sleep:
// dopo un RESET si riparte dalla prima.
RTC_DATA_ATTR uint32_t g_scenesShown;

// Una scena per veglia, poi deep sleep: tra una scena e l'altra scheda e
// pannello restano a riposo, come nel ciclo vero.
[[noreturn]] void runDemo() {
  time_sync::applyTimeZone();
  const uint8_t scene = static_cast<uint8_t>(g_scenesShown % demo_scenes::kCount + 1);
  ++g_scenesShown;
  Serial.printf("Modalita' dimostrativa: scena %u di %u\n", static_cast<unsigned>(scene),
                static_cast<unsigned>(demo_scenes::kCount));
  screens::showDay(demo_scenes::build(scene));
  scheduler::sleepUntil(time_sync::nowUs() + static_cast<int64_t>(DEMO_SCENE_S) * 1000000LL);
}

#endif  // ALMANACCO_DEMO_SCREEN

#ifndef ALMANACCO_SERVICE_MODE

constexpr int64_t kUs = 1000000LL;

// Spegne la radio (§3 della v0.3): sempre prima del refresh del display,
// così radio e driver board non restano accese insieme.
void radioOff() {
  WiFi.mode(WIFI_OFF);
  Serial.println("WiFi spento");
}

// Deriva stimata in uso per correggere i sonni: 0 finché non è misurata.
double driftEstimatePct(const cycle_state::State& st) {
  return st.driftEstimateValid ? st.driftEstimatePct : 0.0;
}

// Istante del prossimo risveglio (§5.4 della v0.3, §5.2 della v0.3.1):
// ora piena di riferimento più il margine se l'ora è stata sincronizzata
// almeno una volta, anche se questa volta la sincronizzazione è fallita (si
// usa l'ora reale stimata); altrimenti sonno fisso, perché non si sa che ore
// sono, e nessuna ora piena di riferimento. Annota il riferimento nello
// stato e azzera il conto dei brevi sonni.
int64_t planNextWakeUs(cycle_state::State& st) {
  const int64_t now = cycle_state::realNowUs();
  st.shortSleeps = 0;
  if (st.everSynced) {
    st.referenceS = scheduler::nextReferenceS(now, CYCLE_TIMING);
    return scheduler::wakeForReferenceUs(st.referenceS, CYCLE_TIMING);
  }
  st.referenceS = 0;
  return now + static_cast<int64_t>(CYCLE_TIMING.fallbackSleepS) * kUs;
}

// Riga "Prossimo aggiornamento" della schermata 2.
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

// Secondi con un decimale e il segno: "+1,8".
void formatSignedSeconds(char* out, size_t size, int64_t us) {
  time_sync::formatDecimal(out, size, static_cast<double>(us) / 1e6, 1, true);
}

// Dopo una sincronizzazione riuscita a un risveglio: puntualità rispetto
// all'istante previsto e ritardo sull'ora piena di riferimento (§5.5 della
// v0.3.1). Restituisce true se il ritardo è stato misurato.
bool measureDelay(cycle_state::State& st, int64_t* delayUs) {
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

  if (st.referenceS == 0) {
    return false;  // sonno non allineato: nessuna ora piena di riferimento
  }
  *delayUs = wakeNtpUs - st.referenceS * kUs;
  st.stats.delayS.add(static_cast<float>(*delayUs) / 1e6f);
  char refText[8];
  char delayText[16];
  time_sync::formatLocal(refText, sizeof(refText), static_cast<time_t>(st.referenceS), "%H:%M");
  formatSignedSeconds(delayText, sizeof(delayText), *delayUs);
  // Negativo se il timer ha svegliato la cornice prima dell'ora piena: non
  // è ancora un problema, conta l'ora in cui la cornice lavora, che si
  // controlla subito dopo (checkAfterSync).
  Serial.printf("Ritardo sull'ora piena delle %s: %s s\n", refText, delayText);
  return true;
}

// Dopo una sincronizzazione riuscita a un risveglio: deriva del timer
// (§5.5 della v0.3). Restituisce true se è stata misurata.
bool measureDrift(cycle_state::State& st, const time_sync::SyncResult& sync, float* driftPct) {
  // Lo scarto dell'ora interna si è accumulato su tutti i sonni dall'ultima
  // sincronizzazione riuscita (uno solo, se l'ultima veglia l'ha ricevuta),
  // brevi sonni compresi. Mentre la cornice è sveglia l'ora interna la conta
  // il quarzo da 40 MHz, che non deriva in modo apprezzabile.
  const double sleptS = static_cast<double>(st.sleepSinceSyncUs) / 1e6;
  if (sleptS <= 0.0) {
    Serial.println("Deriva: non misurabile (nessun sonno dall'ultima sincronizzazione)");
    return false;
  }
  const double pct = sync.offsetS / sleptS * 100.0;
  char offsetText[16];
  char sleptText[16];
  char driftText[16];
  time_sync::formatDecimal(offsetText, sizeof(offsetText),
                           sync.offsetS < 0 ? -sync.offsetS : sync.offsetS, 1);
  time_sync::formatDecimal(sleptText, sizeof(sleptText), sleptS, 0);
  time_sync::formatDecimal(driftText, sizeof(driftText), pct, 2, true);
  Serial.printf("Deriva: ora interna %s di %s s su %s s di sonno (%s %%)",
                sync.offsetS < 0 ? "indietro" : "avanti", offsetText, sleptText, driftText);
  if (st.sleepsSinceSync > 1) {
    Serial.printf(", %lu sonni dall'ultima sincronizzazione",
                  static_cast<unsigned long>(st.sleepsSinceSync));
  }
  Serial.println();
  st.stats.driftPct.add(static_cast<float>(pct));
  *driftPct = static_cast<float>(pct);
  return true;
}

// Aggiorna la deriva stimata con una misura (§5.3 della v0.3.1).
void updateDriftEstimate(cycle_state::State& st, float measuredPct) {
  const scheduler::DriftUpdate u =
      scheduler::updateDriftEstimate(st.driftEstimateValid, st.driftEstimatePct, measuredPct);
  char measured[16];
  char before[16];
  char after[16];
  time_sync::formatDecimal(measured, sizeof(measured), measuredPct, 2, true);
  time_sync::formatDecimal(before, sizeof(before), st.driftEstimatePct, 2, true);
  time_sync::formatDecimal(after, sizeof(after), u.estimatePct, 2, true);
  if (u.anomalous) {
    char limit[16];
    time_sync::formatDecimal(limit, sizeof(limit), DRIFT_MAX_PLAUSIBLE_PCT, 0);
    if (st.driftEstimateValid) {
      Serial.printf("Deriva: misura %s %% anomala (oltre +-%s %%), deriva stimata invariata %s %%\n",
                    measured, limit, before);
    } else {
      Serial.printf("Deriva: misura %s %% anomala (oltre +-%s %%), deriva stimata non ancora misurata\n",
                    measured, limit);
    }
    return;
  }
  if (st.driftEstimateValid) {
    Serial.printf("Deriva stimata: %s %% (era %s %%, misura %s %%)\n", after, before, measured);
  } else {
    Serial.printf("Deriva stimata: %s %% (prima misura)\n", after);
  }
  st.driftEstimateValid = true;
  st.driftEstimatePct = u.estimatePct;
}

// Registra una sincronizzazione riuscita: da qui riparte il conto dei sonni
// per la prossima misura della deriva, e l'ora interna è di nuovo quella
// reale.
void recordSync(cycle_state::State& st) {
  st.everSynced = true;
  st.lastSyncS = time_sync::nowUs() / kUs;
  st.sleepSinceSyncUs = 0;
  st.sleepsSinceSync = 0;
  st.internalAheadUs = 0;
}

// Esito del tentativo NTP di una veglia, per la riga riassuntiva.
enum class NtpStatus : uint8_t { kNotTried, kNotTriedDns, kOk, kError };

// Esito della richiesta degli eventi di una veglia.
enum class EventsStatus : uint8_t { kNotLinked, kNotTried, kTried };

// Parte degli eventi della riga riassuntiva (§5.6 della v0.4).
void formatEvents(char* out, size_t size, EventsStatus status, const event_source::Result& events,
                  uint16_t total) {
  switch (status) {
    case EventsStatus::kNotLinked: snprintf(out, size, "calendario non collegato"); return;
    case EventsStatus::kNotTried: snprintf(out, size, "eventi non richiesti"); return;
    case EventsStatus::kTried: break;
  }
  if (events.ok) {
    snprintf(out, size, "eventi OK (%u) %lu ms", static_cast<unsigned>(total),
             static_cast<unsigned long>(events.totalMs));
  } else {
    char error[32];
    event_source::formatError(error, sizeof(error), events.error, events.httpStatus);
    snprintf(out, size, "eventi ERRORE (%s)", error);
  }
}

// Che cosa si è fatto del meteo in una veglia.
enum class WeatherStatus : uint8_t { kNoPlace, kNotTried, kMemory, kTried };

// Parte del meteo della riga riassuntiva (§8.3 della v0.5).
void formatWeather(char* out, size_t size, WeatherStatus status, const weather_source::Result& r,
                   bool usable) {
  switch (status) {
    case WeatherStatus::kNoPlace: snprintf(out, size, "meteo non impostato"); return;
    case WeatherStatus::kNotTried:
    case WeatherStatus::kMemory:
      snprintf(out, size, usable ? "meteo in memoria" : "meteo non richiesto");
      return;
    case WeatherStatus::kTried: break;
  }
  if (r.ok) {
    snprintf(out, size, "meteo OK %lu ms", static_cast<unsigned long>(r.totalMs));
  } else {
    char error[32];
    weather_source::formatError(error, sizeof(error), r.error, r.httpStatus);
    snprintf(out, size, "meteo ERRORE (%s)", error);
  }
}

// Riga del meteo della schermata 2 (§8.1 della v0.5).
String weatherResultLine(const settings::Settings& s, const wifi_portal::Outcome& portal) {
  if (!s.hasPlace()) {
    return "Meteo: località non impostata";
  }
  if (portal.weatherTried && !portal.weather.ok) {
    char error[32];
    weather_source::formatError(error, sizeof(error), portal.weather.error,
                                portal.weather.httpStatus);
    return String("Meteo: errore (") + error + ")";
  }
  return "Meteo: " + s.placeName;
}

// Istanti su cui si calcola il meteo di una veglia.
struct WeatherTimes {
  bool known;    // l'ora vera è nota o stimata
  int64_t nowS;
  int64_t refS;  // ora piena a cui si riferiscono le ore rimanenti, 0 se manca
};

// Esito del meteo di una veglia.
struct WeatherOutcome {
  WeatherStatus status = WeatherStatus::kNoPlace;
  weather_source::Result result;
};

// Scarica il meteo se è il momento (§6.1 della v0.5). Richiede la radio
// accesa se dnsOk, e nessun'altra connessione sicura aperta.
WeatherOutcome updateWeather(cycle_state::State& st, const settings::Settings& s,
                             const WeatherTimes& times, bool dnsOk) {
  WeatherOutcome w;
  if (!s.hasPlace()) {
    return w;
  }
  w.status = WeatherStatus::kNotTried;
  if (!times.known) {
    return w;
  }
  const bool usable = weather_summary::isUsable(st.forecast, s.place, times.refS, times.nowS);
  if (!weather_summary::shouldDownload(times.refS, CYCLE_TIMING.intervalS, st.weatherFailed,
                                       usable)) {
    w.status = WeatherStatus::kMemory;
  } else if (dnsOk) {
    w.result = weather_source::fetch(s.place, times.refS, times.nowS, st.forecast);
    w.status = WeatherStatus::kTried;
    st.weatherFailed = !w.result.ok;
  } else {
    // Scaricamento previsto ma rete assente: vale come fallito, così si
    // riprova tra un'ora e non tra tre.
    st.weatherFailed = true;
  }
  return w;
}

// Calcolo del meteo, senza rete: dai dati appena arrivati o da quelli in
// memoria, anche quando WiFi, eventi o meteo sono falliti. Lo racconta in
// seriale e restituisce i testi per il display.
weather_summary::DayTexts summarizeWeather(const cycle_state::State& st,
                                           const settings::Settings& s, const WeatherTimes& times,
                                           const WeatherOutcome& w) {
  if (w.status == WeatherStatus::kNoPlace) {
    return {};
  }
  if (w.status == WeatherStatus::kTried) {
    weather_source::print(w.result, st.forecast);
  }
  if (!times.known || !weather_summary::isUsable(st.forecast, s.place, times.refS, times.nowS)) {
    Serial.println("Meteo: non disponibile");
    return {};
  }
  const weather_summary::Summary summary = weather_summary::compute(st.forecast, times.refS);
  char dataTime[8];
  time_sync::formatLocal(dataTime, sizeof(dataTime), static_cast<time_t>(st.forecast.fetchedS),
                         "%H:%M");
  if (!w.result.ok) {
    // Dopo un fallimento il prossimo tentativo è al prossimo risveglio.
    const int64_t nextS = st.weatherFailed
                              ? times.refS + CYCLE_TIMING.intervalS
                              : weather_summary::nextDownloadS(times.refS, CYCLE_TIMING.intervalS);
    char nextText[8];
    time_sync::formatLocal(nextText, sizeof(nextText), static_cast<time_t>(nextS), "%H:%M");
    Serial.printf("Meteo: dati in memoria delle %s, prossimo scaricamento alle %s\n", dataTime,
                  nextText);
  }
  char text[192];
  weather_summary::formatSerial(text, sizeof(text), summary);
  Serial.printf("Meteo: %s\n", text);
  const bool stale =
      weather_summary::isStale(st.forecast, times.refS, CYCLE_TIMING.intervalS);
  return weather_summary::buildDayTexts(summary, stale ? dataTime : nullptr);
}

// Dopo un errore degli eventi: che cosa resta da mostrare (§8 della v0.6).
void printStoredEvents(const cycle_state::State& st, int64_t referenceS) {
  if (!event_store::isValidFor(st.events, referenceS)) {
    Serial.println("Eventi: nessuna lista valida in memoria");
    return;
  }
  char hhmm[16] = "ora ignota";
  if (st.lastUpdateS != 0) {
    time_sync::formatLocal(hhmm, sizeof(hhmm), static_cast<time_t>(st.lastUpdateS), "alle %H:%M");
  }
  Serial.printf("Eventi: lista in memoria del %s, %u %s, ricevuta %s\n", st.events.date,
                static_cast<unsigned>(st.events.total), st.events.total == 1 ? "evento" : "eventi",
                hhmm);
}

// Schermata della giornata, sempre dalla lista in memoria RTC (§5 della
// v0.6). referenceS è 0 se l'ora non è mai arrivata.
void showDay(const cycle_state::State& st, const settings::Settings& s, int64_t referenceS,
             const weather_summary::DayTexts& weather) {
  day_layout::Input in = {};
  in.referenceS = referenceS;
  in.linked = s.hasCalendar();
  in.list = &st.events;
  in.codeRejected = cycle_state::codeRejected();
  in.hasPlace = s.hasPlace();
  in.weather = weather;
  in.lastOk = st.lastOutcome == cycle_state::Outcome::kOk;
  in.hasUpdate = st.hasUpdate;
  in.lastUpdateS = st.lastUpdateS;
  screens::showDay(in);
}

// Annota un aggiornamento riuscito (§5.3 della v0.4). receivedAtUs è
// l'istante di esp_timer in cui sono arrivati i dati: l'ora si ricava
// adesso, tornando indietro del tempo trascorso, perché nel portale la
// sincronizzazione arriva dopo gli eventi.
void recordUpdate(cycle_state::State& st, int64_t receivedAtUs) {
  st.hasUpdate = true;
  st.lastUpdateS =
      st.everSynced ? (cycle_state::realNowUs() - (esp_timer_get_time() - receivedAtUs)) / kUs : 0;
}

void printCalendarStatus(const settings::Settings& s) {
  Serial.printf("Calendario: %s\n", s.hasCalendar() ? "collegato" : "non collegato");
}

// Il nome si stampa, le coordinate no (§8.3 della v0.5).
void printPlaceStatus(const settings::Settings& s) {
  Serial.printf("Localita' del meteo: %s\n", s.hasPlace() ? s.placeName.c_str() : "non impostata");
}

// Deriva stimata per la riga riassuntiva: "+1,27 %" o "non ancora misurata".
void formatEstimate(char* out, size_t size, const cycle_state::State& st) {
  if (st.driftEstimateValid) {
    char value[16];
    time_sync::formatDecimal(value, sizeof(value), st.driftEstimatePct, 2, true);
    snprintf(out, size, "%s %%", value);
  } else {
    snprintf(out, size, "non ancora misurata");
  }
}

// Riga riassuntiva del risveglio (§5.6 della v0.3, §5.5 della v0.3.1),
// solo ASCII.
void printWakeSummary(const cycle_state::State& st, cycle_state::Outcome outcome,
                      const time_sync::SyncResult& sync, NtpStatus ntp, const char* eventsText,
                      const char* weatherText,
                      bool delayMeasured, int64_t delayUs, int64_t wakeAtUs) {
  char resultText[48] = "";
  // Un errore degli eventi è già nella loro parte della riga.
  if (outcome != cycle_state::Outcome::kOk && outcome != cycle_state::Outcome::kEvents) {
    snprintf(resultText, sizeof(resultText), "esito errore (%s), ",
             cycle_state::outcomeText(outcome));
  }
  char ntpText[40];
  switch (ntp) {
    case NtpStatus::kNotTried: snprintf(ntpText, sizeof(ntpText), "NTP non tentato"); break;
    case NtpStatus::kNotTriedDns:
      snprintf(ntpText, sizeof(ntpText), "NTP non tentato (DNS fallito)");
      break;
    case NtpStatus::kOk:
      snprintf(ntpText, sizeof(ntpText), "NTP OK %lu ms", static_cast<unsigned long>(sync.durationMs));
      break;
    case NtpStatus::kError: snprintf(ntpText, sizeof(ntpText), "NTP ERRORE"); break;
  }
  char radioText[16];
  time_sync::formatDecimal(radioText, sizeof(radioText), st.lastRadioMs / 1000.0, 1);
  char delayText[24];
  if (delayMeasured) {
    char value[16];
    formatSignedSeconds(value, sizeof(value), delayUs);
    snprintf(delayText, sizeof(delayText), "%s s", value);
  } else {
    snprintf(delayText, sizeof(delayText), "non misurato");
  }
  char driftText[24];
  formatEstimate(driftText, sizeof(driftText), st);
  char wakeText[12];
  time_sync::formatLocal(wakeText, sizeof(wakeText), static_cast<time_t>(wakeAtUs / kUs),
                         "%H:%M:%S");
  // Sonno calcolato adesso, prima del refresh; la riga "Deep sleep per"
  // riporta quello effettivo.
  char sleepText[16];
  const int64_t realSleepUs = wakeAtUs - cycle_state::realNowUs();
  time_sync::formatDecimal(sleepText, sizeof(sleepText),
                           scheduler::programmedSleepUs(realSleepUs, driftEstimatePct(st)) / 1e6, 1);

  Serial.printf("Risveglio %lu (falliti %lu, anticipati %lu): %s%s, %s, %s, radio accesa %s s, "
                "ritardo sull'ora %s, deriva stimata %s; prossimo alle %s (sonno %s s programmati)\n",
                static_cast<unsigned long>(st.wakeCount), static_cast<unsigned long>(st.failedCount),
                static_cast<unsigned long>(st.earlyCount), resultText, ntpText, eventsText,
                weatherText, radioText, delayText,
                driftText, wakeText, sleepText);
}

// Percorso del portale (§5.2): dopo un'accensione, un RESET o un caricamento.
[[noreturn]] void runPortalPath() {
#ifdef ALMANACCO_FAST_CYCLE
  // Verifiche automatiche (§7 della v0.3.1), solo nell'ambiente rapido e
  // solo all'avvio dal portale.
  self_check::run();
#endif

  // Impostazioni salvate. Il nome della rete si stampa, la password mai.
  settings::Settings s = settings::load();
  if (s.hasWifi()) {
    Serial.printf("Rete salvata: %s\n", s.wifiSsid.c_str());
  } else {
    Serial.println("Nessuna rete salvata");
  }
  printCalendarStatus(s);
  printPlaceStatus(s);

  // Radio accesa e password dell'hotspot (generata al primo avvio).
  wifi_portal::startRadio(s);

  // Portale con o senza rete salvata. Gli errori del display non lo fermano.
  const wifi_portal::Outcome outcome = wifi_portal::run(s);

  String ssid;
  setup_check::Outcome setup;
  if (outcome.configured) {
    ssid = outcome.ssid;
    setup = outcome.check;
  } else if (s.hasWifi()) {
    // Spegnimento per inattività o tetto con una rete salvata: si prova
    // quella, con il collegamento al calendario salvato.
    ssid = s.wifiSsid;
    const event_source::Link link = {s.calUrl.c_str(), s.calKey.c_str()};
    setup = setup_check::run(s.wifiSsid.c_str(), s.wifiPass.c_str(),
                             s.hasCalendar() ? &link : nullptr);
  } else {
    // Nessuna rete salvata: schermata 3 e nessun risveglio, come nella v0.2.
    radioOff();
    screens::showNotConfigured();
    scheduler::sleepForever();
  }

  const connectivity_check::Result& check = setup.net;

  // Da qui la cornice entra nel ciclo, anche se la prova è fallita: si
  // riprova al prossimo risveglio. Lo stato del ciclo riparte da zero,
  // deriva stimata compresa.
  cycle_state::reset();
  cycle_state::State& st = cycle_state::state();

  // NTP solo se il DNS è riuscito (§4 della v0.3.1): senza DNS non si
  // risolve nemmeno il nome del server NTP.
  time_sync::SyncResult sync;
  if (check.dnsOk()) {
    sync = time_sync::sync();
    if (sync.ok) {
      recordSync(st);
    }
  } else if (check.credentialsValid()) {
    Serial.println("NTP non tentato (DNS fallito)");
  }

  // Con rete, ora e calendario a posto si mostra subito la giornata (§7
  // della v0.6), come in un aggiornamento orario: altrimenti il primo
  // calendario si vedrebbe fino a un'ora dopo. Riferimento: l'ultima ora
  // piena. Gli eventi si richiedono con la data di oggi: quelli della prova
  // sono arrivati prima dell'ora.
  WeatherTimes times = {};
  WeatherOutcome weather;
  const bool tryDay = setup.linked && s.hasCalendar() && check.dnsOk() && sync.ok;
  if (tryDay) {
    times.known = true;
    times.nowS = time_sync::nowUs() / kUs;
    times.refS = times.nowS - times.nowS % CYCLE_TIMING.intervalS;
    event_source::EventList& list = event_source::sharedList();
    const event_source::Link link = {s.calUrl.c_str(), s.calKey.c_str()};
    char date[event_source::kDateSize];
    event_source::requestDate(times.refS, date);
    setup.events = event_source::fetch(link, date, list);
    setup.eventsTried = true;
    if (setup.events.ok) {
      setup.eventsTotal = list.total;
      setup.ignored = list.ignored;
      event_store::store(st.events, list);
      weather = updateWeather(st, s, times, true);
    }
  }
  radioOff();
  if (tryDay) {
    event_view::print(setup.events, event_source::sharedList(),
                      event_source::referenceMinute(times.refS));
  }
  if (setup.linked ? setup.events.ok : sync.ok) {
    recordUpdate(st, setup.linked ? setup.events.receivedAtUs : esp_timer_get_time());
  }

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
  if (tryDay && setup.events.ok) {
    st.lastOutcome = cycle_state::Outcome::kOk;
    st.lastOkReferenceS = times.refS;
    showDay(st, s, times.refS, summarizeWeather(st, s, times, weather));
    scheduler::sleepUntil(wakeAtUs);
  }
  screens::showResult(ssid, setup, weatherResultLine(s, outcome), timeLine, nextLine);
  scheduler::sleepUntil(wakeAtUs);
}

// Ora reale stimata del risveglio (§5.3 della v0.3.1): fino all'arrivo
// dell'ora NTP l'ora reale è l'ora interna meno l'anticipo accumulato
// secondo la deriva stimata. Serve a pianificare il prossimo sonno se l'NTP
// fallisce. Non può accorgersi di un risveglio in anticipo: timer e ora
// interna contano con lo stesso oscillatore, quindi la stima coincide con
// l'istante pianificato. L'anticipo si vede solo con l'ora NTP
// (correctIfEarly).
void estimateRealTime(cycle_state::State& st) {
  // Tempo dal risveglio sul timer esp_timer (parte da zero a ogni avvio e
  // conta con il quarzo): comprende l'attesa della seriale.
  const int64_t awakeUs = esp_timer_get_time();
  const int64_t internalNowUs = time_sync::nowUs();
  const int64_t internalWakeUs = internalNowUs - awakeUs;
  const int64_t realWakeUs = scheduler::estimateRealWakeUs(
      st.sleepStartRealUs, internalWakeUs - st.sleepStartUs, driftEstimatePct(st));
  st.internalAheadUs = internalWakeUs - realWakeUs;

  char nowText[16];
  char wakeText[16];
  char expectedText[16];
  char sleptAtText[16];
  formatTimeTenths(nowText, sizeof(nowText), internalNowUs);
  formatTimeTenths(wakeText, sizeof(wakeText), realWakeUs);
  formatTimeTenths(expectedText, sizeof(expectedText), st.expectedWakeUs);
  formatTimeTenths(sleptAtText, sizeof(sleptAtText), st.sleepStartUs);
  if (!st.everSynced) {
    Serial.printf("Risveglio %lu dal timer: ora interna %s (mai sincronizzata), "
                  "addormentata alle %s\n",
                  static_cast<unsigned long>(st.wakeCount), nowText, sleptAtText);
    return;
  }
  char refText[24] = "";
  if (st.referenceS != 0) {
    char hhmm[8];
    time_sync::formatLocal(hhmm, sizeof(hhmm), static_cast<time_t>(st.referenceS), "%H:%M");
    snprintf(refText, sizeof(refText), " per le %s", hhmm);
  }
  Serial.printf("Risveglio %lu dal timer: ora interna %s; risveglio alle %s (ora reale stimata), "
                "previsto alle %s%s (addormentata alle %s)\n",
                static_cast<unsigned long>(st.wakeCount), nowText, wakeText, expectedText, refText,
                sleptAtText);
}

// Controllo dopo la sincronizzazione (§5.4 della v0.3.1): se con l'ora vera
// la cornice sta lavorando prima dell'ora piena di riferimento, niente
// aggiornamento (niente richiesta degli eventi, niente display):
// breve sonno fino all'ora piena più il margine, con la deriva stimata
// appena aggiornata, e al risveglio ciclo completo. Al massimo
// MAX_SHORT_SLEEPS volte di seguito per la stessa ora piena, poi si
// prosegue comunque. Restituisce true se ha programmato il breve sonno: in
// quel caso il chiamante chiude la veglia e dorme fino a *wakeAtUs.
//
// nowUs è l'ora vera letta subito dopo la sincronizzazione: la stessa con
// cui si è deciso se chiedere gli eventi, così le due decisioni non possono
// contraddirsi.
bool correctIfEarly(cycle_state::State& st, int64_t nowUs, int64_t* wakeAtUs) {
  const scheduler::AfterSyncCheck c = scheduler::checkAfterSync(
      nowUs, st.referenceS, st.shortSleeps, driftEstimatePct(st), CYCLE_TIMING);
  if (!c.early) {
    return false;
  }
  char nowText[16];
  char refText[8];
  char earlyText[16];
  formatTimeTenths(nowText, sizeof(nowText), nowUs);
  time_sync::formatLocal(refText, sizeof(refText), static_cast<time_t>(st.referenceS), "%H:%M");
  time_sync::formatDecimal(earlyText, sizeof(earlyText), static_cast<double>(c.earlyUs) / 1e6, 1);
  if (!c.shortSleep) {
    // Dopo troppi brevi sonni la stima è probabilmente sbagliata: si
    // prosegue, e l'ora piena di riferimento garantisce i dati giusti
    // (§5.1).
    ++st.uncorrectedCount;
    Serial.printf("Ora vera %s: anticipo non corretto: %s s sull'ora piena delle %s "
                  "(gia' %u brevi sonni), si prosegue\n",
                  nowText, earlyText, refText, static_cast<unsigned>(st.shortSleeps));
    return false;
  }
  ++st.earlyCount;
  ++st.shortSleeps;
  Serial.printf("Ora vera %s: in anticipo di %s s sull'ora piena delle %s, breve sonno senza "
                "aggiornamento\n",
                nowText, earlyText, refText);
  *wakeAtUs = scheduler::wakeForReferenceUs(st.referenceS, CYCLE_TIMING);
  return true;
}

// Veglia dal timer (§5.3 della v0.3): niente portale, un solo tentativo,
// poi di nuovo deep sleep in ogni caso.
[[noreturn]] void runCycleWake() {
  cycle_state::State& st = cycle_state::state();
  ++st.wakeCount;

  // 1. Ora reale stimata, per pianificare il sonno se l'NTP fallisce.
  estimateRealTime(st);

  // 2. Caso anomalo: nessuna rete salvata.
  const settings::Settings s = settings::load();
  if (!s.hasWifi()) {
    Serial.println("Nessuna rete salvata: il ciclo si ferma");
    screens::showNotConfigured();
    scheduler::sleepForever();
  }

  printCalendarStatus(s);
  printPlaceStatus(s);
  const bool linked = s.hasCalendar();

  // 3. Associazione, IP e DNS. generate_204 non si usa più nel ciclo.
  const uint32_t radioStart = millis();
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  const connectivity_check::Result check = connectivity_check::run(
      s.wifiSsid.c_str(), s.wifiPass.c_str(), connectivity_check::Step::kDns);

  // 4. NTP solo se il DNS è riuscito (§4 della v0.3.1): senza DNS non si
  //    risolve il nome del server NTP.
  time_sync::SyncResult sync;
  NtpStatus ntp = NtpStatus::kNotTried;
  if (check.dnsOk()) {
    sync = time_sync::sync();
    ntp = sync.ok ? NtpStatus::kOk : NtpStatus::kError;
  } else if (check.credentialsValid()) {
    Serial.println("NTP non tentato (DNS fallito)");
    ntp = NtpStatus::kNotTriedDns;
  }

  // 5. Prima dell'ora piena di riferimento seguirà un breve sonno: niente
  //    eventi, radio spenta subito. La correzione vera è al passo 9, dopo
  //    l'aggiornamento della deriva, che qui non serve per decidere.
  const int64_t syncedNowUs = time_sync::nowUs();
  const bool willSleepAgain =
      sync.ok && scheduler::checkAfterSync(syncedNowUs, st.referenceS, st.shortSleeps,
                                           driftEstimatePct(st), CYCLE_TIMING)
                     .shortSleep;

  // 6. Eventi, anche se l'NTP è fallito. La data è quella dell'ora piena di
  //    riferimento (§5.3 della v0.4); senza riferimento la sceglie lo script.
  const int64_t referenceS = st.referenceS;
  const int16_t refMin = event_source::referenceMinute(referenceS);
  event_source::EventList& list = event_source::sharedList();
  event_source::Result events;
  EventsStatus eventsStatus = linked ? EventsStatus::kNotTried : EventsStatus::kNotLinked;
  if (linked && check.dnsOk() && !willSleepAgain) {
    char date[event_source::kDateSize];
    const bool hasDate = event_source::requestDate(referenceS, date);
    const event_source::Link link = {s.calUrl.c_str(), s.calKey.c_str()};
    events = event_source::fetch(link, hasDate ? date : nullptr, list);
    eventsStatus = EventsStatus::kTried;
    if (events.ok) {
      event_store::store(st.events, list);
    }
  }

  // 6 bis. Meteo, dopo gli eventi e comunque siano andati (§6.1 della v0.5).
  //    La connessione di Google è già chiusa: mai due sessioni TLS insieme.
  //    Se il riferimento manca ma l'ora è appena arrivata, vale il multiplo
  //    appena passato. L'ora vera è quella interna solo dopo l'NTP.
  WeatherTimes times;
  times.nowS = (sync.ok ? time_sync::nowUs() : cycle_state::realNowUs()) / kUs;
  times.known = st.everSynced || sync.ok;
  times.refS = referenceS != 0
                   ? referenceS
                   : (times.known ? times.nowS - times.nowS % CYCLE_TIMING.intervalS : 0);
  WeatherOutcome weather;
  if (willSleepAgain) {
    weather.status = s.hasPlace() ? WeatherStatus::kNotTried : WeatherStatus::kNoPlace;
  } else {
    weather = updateWeather(st, s, times, check.dnsOk());
  }

  // 7. WiFi spento prima di tutto il resto (§3 della v0.3), stampa
  //    dell'elenco compresa.
  radioOff();
  st.lastRadioMs = millis() - radioStart;
  if (eventsStatus == EventsStatus::kTried) {
    event_view::print(events, list, refMin);
  }
  weather_summary::DayTexts weatherTexts = {};
  if (!willSleepAgain) {
    weatherTexts = summarizeWeather(st, s, times, weather);
  }
  char weatherText[48];
  formatWeather(weatherText, sizeof(weatherText), weather.status, weather.result,
                weatherTexts.available);
  char eventsText[64];
  formatEvents(eventsText, sizeof(eventsText), eventsStatus, events, events.ok ? list.total : 0);

  // 8. Ritardo sull'ora, deriva e deriva stimata, solo con l'ora appena
  //    ricevuta. Si misurano solo se l'ora era già stata sincronizzata:
  //    altrimenti l'ora interna partiva dal 1970 e lo scarto non direbbe
  //    nulla sul timer.
  bool delayMeasured = false;
  int64_t delayUs = 0;
  if (sync.ok) {
    if (st.everSynced) {
      delayMeasured = measureDelay(st, &delayUs);
      float driftPct = 0.0f;
      if (measureDrift(st, sync, &driftPct)) {
        updateDriftEstimate(st, driftPct);
      }
    } else {
      Serial.println("Deriva: non misurabile (ora mai sincronizzata prima)");
    }
    recordSync(st);
  }

  // Misure di questa veglia nelle statistiche, anche se poi segue un breve
  // sonno: la radio è stata accesa comunque.
  cycle_state::addCheckTimes(check);
  if (sync.ok) {
    st.stats.ntpMs.add(sync.durationMs);
  }
  cycle_state::addEventTimes(events);
  st.stats.radioMs.add(st.lastRadioMs);
  if (weather.result.ok) {
    st.stats.weatherMs.add(weather.result.totalMs);
  }
  if (!willSleepAgain) {
    (weather.status == WeatherStatus::kTried ? st.stats.radioWeatherMs : st.stats.radioPlainMs)
        .add(st.lastRadioMs);
  }

  // Con il calendario collegato contano gli eventi, anche senza NTP; senza
  // calendario conta l'ora, come nella v0.3 (§5.3 della v0.4).
  cycle_state::Outcome outcome = cycle_state::outcomeFromCheck(check);
  if (outcome == cycle_state::Outcome::kOk) {
    if (eventsStatus == EventsStatus::kTried && !events.ok) {
      outcome = cycle_state::Outcome::kEvents;
    } else if (!linked && !sync.ok) {
      outcome = cycle_state::Outcome::kNoTime;
    }
  }

  // 9. Controllo dopo la sincronizzazione: prima dell'ora piena di
  //    riferimento si torna a dormire senza aggiornare (§5.4 della v0.3.1).
  int64_t wakeAtUs = 0;
  if (sync.ok && correctIfEarly(st, syncedNowUs, &wakeAtUs)) {
    printWakeSummary(st, outcome, sync, ntp, eventsText, weatherText, delayMeasured, delayUs, wakeAtUs);
    if (st.wakeCount % STATS_BLOCK_EVERY_WAKES == 0) {
      cycle_state::printStats();
    }
    scheduler::sleepUntil(wakeAtUs);
  }

  // 10. Stato e riga riassuntiva.
  st.lastOutcome = outcome;
  st.lastEventError = events.error;
  st.lastEventHttpStatus = events.httpStatus;
  if (outcome == cycle_state::Outcome::kOk) {
    st.lastOkReferenceS = referenceS;
    recordUpdate(st, linked ? events.receivedAtUs : esp_timer_get_time());
  } else {
    ++st.failedCount;
    if (linked) {
      printStoredEvents(st, times.refS);
    }
  }

  wakeAtUs = planNextWakeUs(st);
  printWakeSummary(st, outcome, sync, ntp, eventsText, weatherText, delayMeasured, delayUs, wakeAtUs);
  if (st.wakeCount % STATS_BLOCK_EVERY_WAKES == 0) {
    cycle_state::printStats();
  }

  // 11. Schermata della giornata. Un errore del display non ferma il ciclo.
  showDay(st, s, times.refS, weatherTexts);

  // 12. Deep sleep fino al prossimo risveglio, calcolato prima del
  //     refresh: il sonno si accorcia della durata del refresh.
  scheduler::sleepUntil(wakeAtUs);
}

#endif  // ALMANACCO_SERVICE_MODE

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

#if defined(ALMANACCO_CLEAR_SCREEN)
  Serial.println("Modalita' pulizia schermo: il display verra' riportato a bianco");
  screens::showBlank();
  scheduler::sleepForever();
#elif defined(ALMANACCO_CENTER_SCREEN)
  Serial.println("Modalita' centramento: cinque cornici di prova");
  screens::showCenterTarget();
  scheduler::sleepForever();
#elif defined(ALMANACCO_DEMO_SCREEN)
  runDemo();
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
