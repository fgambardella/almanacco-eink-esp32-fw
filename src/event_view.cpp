// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "event_view.h"

#include <Arduino.h>

#include <stdio.h>

namespace event_view {

using event_source::Event;
using event_source::EventList;
using event_source::kOutsideDay;

namespace {

void formatHhmm(char* out, size_t size, int16_t minutes) {
  // I resti tengono i valori nelle due cifre anche per il compilatore.
  const unsigned m = static_cast<unsigned>(minutes);
  snprintf(out, size, "%02u:%02u", m / 60 % 100, m % 60);
}

}  // namespace

bool isConcluded(const Event& e, int16_t refMin) {
  return isConcluded(e.allDay, e.startMin, e.endMin, refMin);
}

bool isConcluded(bool allDay, int16_t startMin, int16_t endMin, int16_t refMin) {
  if (refMin < 0 || allDay || endMin == kOutsideDay) {
    return false;
  }
  // Un promemoria di durata zero proprio all'ora di riferimento sta per
  // cominciare: con la regola generale sparirebbe prima di essere visto.
  if (startMin == endMin) {
    return startMin < refMin;
  }
  return endMin <= refMin;
}

Visible select(const EventList& list, int16_t refMin, size_t maxShown) {
  static_assert(EVENTS_SHOWN_WITH_WEATHER <= EVENTS_SHOWN_MAX, "index non basterebbe");
  Visible v = {};
  for (uint8_t i = 0; i < list.count; ++i) {
    if (isConcluded(list.events[i], refMin)) {
      ++v.concluded;
    } else if (v.shown < maxShown && v.shown < EVENTS_SHOWN_MAX) {
      v.index[v.shown++] = i;
    }
  }
  v.others = static_cast<uint16_t>(list.total - v.concluded - v.shown);
  return v;
}

const char* emptyText(const EventList& list, const Visible& v) {
  if (list.total == 0) {
    return "Nessun evento oggi";
  }
  return v.shown == 0 && v.others == 0 ? "Nessun altro evento oggi" : nullptr;
}

void formatWhen(char* out, size_t size, const Event& e) {
  char start[8];
  char end[8];
  formatHhmm(start, sizeof(start), e.startMin);
  formatHhmm(end, sizeof(end), e.endMin);
  if (e.allDay || (e.startMin == kOutsideDay && e.endMin == kOutsideDay)) {
    snprintf(out, size, "Tutto il giorno");
  } else if (e.startMin == kOutsideDay) {
    snprintf(out, size, "fino alle %s", end);
  } else if (e.endMin == kOutsideDay) {
    snprintf(out, size, "dalle %s", start);
  } else {
    snprintf(out, size, "%s-%s", start, end);
  }
}

void toAscii(char* out, size_t size, const char* utf8) {
  size_t n = 0;
  for (; *utf8 != '\0' && n + 1 < size; ++utf8) {
    const uint8_t c = static_cast<uint8_t>(*utf8);
    if (c >= 0x20 && c < 0x7F) {
      out[n++] = static_cast<char>(c);
    } else if ((c & 0xC0) != 0x80) {
      // Primo byte di un carattere non ASCII; i byte di continuazione
      // (10xxxxxx) si saltano, così resta un solo "?" per carattere.
      out[n++] = '?';
    }
  }
  out[n] = '\0';
}

void print(const event_source::Result& r, const EventList& list, int16_t refMin) {
  Serial.printf("Eventi: script %lu ms, risposta %lu ms, totale %lu ms, %u byte, "
                "memoria libera minima %lu KB\n",
                static_cast<unsigned long>(r.scriptMs), static_cast<unsigned long>(r.responseMs),
                static_cast<unsigned long>(r.totalMs), static_cast<unsigned>(r.bytes),
                static_cast<unsigned long>(r.minFreeHeap / 1024));
  if (!r.ok) {
    char error[32];
    event_source::formatError(error, sizeof(error), r.error, r.httpStatus);
    Serial.printf("Eventi: ERRORE %s\n", error);
    return;
  }
  Serial.printf("Eventi: OK, %u su %u, calendari ignorati %u\n", static_cast<unsigned>(list.count),
                static_cast<unsigned>(list.total), static_cast<unsigned>(list.ignored));
  for (uint8_t i = 0; i < list.count; ++i) {
    const Event& e = list.events[i];
    char when[24] = "tutto il giorno";
    if (!e.allDay) {
      char start[8] = "...";
      char end[8] = "...";
      if (e.startMin != kOutsideDay) formatHhmm(start, sizeof(start), e.startMin);
      if (e.endMin != kOutsideDay) formatHhmm(end, sizeof(end), e.endMin);
      snprintf(when, sizeof(when), "%s-%s", start, end);
    }
    Serial.printf("  %-15s  %s%s\n", when, e.title, isConcluded(e, refMin) ? " (concluso)" : "");
  }
}

}  // namespace event_view
