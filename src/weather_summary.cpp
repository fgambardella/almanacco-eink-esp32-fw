// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "weather_summary.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace weather_summary {

using weather_source::Day;
using weather_source::Forecast;
using weather_source::kMissing;
using weather_source::kMissingTemp;
using weather_source::Point;
using weather_source::Visibility;

namespace {

constexpr int64_t kHourS = 3600;

// Che cosa dice una sola ora, categoria per categoria.
struct Hour {
  bool valid;
  bool hasSky;
  Sky sky;
  uint8_t intensity;
  bool hasSnow;
  Snow snow;
  bool hasFog;
  Fog fog;
};

void setSky(Hour& h, Sky level, uint8_t intensity = 0) {
  h.hasSky = true;
  h.sky = level;
  h.intensity = intensity;
}

void setSnow(Hour& h, Snow level) {
  h.hasSnow = true;
  h.snow = level;
}

void setFog(Hour& h, Fog level) {
  h.hasFog = true;
  h.fog = level;
}

// Tabelle del §7.2.
Hour classify(const Point& p) {
  Hour h = {};
  h.valid = p.code != kMissing;
  switch (p.code) {
    case 0:
    case 1: setSky(h, Sky::kClear); break;
    case 2: setSky(h, Sky::kPartlyCloudy); break;
    case 3: setSky(h, Sky::kOvercast); break;
    case 51: setSky(h, Sky::kDrizzle, 0); break;
    case 53: setSky(h, Sky::kDrizzle, 1); break;
    case 55: setSky(h, Sky::kDrizzle, 2); break;
    case 61:
    case 80: setSky(h, Sky::kRain, 0); break;
    case 63:
    case 81: setSky(h, Sky::kRain, 1); break;
    case 65:
    case 82: setSky(h, Sky::kRain, 2); break;
    case 56:
    case 66: setSky(h, Sky::kFreezingRain, 0); break;
    case 57:
    case 67: setSky(h, Sky::kFreezingRain, 1); break;
    case 95: setSky(h, Sky::kThunderstorm, 0); break;
    case 96: setSky(h, Sky::kThunderstorm, 1); break;
    case 97: setSky(h, Sky::kThunderstorm, 2); break;
    case 99: setSky(h, Sky::kThunderstorm, 3); break;
    case 71:
    case 77:
    case 85: setSnow(h, Snow::kLight); break;
    case 73: setSnow(h, Snow::kModerate); break;
    case 75:
    case 86: setSnow(h, Snow::kHeavy); break;
    default: break;
  }

  // Codice e visibilità non sempre concordano: basta uno dei due. Una
  // visibilità bassa con pioggia o neve invece non è nebbia.
  const bool fogCode = p.code == 45 || p.code == 48;
  if (fogCode || p.code <= 3) {
    switch (p.visibility) {
      case Visibility::kVeryDense: setFog(h, Fog::kVeryDense); break;
      case Visibility::kDense: setFog(h, Fog::kDense); break;
      case Visibility::kFog: setFog(h, Fog::kThin); break;
      case Visibility::kMist:
        if (fogCode) setFog(h, Fog::kMist);
        break;
      case Visibility::kGood:
      case Visibility::kMissing:
        // La visibilità manca o contraddice il codice: "nebbia" e basta.
        if (fogCode) setFog(h, Fog::kFog);
        break;
    }
  }
  return h;
}

// Aggiorna la condizione peggiore con un'ora. A parità resta la prima.
void keepWorst(Worst& w, uint8_t level, uint8_t intensity, uint8_t hour) {
  if (!w.present || level > w.level || (level == w.level && intensity > w.intensity)) {
    // Un livello diverso da quello delle ore precedenti: non è più uguale.
    if (w.present && level != w.level) {
      w.untilEvening = false;
    }
    w.present = true;
    w.level = level;
    w.intensity = intensity;
    w.hour = hour;
  } else if (level != w.level) {
    w.untilEvening = false;
  }
}

int localHour(int64_t t) {
  const time_t when = static_cast<time_t>(t);
  struct tm local;
  localtime_r(&when, &local);
  return local.tm_hour;
}

const char* skyName(uint8_t level) {
  switch (static_cast<Sky>(level)) {
    case Sky::kClear: return "sereno";
    case Sky::kPartlyCloudy: return "poco nuvoloso";
    case Sky::kOvercast: return "coperto";
    case Sky::kDrizzle: return "pioviggine";
    case Sky::kRain: return "pioggia";
    case Sky::kFreezingRain: return "pioggia gelata";
    case Sky::kThunderstorm: return "temporale";
  }
  return "?";
}

const char* snowName(uint8_t level) {
  switch (static_cast<Snow>(level)) {
    case Snow::kLight: return "neve debole";
    case Snow::kModerate: return "neve moderata";
    case Snow::kHeavy: return "neve forte";
  }
  return "?";
}

const char* fogName(uint8_t level) {
  switch (static_cast<Fog>(level)) {
    case Fog::kMist: return "foschia";
    case Fog::kFog: return "nebbia";
    case Fog::kThin: return "nebbia rada";
    case Fog::kDense: return "nebbia fitta";
    case Fog::kVeryDense: return "nebbia molto fitta";
  }
  return "?";
}

// Icona di ogni livello del cielo (§4.3 della v0.6).
fonts::Icon skyIcon(uint8_t level) {
  switch (static_cast<Sky>(level)) {
    case Sky::kClear: return fonts::Icon::kDaySunny;
    case Sky::kPartlyCloudy: return fonts::Icon::kDayCloudy;
    case Sky::kOvercast: return fonts::Icon::kCloudy;
    case Sky::kDrizzle: return fonts::Icon::kSprinkle;
    case Sky::kRain: return fonts::Icon::kRain;
    case Sky::kFreezingRain: return fonts::Icon::kSleet;
    case Sky::kThunderstorm: return fonts::Icon::kThunderstorm;
  }
  return fonts::Icon::kCloudy;
}

// "alle 17", "all'1", "a mezzanotte" (§6.2 della v0.6).
void formatAtHour(char* out, size_t size, uint8_t hour) {
  if (hour == 0) {
    snprintf(out, size, "a mezzanotte");
  } else if (hour == 1) {
    snprintf(out, size, "all'1");
  } else {
    snprintf(out, size, "alle %u", static_cast<unsigned>(hour));
  }
}

// Condizioni da mostrare, nell'ordine cielo e pioggia, neve, nebbia.
struct Condition {
  const char* name;
  const Worst* worst;
  fonts::Icon icon;
};
struct Conditions {
  size_t count;
  Condition item[3];
  bool onlyClear;  // c'è solo il sereno
};

Conditions conditions(const Summary& s) {
  Conditions c = {};
  const bool others = s.snow.present || s.fog.present;
  const bool clear = s.sky.present && static_cast<Sky>(s.sky.level) == Sky::kClear;
  c.onlyClear = clear && !others;
  // Il sereno accanto a neve o nebbia confonderebbe: si omette (§8.2).
  if (s.sky.present && (!clear || !others)) {
    c.item[c.count++] = {skyName(s.sky.level), &s.sky, skyIcon(s.sky.level)};
  }
  if (s.snow.present) {
    c.item[c.count++] = {snowName(s.snow.level), &s.snow, fonts::Icon::kSnow};
  }
  if (s.fog.present) {
    c.item[c.count++] = {fogName(s.fog.level), &s.fog, fonts::Icon::kFog};
  }
  return c;
}

__attribute__((format(printf, 3, 4)))
void addLine(Lines& lines, bool indented, const char* format, ...) {
  if (lines.count >= kMaxLines) {
    return;
  }
  Line& l = lines.line[lines.count++];
  l.indented = indented;
  va_list args;
  va_start(args, format);
  vsnprintf(l.text, sizeof(l.text), format, args);
  va_end(args);
}

// Inizio dell'ora che contiene t. Lo scarto del fuso italiano è di ore
// intere, quindi l'ora UTC e quella locale cominciano insieme.
int64_t hourStart(int64_t t) {
  return t - t % kHourS;
}

}  // namespace

Summary compute(const Forecast& f, int64_t referenceS) {
  Summary s = {};
  if (!f.valid || referenceS <= 0) {
    return s;
  }
  const int64_t start = hourStart(referenceS);
  const int64_t midnight = weather_source::localMidnight(referenceS, 1);
  s.firstHour = static_cast<uint8_t>(localHour(start));
  s.hoursLeft = static_cast<uint8_t>((midnight - start) / kHourS);
  s.sky.untilEvening = s.snow.untilEvening = s.fog.untilEvening = s.hoursLeft > 1;

  for (int64_t t = start; t < midnight; t += kHourS) {
    // L'ora HH:00-(HH+1):00 si legge dal dato delle (HH+1):00, perché
    // precipitazioni e probabilità descrivono l'ora precedente (§7.1).
    const int64_t index = (t + kHourS - f.baseS) / kHourS;
    if (t + kHourS < f.baseS || index >= f.count) {
      continue;
    }
    const Point& p = f.points[index];
    if (p.probability != kMissing && (!s.hasProbability || p.probability > s.probability)) {
      s.hasProbability = true;
      s.probability = p.probability;
    }
    const Hour h = classify(p);
    if (!h.valid) {
      continue;
    }
    s.available = true;
    const uint8_t hour = static_cast<uint8_t>(localHour(t));
    if (h.hasSky) {
      keepWorst(s.sky, static_cast<uint8_t>(h.sky), h.intensity, hour);
    } else {
      s.sky.untilEvening = false;
    }
    if (h.hasSnow) {
      keepWorst(s.snow, static_cast<uint8_t>(h.snow), 0, hour);
    } else {
      s.snow.untilEvening = false;
    }
    if (h.hasFog) {
      keepWorst(s.fog, static_cast<uint8_t>(h.fog), 0, hour);
    } else {
      s.fog.untilEvening = false;
    }
  }

  const uint32_t today = weather_source::localDate(referenceS);
  for (const Day& d : f.days) {
    if (d.date == today && d.minC != kMissingTemp && d.maxC != kMissingTemp) {
      s.hasTemps = true;
      s.minC = d.minC;
      s.maxC = d.maxC;
    }
  }
  return s;
}

bool isUsable(const Forecast& f, const weather_source::Location& location, int64_t referenceS,
              int64_t nowS) {
  return f.valid && f.location == location && nowS - f.fetchedS < WEATHER_MAX_AGE_S &&
         compute(f, referenceS).available;
}

bool isDownloadTime(int64_t referenceS, uint32_t intervalS) {
  const time_t when = static_cast<time_t>(referenceS);
  struct tm local;
  localtime_r(&when, &local);
  // Sull'ora locale scritta sull'orologio: così le ore sono sempre 00, 03,
  // 06... anche nei giorni del cambio d'ora.
  const uint32_t sinceMidnight =
      static_cast<uint32_t>(local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec);
  return sinceMidnight / intervalS % WEATHER_DOWNLOAD_EVERY == 0;
}

bool shouldDownload(int64_t referenceS, uint32_t intervalS, bool lastFailed, bool usable) {
  return lastFailed || !usable || isDownloadTime(referenceS, intervalS);
}

int64_t nextDownloadS(int64_t referenceS, uint32_t intervalS) {
  int64_t t = referenceS + intervalS;
  while (!isDownloadTime(t, intervalS)) {
    t += intervalS;
  }
  return t;
}

bool isStale(const Forecast& f, int64_t referenceS, uint32_t intervalS) {
  int64_t last = referenceS;
  while (!isDownloadTime(last, intervalS)) {
    last -= intervalS;
  }
  return f.fetchedForS < last;
}

Lines buildLines(const Summary& s, const char* staleTime) {
  Lines lines = {};
  if (!s.available) {
    addLine(lines, false, "Meteo non disponibile");
    return lines;
  }
  if (s.hasTemps) {
    addLine(lines, false, "Min %d, max %d", s.minC, s.maxC);
  }

  const Conditions c = conditions(s);
  // Una sola condizione che dura fino a sera sta da sola, senza titolo. Il
  // sereno non ha mai un'ora: se è l'unica condizione, vale per tutte.
  if (c.count == 1 && (c.onlyClear || c.item[0].worst->untilEvening)) {
    char name[kLineSize];
    snprintf(name, sizeof(name), "%s", c.item[0].name);
    name[0] = static_cast<char>(toupper(static_cast<unsigned char>(name[0])));
    addLine(lines, false, "%.30s fino a sera", name);
  } else if (c.count > 0) {
    addLine(lines, false, "Condizioni peggiori previste:");
    for (size_t i = 0; i < c.count; ++i) {
      if (c.item[i].worst->untilEvening) {
        addLine(lines, true, "%s fino a sera", c.item[i].name);
      } else {
        addLine(lines, true, "%s, ore %02u", c.item[i].name,
                static_cast<unsigned>(c.item[i].worst->hour));
      }
    }
  }

  if (s.hasProbability) {
    // È una probabilità di precipitazione in generale (§7.3).
    const char* label = s.snow.present ? "Pioggia o neve" : "Pioggia";
    addLine(lines, false, s.probability == 0 ? "%s: %u%%" : "%s: fino al %u%%", label,
            static_cast<unsigned>(s.probability));
  }
  if (staleTime != nullptr) {
    addLine(lines, false, "da Open-Meteo, dati delle %s", staleTime);
  } else {
    addLine(lines, false, "da Open-Meteo");
  }
  return lines;
}

DayTexts buildDayTexts(const Summary& s, const char* staleTime) {
  DayTexts t = {};
  t.available = s.available;
  if (!s.available) {
    return t;
  }
  const Conditions c = conditions(s);
  t.count = static_cast<uint8_t>(c.count);
  t.icon = fonts::Icon::kDaySunny;
  for (size_t i = 0; i < c.count; ++i) {
    char when[16] = "fino a sera";
    // Il sereno non ha mai un'ora: se è l'unica condizione, vale per tutte.
    if (!c.onlyClear && !c.item[i].worst->untilEvening) {
      formatAtHour(when, sizeof(when), c.item[i].worst->hour);
    }
    snprintf(t.condition[i], sizeof(t.condition[i]), "%s %s", c.item[i].name, when);
    // L'enumerazione è già in ordine di importanza: vince il valore minore.
    if (c.item[i].icon < t.icon) {
      t.icon = c.item[i].icon;
    }
  }
  if (s.hasTemps) {
    snprintf(t.temps, sizeof(t.temps), "Min %d°, max %d°", s.minC, s.maxC);
  }
  if (s.hasProbability) {
    snprintf(t.rain, sizeof(t.rain), s.probability == 0 ? "%s %u%%" : "%s fino al %u%%",
             s.snow.present ? "Pioggia o neve" : "Pioggia", static_cast<unsigned>(s.probability));
  }
  if (staleTime != nullptr) {
    snprintf(t.source, sizeof(t.source), "da Open-Meteo, dati delle %s", staleTime);
  } else {
    snprintf(t.source, sizeof(t.source), "da Open-Meteo");
  }
  return t;
}

void formatSerial(char* out, size_t size, const Summary& s) {
  size_t n = 0;
  const auto add = [&](const char* text) {
    const int written = snprintf(out + n, size - n, "%s", text);
    n = n + static_cast<size_t>(written) < size ? n + static_cast<size_t>(written) : size - 1;
  };
  char part[64];
  snprintf(part, sizeof(part), "ore rimanenti %02u-24:", static_cast<unsigned>(s.firstHour));
  add(part);
  if (!s.available) {
    add(" nessun dato");
    return;
  }
  const Conditions c = conditions(s);
  const char* separator = " ";
  for (size_t i = 0; i < c.count; ++i) {
    if (c.onlyClear || c.item[i].worst->untilEvening) {
      snprintf(part, sizeof(part), "%s%s fino a sera", separator, c.item[i].name);
    } else {
      snprintf(part, sizeof(part), "%s%s ore %02u", separator, c.item[i].name,
               static_cast<unsigned>(c.item[i].worst->hour));
    }
    add(part);
    separator = ", ";
  }
  if (s.hasProbability) {
    snprintf(part, sizeof(part), "%s%s %u%%", separator,
             s.snow.present ? "pioggia o neve" : "pioggia", static_cast<unsigned>(s.probability));
    add(part);
  }
}

}  // namespace weather_summary
