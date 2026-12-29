// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "self_check.h"

#ifdef ALMANACCO_FAST_CYCLE

#include <Arduino.h>

#include <string.h>
#include <time.h>

#include "board_pins.h"
#include "ntp_client.h"
#include "scheduler.h"
#include "self_check_day.h"
#include "self_check_events.h"
#include "self_check_weather.h"
#include "time_sync.h"

namespace self_check {

namespace {

// Gli istanti sono scritti in secondi UTC dal 1/1/1970, calcolati fuori dal
// firmware (comando `date -u` del computer). Ogni caso controlla anche che
// l'istante corrisponda all'ora locale della tabella della specifica: un
// errore di trascrizione darebbe ERRORE, non un falso OK.
constexpr const char* kLocalFormat = "%d/%m/%Y %H:%M:%S %Z";

constexpr int64_t kUs = 1000000LL;

struct TzCase {
  int64_t utcS;
  const char* expectedLocal;
};

// §5.4.1 della v0.3, ora legale: istanti a cavallo dei cambi d'ora del 2027.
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
  const char* expectedWake;  // prossimo risveglio atteso (ora piena + margine), in ora locale
  int64_t expectedSleepUs;   // sonno reale atteso
};

constexpr SleepCase kSleepCases[] = {
    // §7 della v0.3.1, costanti dell'ambiente normale (60 min, tolleranza
    // 5 min, minimo 60 s, margine 30 s), deriva stimata 0.
    {"orario", &HOURLY_TIMING, 1797228040 * kUs, "14/12/2026 07:00:40 CET",
     "14/12/2026 08:00:30 CET", 3590 * kUs},
    {"orario, tolleranza", &HOURLY_TIMING, 1797227850 * kUs, "14/12/2026 06:57:30 CET",
     "14/12/2026 08:00:30 CET", 3780 * kUs},
    {"orario", &HOURLY_TIMING, 1797227640 * kUs, "14/12/2026 06:54:00 CET",
     "14/12/2026 07:00:30 CET", 390 * kUs},
    {"orario, tolleranza", &HOURLY_TIMING, 1797289170 * kUs, "14/12/2026 23:59:30 CET",
     "15/12/2026 01:00:30 CET", 3660 * kUs},
    {"orario, ora legale", &HOURLY_TIMING, 1806193800 * kUs, "28/03/2027 01:30:00 CET",
     "28/03/2027 03:00:30 CEST", 1830 * kUs},
    {"orario, ora solare", &HOURLY_TIMING, 1824942600 * kUs, "31/10/2027 02:30:00 CEST",
     "31/10/2027 02:00:30 CET", 1830 * kUs},
    // Casi aggiunti: veglia esattamente all'ora piena, mezzo secondo prima,
    // e veglia puntuale al margine.
    {"orario, ora piena", &HOURLY_TIMING, 1797231600 * kUs, "14/12/2026 08:00:00 CET",
     "14/12/2026 09:00:30 CET", 3630 * kUs},
    {"orario, tolleranza", &HOURLY_TIMING, 1797231599 * kUs + 500000, "14/12/2026 07:59:59 CET",
     "14/12/2026 09:00:30 CET", 3630 * kUs + 500000},
    {"orario, al margine", &HOURLY_TIMING, 1797228030 * kUs, "14/12/2026 07:00:30 CET",
     "14/12/2026 08:00:30 CET", 3600 * kUs},
    // Casi aggiunti: costanti della prova rapida (2 min, tolleranza 10 s,
    // minimo 20 s, margine 2 s).
    {"rapido", &FAST_TIMING, 1797238923 * kUs, "14/12/2026 10:02:03 CET",
     "14/12/2026 10:04:02 CET", 119 * kUs},
    {"rapido, tolleranza", &FAST_TIMING, 1797238915 * kUs, "14/12/2026 10:01:55 CET",
     "14/12/2026 10:04:02 CET", 127 * kUs},
    {"rapido, sonno minimo", &FAST_TIMING, 1797238905 * kUs, "14/12/2026 10:01:45 CET",
     "14/12/2026 10:04:02 CET", 137 * kUs},
};

int g_ok = 0;
int g_errors = 0;

const char* verdict(bool pass) {
  pass ? ++g_ok : ++g_errors;
  return pass ? "OK" : "ERRORE";
}

bool near(double value, double expected, double tolerance) {
  const double diff = value - expected;
  return diff <= tolerance && diff >= -tolerance;
}

// Ora locale con i decimi, arrotondata: "06:59:44,8".
void formatLocalTenths(char* out, size_t size, int64_t us) {
  const int64_t rounded = (us + 50000) / 100000 * 100000;
  char hms[12];
  time_sync::formatLocal(hms, sizeof(hms), static_cast<time_t>(rounded / kUs), "%H:%M:%S");
  snprintf(out, size, "%s,%d", hms, static_cast<int>((rounded % kUs) / 100000));
}

void runTzCases() {
  for (const TzCase& c : kTzCases) {
    char local[40];
    time_sync::formatLocal(local, sizeof(local), static_cast<time_t>(c.utcS), kLocalFormat);
    const bool pass = strcmp(local, c.expectedLocal) == 0;
    Serial.printf("Verifica ora legale: UTC %lld -> %s, atteso %s: %s\n",
                  static_cast<long long>(c.utcS), local, c.expectedLocal, verdict(pass));
  }
}

void runSleepCases() {
  for (const SleepCase& c : kSleepCases) {
    char nowLocal[40];
    time_sync::formatLocal(nowLocal, sizeof(nowLocal), static_cast<time_t>(c.nowUs / kUs),
                           kLocalFormat);
    const int64_t refS = scheduler::nextReferenceS(c.nowUs, *c.timing);
    const int64_t wakeUs = scheduler::wakeForReferenceUs(refS, *c.timing);
    const int64_t sleepUs = wakeUs - c.nowUs;
    char wakeLocal[40];
    time_sync::formatLocal(wakeLocal, sizeof(wakeLocal), static_cast<time_t>(wakeUs / kUs),
                           kLocalFormat);
    char sleepText[16];
    char expectedSleepText[16];
    time_sync::formatDecimal(sleepText, sizeof(sleepText), sleepUs / 1e6, 1);
    time_sync::formatDecimal(expectedSleepText, sizeof(expectedSleepText),
                             c.expectedSleepUs / 1e6, 1);
    const bool pass = strcmp(nowLocal, c.nowLocal) == 0 && strcmp(wakeLocal, c.expectedWake) == 0 &&
                      sleepUs == c.expectedSleepUs;
    Serial.printf("Verifica sonno (%s): veglia %s -> risveglio %s, sonno %s s; atteso %s, %s s: %s\n",
                  c.name, nowLocal, wakeLocal, sleepText, c.expectedWake, expectedSleepText,
                  verdict(pass));
  }
}

// §7 della v0.3.1: durata programmata con la deriva stimata.
void runProgrammedCases() {
  struct Case {
    int64_t realUs;
    double driftPct;
    double expectedS;
  };
  static constexpr Case kCases[] = {
      {3599 * kUs, 1.3, 3645.8},
      {70 * kUs, 1.3, 70.9},
      {120 * kUs, 0.0, 120.0},  // aggiunto: deriva 0, nessuna correzione
  };
  for (const Case& c : kCases) {
    const double programmedS = scheduler::programmedSleepUs(c.realUs, c.driftPct) / 1e6;
    char real[16];
    char drift[16];
    char got[16];
    char expected[16];
    time_sync::formatDecimal(real, sizeof(real), c.realUs / 1e6, 0);
    time_sync::formatDecimal(drift, sizeof(drift), c.driftPct, 1, true);
    time_sync::formatDecimal(got, sizeof(got), programmedS, 2);
    time_sync::formatDecimal(expected, sizeof(expected), c.expectedS, 1);
    Serial.printf("Verifica durata programmata: %s s reali, deriva %s %% -> %s s; atteso %s s "
                  "(+-0,1): %s\n",
                  real, drift, got, expected, verdict(near(programmedS, c.expectedS, 0.1)));
  }
}

// §7 della v0.3.1: media mobile della deriva stimata.
void runDriftCases() {
  struct Case {
    const char* name;
    bool hasEstimate;
    float estimatePct;
    float measuredPct;
    bool expectedAnomalous;
    float expectedPct;
  };
  static constexpr Case kCases[] = {
      {"media mobile", true, 1.00f, 2.00f, false, 1.30f},
      {"misura anomala", true, 1.30f, 7.00f, true, 1.30f},
      {"prima misura", false, 0.0f, 1.19f, false, 1.19f},        // aggiunto
      {"misura anomala negativa", true, 1.30f, -6.00f, true, 1.30f},  // aggiunto
  };
  for (const Case& c : kCases) {
    const scheduler::DriftUpdate u =
        scheduler::updateDriftEstimate(c.hasEstimate, c.estimatePct, c.measuredPct);
    char before[16];
    char measured[16];
    char got[16];
    char expected[16];
    if (c.hasEstimate) {
      char value[12];
      time_sync::formatDecimal(value, sizeof(value), c.estimatePct, 2, true);
      snprintf(before, sizeof(before), "%s %%", value);
    } else {
      snprintf(before, sizeof(before), "nessuna");
    }
    time_sync::formatDecimal(measured, sizeof(measured), c.measuredPct, 2, true);
    time_sync::formatDecimal(got, sizeof(got), u.estimatePct, 2, true);
    time_sync::formatDecimal(expected, sizeof(expected), c.expectedPct, 2, true);
    const bool pass =
        u.anomalous == c.expectedAnomalous && near(u.estimatePct, c.expectedPct, 0.005);
    Serial.printf("Verifica deriva stimata (%s): stima %s, misura %s %% -> %s %%%s; atteso %s %%%s: "
                  "%s\n",
                  c.name, before, measured, got, u.anomalous ? " (anomala)" : "", expected,
                  c.expectedAnomalous ? " (anomala)" : "", verdict(pass));
  }
}

// §7 della v0.3.1: stima dell'ora reale del risveglio, con le costanti
// dell'ambiente normale. Inizio del sonno 14/12/2026 06:00:31 CET reale.
constexpr int64_t kSleepStartUs = 1797224431 * kUs;  // 2026-12-14 05:00:31 UTC
constexpr int64_t kReferenceS = 1797228000;           // 2026-12-14 06:00:00 UTC = 07:00 CET

void runEstimateCases() {
  struct Case {
    int64_t measuredUs;
    const char* expectedWake;  // ora reale stimata del risveglio, ora locale con i decimi
  };
  static constexpr Case kCases[] = {
      {3600 * kUs, "06:59:44,8"},
      {3650 * kUs, "07:00:34,2"},
  };
  for (const Case& c : kCases) {
    const int64_t wakeUs = scheduler::estimateRealWakeUs(kSleepStartUs, c.measuredUs, 1.3);
    char wake[16];
    formatLocalTenths(wake, sizeof(wake), wakeUs);
    char measured[16];
    time_sync::formatDecimal(measured, sizeof(measured), c.measuredUs / 1e6, 1);
    Serial.printf("Verifica ora reale stimata: inizio sonno 06:00:31, %s s misurati, deriva +1,3 %% "
                  "-> %s; atteso %s: %s\n",
                  measured, wake, c.expectedWake, verdict(strcmp(wake, c.expectedWake) == 0));
  }
}

// §7 della v0.3.1: controllo dopo l'NTP, deriva stimata +1,3 %, riferimento
// 07:00, margine 30 s.
void runAfterSyncCases() {
  struct Case {
    const char* name;
    int64_t nowUs;  // ora vera dopo la sincronizzazione
    int64_t referenceS;
    uint8_t shortSleeps;
    bool expectedEarly;
    bool expectedShortSleep;
    double expectedEarlyS;
    double expectedShortRealS;
    double expectedShortProgrammedS;
  };
  static constexpr Case kCases[] = {
      {"06:59:44,8", 1797227984 * kUs + 800000, kReferenceS, 0, true, true, 15.2, 45.2, 45.8},
      {"07:00:04,0", 1797228004 * kUs, kReferenceS, 0, false, false, 0.0, 0.0, 0.0},
      {"06:59:44,8, gia' 2 brevi sonni", 1797227984 * kUs + 800000, kReferenceS, 2, true, false,
       15.2, 0.0, 0.0},
      // Aggiunto: sonno non allineato (ora mai sincronizzata), nessun controllo.
      {"06:59:44,8, senza riferimento", 1797227984 * kUs + 800000, 0, 0, false, false, 0.0, 0.0,
       0.0},
  };
  for (const Case& c : kCases) {
    const scheduler::AfterSyncCheck a =
        scheduler::checkAfterSync(c.nowUs, c.referenceS, c.shortSleeps, 1.3, HOURLY_TIMING);
    bool pass = a.early == c.expectedEarly && a.shortSleep == c.expectedShortSleep;
    if (c.expectedEarly) {
      pass = pass && near(a.earlyUs / 1e6, c.expectedEarlyS, 0.05);
    }
    char result[128];
    if (a.shortSleep) {
      pass = pass && near(a.shortSleepRealUs / 1e6, c.expectedShortRealS, 0.1) &&
             near(a.shortSleepProgrammedUs / 1e6, c.expectedShortProgrammedS, 0.1);
      char early[16];
      char real[16];
      char programmed[16];
      time_sync::formatDecimal(early, sizeof(early), a.earlyUs / 1e6, 1);
      time_sync::formatDecimal(real, sizeof(real), a.shortSleepRealUs / 1e6, 2);
      time_sync::formatDecimal(programmed, sizeof(programmed), a.shortSleepProgrammedUs / 1e6, 2);
      snprintf(result, sizeof(result), "anticipo %s s, breve sonno di %s s reali, %s s programmati",
               early, real, programmed);
    } else if (a.early) {
      char early[16];
      time_sync::formatDecimal(early, sizeof(early), a.earlyUs / 1e6, 1);
      snprintf(result, sizeof(result), "anticipo non corretto %s s, si prosegue", early);
    } else {
      snprintf(result, sizeof(result), "si prosegue");
    }
    const char* expected = c.expectedShortSleep
                               ? "anticipo 15,2 s, breve sonno di 45,2 s e 45,8 s (+-0,1)"
                               : (c.expectedEarly ? "anticipo non corretto 15,2 s, si prosegue"
                                                  : "si prosegue");
    Serial.printf("Verifica dopo l'NTP (%s): %s; atteso %s: %s\n", c.name, result, expected,
                  verdict(pass));
  }
}

// Pacchetto di risposta NTP costruito a mano (RFC 5905, §7.3).
struct PacketSpec {
  uint8_t leap;
  uint8_t version;
  uint8_t mode;
  uint8_t stratum;
  const char* referenceId;  // quattro byte, per il codice kiss-o'-death
  ntp_client::Timestamp origin;
  ntp_client::Timestamp transmit;
};

void putBe32(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v >> 24);
  p[1] = static_cast<uint8_t>(v >> 16);
  p[2] = static_cast<uint8_t>(v >> 8);
  p[3] = static_cast<uint8_t>(v);
}

void buildReply(uint8_t* p, const PacketSpec& s) {
  memset(p, 0, ntp_client::kPacketSize);
  p[0] = static_cast<uint8_t>((s.leap << 6) | (s.version << 3) | s.mode);
  p[1] = s.stratum;
  memcpy(p + 12, s.referenceId, 4);
  putBe32(p + 24, s.origin.seconds);
  putBe32(p + 28, s.origin.fraction);
  putBe32(p + 40, s.transmit.seconds);
  putBe32(p + 44, s.transmit.fraction);
}

void runNtpCases() {
  using ntp_client::Timestamp;
  using ntp_client::Verdict;
  // Timestamp di trasmissione della nostra richiesta (valore arbitrario) e
  // ora del server: 0xEECA344E = 4006229070 s dal 1900 = 1797240270 s dal
  // 1970 = 14/12/2026 10:24:30 CET; frazione 0x80000000 = mezzo secondo.
  constexpr Timestamp kSent = {0xEECA3440UL, 0x12345678UL};
  constexpr Timestamp kOther = {0xEECA3440UL, 0x12345679UL};
  constexpr Timestamp kServer = {0xEECA344EUL, 0x80000000UL};
  constexpr Timestamp kZero = {0, 0};
  constexpr int64_t kServerUnixUs = 1797240270 * kUs + 500000;

  struct Case {
    const char* name;
    PacketSpec packet;
    size_t len;
    Verdict expected;
    const char* expectedKiss;
  };
  static const Case kCases[] = {
      {"valido, strato 2", {0, 4, 4, 2, "\xC0\xA8\x01\x01", kSent, kServer}, 48, Verdict::kOk, ""},
      {"kiss-o'-death RATE", {3, 4, 4, 0, "RATE", kSent, kZero}, 48, Verdict::kKissOfDeath, "RATE"},
      {"origine diversa", {0, 4, 4, 2, "GPS ", kOther, kServer}, 48, Verdict::kOriginMismatch, ""},
      {"non sincronizzato", {3, 4, 4, 2, "GPS ", kSent, kServer}, 48, Verdict::kUnsynchronized, ""},
      // Casi aggiunti.
      {"valido, versione 3, strato 1", {0, 3, 4, 1, "GPS ", kSent, kServer}, 48, Verdict::kOk, ""},
      {"kiss-o'-death non stampabile", {3, 4, 4, 0, "\x01\x02\x03\x04", kSent, kZero}, 48,
       Verdict::kKissOfDeath, ""},
      {"strato 16", {0, 4, 4, 16, "GPS ", kSent, kServer}, 48, Verdict::kBadStratum, ""},
      {"47 byte", {0, 4, 4, 2, "GPS ", kSent, kServer}, 47, Verdict::kTooShort, ""},
      {"modalita' client", {0, 4, 3, 2, "GPS ", kSent, kServer}, 48, Verdict::kNotServer, ""},
      {"versione 2", {0, 2, 4, 2, "GPS ", kSent, kServer}, 48, Verdict::kBadVersion, ""},
      {"trasmissione a zero", {0, 4, 4, 2, "GPS ", kSent, kZero}, 48, Verdict::kZeroTransmit, ""},
  };
  for (const Case& c : kCases) {
    uint8_t packet[ntp_client::kPacketSize];
    buildReply(packet, c.packet);
    const ntp_client::Reply r = ntp_client::parseReply(packet, c.len, kSent);
    bool pass = r.verdict == c.expected && strcmp(r.kissCode, c.expectedKiss) == 0;
    char detail[64] = "";
    if (r.verdict == Verdict::kOk) {
      const int64_t unixUs = ntp_client::toUnixUs(r.transmit);
      pass = pass && unixUs == kServerUnixUs;
      char local[40];
      time_sync::formatLocal(local, sizeof(local), static_cast<time_t>(unixUs / kUs),
                             "%d/%m/%Y %H:%M:%S");
      snprintf(detail, sizeof(detail), ", ora %s,%d", local, static_cast<int>((unixUs % kUs) / 100000));
    } else if (r.verdict == Verdict::kKissOfDeath) {
      snprintf(detail, sizeof(detail), ", codice \"%s\"", r.kissCode);
    }
    Serial.printf("Verifica pacchetto NTP (%s): %s%s: %s\n", c.name,
                  ntp_client::verdictText(r.verdict), detail, verdict(pass));
  }

  // Richiesta: primo byte 0x23 (salto 0, versione 4, modalità client) e
  // timestamp di trasmissione nei byte 40-47.
  uint8_t request[ntp_client::kPacketSize];
  ntp_client::buildRequest(request, kSent);
  bool zeros = true;
  for (size_t i = 1; i < 40; ++i) {
    zeros = zeros && request[i] == 0;
  }
  const bool requestPass = request[0] == 0x23 && zeros && request[40] == 0xEE &&
                           request[43] == 0x40 && request[44] == 0x12 && request[47] == 0x78;
  Serial.printf("Verifica richiesta NTP: primo byte 0x%02X, atteso 0x23, timestamp in coda: %s\n",
                request[0], verdict(requestPass));

  // Ere (§3.3): conversioni nei due sensi, prima e dopo il 7/2/2036.
  struct EraCase {
    const char* name;
    Timestamp ntp;
    int64_t unixUs;
    const char* expectedLocal;
  };
  static constexpr EraCase kEraCases[] = {
      {"era 0", kServer, kServerUnixUs, "14/12/2026 10:24:30 CET"},
      // 2^32 - 2208988800 = 2085978496 = 7/2/2036 06:28:16 UTC, più 100 s.
      {"era 1, dopo il 7/2/2036", {100, 0}, 2085978596 * kUs, "07/02/2036 07:29:56 CET"},
      {"era 1, inizio", {0, 0}, 2085978496 * kUs, "07/02/2036 07:28:16 CET"},
  };
  for (const EraCase& c : kEraCases) {
    const int64_t unixUs = ntp_client::toUnixUs(c.ntp);
    const Timestamp back = ntp_client::fromUnixUs(c.unixUs);
    char local[40];
    time_sync::formatLocal(local, sizeof(local), static_cast<time_t>(unixUs / kUs), kLocalFormat);
    const bool pass = unixUs == c.unixUs && back == c.ntp && strcmp(local, c.expectedLocal) == 0;
    Serial.printf("Verifica timestamp NTP (%s): 0x%08lX -> %s, atteso %s: %s\n", c.name,
                  static_cast<unsigned long>(c.ntp.seconds), local, c.expectedLocal, verdict(pass));
  }
}

}  // namespace

int run() {
  g_ok = 0;
  g_errors = 0;
  Serial.println("Verifiche automatiche (par. 7 della specifica v0.3.1, par. 8.1 della v0.4, par. 9 della v0.5, par. 10 della v0.6)");
  runTzCases();
  runSleepCases();
  runProgrammedCases();
  runDriftCases();
  runEstimateCases();
  runAfterSyncCases();
  runNtpCases();
  runEventCases(&g_ok, &g_errors);
  runWeatherCases(&g_ok, &g_errors);
  runDayCases(&g_ok, &g_errors);
  Serial.printf("Verifiche: %d OK, %d ERRORE\n", g_ok, g_errors);
  return g_errors;
}

}  // namespace self_check

#endif  // ALMANACCO_FAST_CYCLE
