// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "cycle_state.h"

#include <Arduino.h>
#include <esp_attr.h>

#include <string.h>

#include "time_sync.h"

namespace cycle_state {

namespace {

// Marcatore di validità: la memoria RTC dopo l'accensione è azzerata, ma un
// valore scelto a caso distingue anche uno stato lasciato da un firmware
// diverso. Va cambiato se cambia la struttura State.
constexpr uint32_t kValidMarker = 0xA1A0C031;

// RTC_DATA_ATTR mette la variabile nella memoria RTC lenta: il suo valore
// iniziale (tutto zero) viene scritto solo agli avvii che non sono un
// risveglio dal deep sleep, quindi al risveglio ritroviamo i dati lasciati
// prima di dormire.
RTC_DATA_ATTR State g_state;

using connectivity_check::Error;
using connectivity_check::Result;
using connectivity_check::Step;

void printStatLine(const char* name, const Stat& s, const char* unit, int decimals,
                   bool withSign) {
  if (s.count == 0) {
    Serial.printf("  %-14s nessuna misura\n", name);
    return;
  }
  char minText[16];
  char meanText[16];
  char maxText[16];
  time_sync::formatDecimal(minText, sizeof(minText), s.min, decimals, withSign);
  time_sync::formatDecimal(meanText, sizeof(meanText), s.mean(), decimals, withSign);
  time_sync::formatDecimal(maxText, sizeof(maxText), s.max, decimals, withSign);
  Serial.printf("  %-14s %3lu misure, min %s, media %s, max %s %s\n", name,
                static_cast<unsigned long>(s.count), minText, meanText, maxText, unit);
}

}  // namespace

void Stat::add(float value) {
  if (count == 0 || value < min) {
    min = value;
  }
  if (count == 0 || value > max) {
    max = value;
  }
  sum += value;
  ++count;
}

State& state() {
  return g_state;
}

bool isValid() {
  return g_state.marker == kValidMarker;
}

void reset() {
  memset(&g_state, 0, sizeof(g_state));
  g_state.marker = kValidMarker;
}

int64_t realNowUs() {
  return time_sync::nowUs() - g_state.internalAheadUs;
}

Outcome outcomeFromCheck(const Result& check) {
  if (check.ok) {
    return Outcome::kOk;
  }
  switch (check.error) {
    case Error::kNetworkNotFound: return Outcome::kNetworkNotFound;
    case Error::kWrongPassword: return Outcome::kWrongPassword;
    case Error::kAssociationTimeout: return Outcome::kNoRouterAnswer;
    case Error::kAssociationOther: return Outcome::kAssociationOther;
    case Error::kNoIpAddress: return Outcome::kNoIpAddress;
    case Error::kDnsFailed: return Outcome::kDns;
    case Error::kTlsFailed:
    case Error::kUnexpectedStatus: return Outcome::kHttps;
    case Error::kNone: break;
  }
  return Outcome::kNone;
}

const char* outcomeText(Outcome outcome) {
  switch (outcome) {
    case Outcome::kNone: return "nessun tentativo";
    case Outcome::kOk: return "OK";
    case Outcome::kNetworkNotFound: return "rete non trovata";
    case Outcome::kWrongPassword: return "password errata";
    case Outcome::kNoRouterAnswer: return "nessuna risposta dal router";
    case Outcome::kAssociationOther: return "associazione rifiutata";
    case Outcome::kNoIpAddress: return "nessun indirizzo IP";
    case Outcome::kDns: return "DNS";
    case Outcome::kHttps: return "HTTPS";
    case Outcome::kNoTime: return "ora non ricevuta";
  }
  return "?";
}

void addCheckTimes(const Result& check) {
  // Solo i passi riusciti: un passo fallito dura quanto il suo timeout e
  // falserebbe minimo, media e massimo.
  const Step failed = check.failedStep;
  const bool ok = check.ok;
  if (ok || failed > Step::kAssociation) {
    g_state.stats.assocMs.add(check.assocMs);
  }
  if (ok || failed > Step::kIpAddress) {
    g_state.stats.ipMs.add(check.ipMs);
  }
  if (ok || failed > Step::kDns) {
    g_state.stats.dnsMs.add(check.dnsMs);
  }
  if (ok) {
    g_state.stats.httpsMs.add(check.httpsMs);
  }
}

void printStats() {
  const Stats& s = g_state.stats;
  Serial.printf("--- Statistiche dopo %lu risvegli (%lu falliti, %lu anticipati) ---\n",
                static_cast<unsigned long>(g_state.wakeCount),
                static_cast<unsigned long>(g_state.failedCount),
                static_cast<unsigned long>(g_state.earlyCount));
  printStatLine("Associazione", s.assocMs, "ms", 0, false);
  printStatLine("Indirizzo IP", s.ipMs, "ms", 0, false);
  printStatLine("DNS", s.dnsMs, "ms", 0, false);
  printStatLine("HTTPS", s.httpsMs, "ms", 0, false);
  printStatLine("NTP", s.ntpMs, "ms", 0, false);
  printStatLine("Radio accesa", s.radioMs, "ms", 0, false);
  printStatLine("Deriva", s.driftPct, "%", 2, true);
  printStatLine("Ritardo ora", s.delayS, "s", 1, true);
  Serial.printf("  Anticipi corretti con un breve sonno dopo l'NTP: %lu, anticipi non corretti: %lu\n",
                static_cast<unsigned long>(g_state.earlyCount),
                static_cast<unsigned long>(g_state.uncorrectedCount));
  if (g_state.driftEstimateValid) {
    char drift[16];
    time_sync::formatDecimal(drift, sizeof(drift), g_state.driftEstimatePct, 2, true);
    Serial.printf("  Deriva stimata: %s %%\n", drift);
  } else {
    Serial.println("  Deriva stimata: non ancora misurata (nessuna correzione)");
  }
  Serial.println("--- Fine statistiche ---");
}

}  // namespace cycle_state
