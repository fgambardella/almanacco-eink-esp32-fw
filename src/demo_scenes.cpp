// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "demo_scenes.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "event_source.h"
#include "event_store.h"
#include "weather_summary.h"

namespace demo_scenes {

using event_source::kOutsideDay;
using weather_summary::Fog;
using weather_summary::Sky;
using weather_summary::Snow;
using weather_summary::Summary;
using weather_summary::Worst;

namespace {

constexpr int16_t at(int hour, int minute = 0) {
  return static_cast<int16_t>(hour * 60 + minute);
}

struct Item {
  int16_t start;
  int16_t end;
  bool allDay;
  const char* title;
};

constexpr Item kTypicalDay[] = {
    {kOutsideDay, kOutsideDay, true, "Compleanno di Niccolò"},
    {at(9), at(10), false, "Idraulico per la caldaia"},
    {at(11, 30), at(12, 15), false, "Colloquio con le maestre di Giulia"},
    {at(15, 30), at(16, 15), false, "Dentista"},
    {at(17), at(17, 30), false, "Ritirare torta e regali in pasticceria"},
    {at(18, 45), at(19, 45), false, "Riunione di condominio"},
    {at(20, 30), at(23), false, "Cena con zii e cugini"},
};

constexpr Item kLongTitles[] = {
    {at(8, 30), at(9, 15), false, "Accompagnare Giulia alla visita dal pediatra"},
    {at(10), at(11), false, "Riunione con il commercialista per la dichiarazione"},
    {at(12, 30), at(13, 30), false, "Pranzo con i colleghi della vecchia azienda"},
    {at(15), at(15, 45), false, "Colloquio con le maestre di Niccolò a scuola"},
    {at(16, 30), at(17, 30), false, "Ritirare la bicicletta riparata in officina"},
    {at(18), at(19), false, "Assemblea straordinaria di condominio in cortile"},
    {at(20, 30), at(22, 30), false, "Prove del coro nella chiesa di San Giovanni"},
};

constexpr Item kCrowdedDay[] = {
    {kOutsideDay, at(11), false, "Trasferta a Milano"},
    {at(10), at(11), false, "Riunione con il commercialista per la dichiarazione"},
    {at(12, 30), at(13, 30), false, "Pranzo con i colleghi della vecchia azienda"},
    {at(15), at(15, 45), false, "Colloquio con le maestre di Niccolò a scuola"},
    {at(16, 30), at(17, 30), false, "Ritirare la bicicletta riparata in officina"},
    {at(18), at(19), false, "Assemblea straordinaria di condominio in cortile"},
    {at(20, 30), at(22, 30), false, "Prove del coro nella chiesa di San Giovanni"},
    {at(21), at(21, 30), false, "Telefonata ai nonni"},
    {at(21, 30), at(22), false, "Preparare le valigie"},
    {at(22), at(22, 15), false, "Portare fuori il cane"},
    {at(22, 15), at(22, 30), false, "Mettere in carica la bicicletta"},
    {at(22, 30), at(23), false, "Ripassare la presentazione"},
};

constexpr Item kUnusualTimes[] = {
    {kOutsideDay, at(12, 30), false, "Rientro da Torino"},
    {at(15), at(15), false, "Ritiro del pacco"},
    {at(17), at(19, 30), false, "🎂 Festa di Niccolò 🎉"},
    {at(22), kOutsideDay, false, "Turno di notte in ospedale"},
};

constexpr Item kOrdinaryDay[] = {
    {at(9, 30), at(10, 30), false, "Spesa al mercato"},
    {at(16), at(17), false, "Lezione di nuoto di Giulia"},
    {at(20), at(22), false, "Pizza con i vicini di casa"},
};

// Istante UTC di un'ora locale italiana.
int64_t localS(int year, int month, int day, int hour) {
  struct tm t = {};
  t.tm_year = year - 1900;
  t.tm_mon = month - 1;
  t.tm_mday = day;
  t.tm_hour = hour;
  t.tm_isdst = -1;
  return static_cast<int64_t>(mktime(&t));
}

// Passa per la lista della risposta e per event_store::store(), come i dati
// veri: così la demo prova anche la conversione dei titoli.
void setEvents(event_store::List& stored, int64_t dayS, const Item* items, size_t count) {
  event_source::EventList& list = event_source::sharedList();
  memset(&list, 0, sizeof(list));
  event_source::requestDate(dayS, list.date);
  list.count = static_cast<uint8_t>(count);
  list.total = static_cast<uint16_t>(count);
  for (size_t i = 0; i < count; ++i) {
    event_source::Event& e = list.events[i];
    snprintf(e.title, sizeof(e.title), "%s", items[i].title);
    e.allDay = items[i].allDay;
    e.startMin = items[i].start;
    e.endMin = items[i].end;
  }
  event_store::store(stored, list);
}

template <typename Level>
Worst worst(Level level, uint8_t hour, bool untilEvening = false) {
  return {true, static_cast<uint8_t>(level), 0, hour, untilEvening};
}

void setNumbers(Summary& s, int8_t minC, int8_t maxC, uint8_t probability) {
  s.available = true;
  s.hasTemps = true;
  s.minC = minC;
  s.maxC = maxC;
  s.hasProbability = true;
  s.probability = probability;
}

}  // namespace

day_layout::Input build(uint8_t number) {
  static event_store::List list;
  memset(&list, 0, sizeof(list));

  day_layout::Input in = {};
  in.linked = true;
  in.list = &list;
  in.hasPlace = true;
  in.lastOk = true;
  in.hasUpdate = true;
  Summary w = {};
  const char* staleTime = nullptr;

  switch (number) {
    case 1:
      in.referenceS = localS(2026, 12, 29, 8);
      setEvents(list, in.referenceS, kTypicalDay, sizeof(kTypicalDay) / sizeof(kTypicalDay[0]));
      w.sky = worst(Sky::kRain, 17);
      w.fog = worst(Fog::kDense, 21);
      setNumbers(w, 3, 11, 70);
      break;
    case 2:
      in.referenceS = localS(2027, 1, 11, 8);
      setEvents(list, in.referenceS, kLongTitles, sizeof(kLongTitles) / sizeof(kLongTitles[0]));
      w.sky = worst(Sky::kRain, 17);
      setNumbers(w, 3, 11, 70);
      break;
    case 3:
      in.referenceS = localS(2027, 1, 31, 10);
      setEvents(list, in.referenceS, kCrowdedDay, sizeof(kCrowdedDay) / sizeof(kCrowdedDay[0]));
      list.ignored = 1;
      w.sky = worst(Sky::kThunderstorm, 17);
      w.snow = worst(Snow::kModerate, 21);
      w.fog = worst(Fog::kVeryDense, 23);
      setNumbers(w, -10, -2, 100);
      staleTime = "06:00";
      in.lastOk = false;
      in.lastUpdateS = localS(2027, 1, 31, 9);
      break;
    case 4:
      in.referenceS = localS(2027, 1, 13, 10);
      setEvents(list, in.referenceS, kUnusualTimes,
                sizeof(kUnusualTimes) / sizeof(kUnusualTimes[0]));
      w.fog = worst(Fog::kDense, 10, true);
      setNumbers(w, 0, 4, 10);
      break;
    case 5:
      in.referenceS = localS(2026, 12, 30, 8);
      setEvents(list, in.referenceS, nullptr, 0);
      w.sky = worst(Sky::kClear, 8, true);
      setNumbers(w, -1, 8, 0);
      break;
    case 6:
      // La lista è quella del giorno prima: a mezzanotte non vale più.
      in.referenceS = localS(2026, 12, 30, 0);
      in.lastUpdateS = localS(2026, 12, 29, 23);
      setEvents(list, in.lastUpdateS, kTypicalDay, sizeof(kTypicalDay) / sizeof(kTypicalDay[0]));
      w.sky = worst(Sky::kRain, 1);
      w.fog = worst(Fog::kFog, 6);
      setNumbers(w, -1, 8, 40);
      staleTime = "21:00";
      in.lastOk = false;
      break;
    case 7:
      in.referenceS = localS(2026, 12, 29, 15);
      setEvents(list, in.referenceS, kTypicalDay, sizeof(kTypicalDay) / sizeof(kTypicalDay[0]));
      in.codeRejected = true;
      in.lastOk = false;
      in.lastUpdateS = localS(2026, 12, 29, 14);
      break;
    default:
      in.referenceS = localS(2027, 1, 15, 8);
      setEvents(list, in.referenceS, kOrdinaryDay, sizeof(kOrdinaryDay) / sizeof(kOrdinaryDay[0]));
      w.sky = worst(Sky::kPartlyCloudy, 8, true);
      setNumbers(w, 2, 9, 5);
      break;
  }
  if (in.lastOk) {
    in.lastUpdateS = in.referenceS;
  }
  in.weather = weather_summary::buildDayTexts(w, staleTime);
  return in;
}

}  // namespace demo_scenes
