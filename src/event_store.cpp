// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "event_store.h"

#include <string.h>

#include "text_encoding.h"

namespace event_store {

void store(List& out, const event_source::EventList& list) {
  memset(&out, 0, sizeof(out));
  memcpy(out.date, list.date, sizeof(out.date));
  out.total = list.total;
  out.ignored = list.ignored;
  out.count = list.count;
  for (uint8_t i = 0; i < list.count; ++i) {
    const event_source::Event& from = list.events[i];
    Event& to = out.events[i];
    to.startMin = from.startMin;
    to.endMin = from.endMin;
    to.allDay = from.allDay;
    text_encoding::encodeTitle(to.title, sizeof(to.title), from.title, EVENT_STORED_TITLE_CHARS);
  }
}

bool isValidFor(const List& list, int64_t referenceS) {
  if (list.date[0] == '\0') {
    return false;
  }
  char date[event_source::kDateSize];
  return !event_source::requestDate(referenceS, date) || strcmp(date, list.date) == 0;
}

}  // namespace event_store
