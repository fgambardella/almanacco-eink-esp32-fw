// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "event_source.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

namespace event_source {

EventList& sharedList() {
  static EventList list;
  return list;
}

void formatError(char* out, size_t size, Error error, int httpStatus) {
  const char* text = "?";
  switch (error) {
    case Error::kNone: text = "nessuno"; break;
    case Error::kConnection: text = "connessione"; break;
    case Error::kTimeout: text = "tempo scaduto"; break;
    case Error::kAccessDenied: text = "accesso negato"; break;
    case Error::kWrongKey: text = "chiave errata"; break;
    case Error::kHttpStatus: snprintf(out, size, "HTTP %d", httpStatus); return;
    case Error::kInvalidResponse: text = "risposta non valida"; break;
    case Error::kWrongDate: text = "data diversa"; break;
    case Error::kScriptInternal:
    case Error::kScriptOther: text = "errore dello script"; break;
  }
  snprintf(out, size, "%s", text);
}

bool isTemporary(Error error, int httpStatus) {
  switch (error) {
    case Error::kConnection:
    case Error::kTimeout:
    case Error::kScriptInternal:
      return true;
    case Error::kHttpStatus:
      return httpStatus == 429 || (httpStatus >= 500 && httpStatus <= 599);
    default:
      return false;
  }
}

bool requestDate(int64_t referenceS, char out[kDateSize]) {
  out[0] = '\0';
  if (referenceS == 0) {
    return false;
  }
  const time_t t = static_cast<time_t>(referenceS);
  struct tm local;
  localtime_r(&t, &local);
  return strftime(out, kDateSize, "%Y-%m-%d", &local) == kDateSize - 1;
}

int16_t referenceMinute(int64_t referenceS) {
  if (referenceS == 0) {
    return -1;
  }
  const time_t t = static_cast<time_t>(referenceS);
  struct tm local;
  localtime_r(&t, &local);
  return static_cast<int16_t>(local.tm_hour * 60 + local.tm_min);
}

bool isValidDate(const char* text) {
  if (strlen(text) != kDateSize - 1) {
    return false;
  }
  for (size_t i = 0; i < kDateSize - 1; ++i) {
    const bool dash = i == 4 || i == 7;
    if (dash ? text[i] != '-' : (text[i] < '0' || text[i] > '9')) {
      return false;
    }
  }
  const int year = (text[0] - '0') * 1000 + (text[1] - '0') * 100 + (text[2] - '0') * 10 + text[3] - '0';
  const int month = (text[5] - '0') * 10 + text[6] - '0';
  const int day = (text[8] - '0') * 10 + text[9] - '0';
  if (month < 1 || month > 12 || day < 1) {
    return false;
  }
  constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  return day <= kDays[month - 1] + (month == 2 && leap ? 1 : 0);
}

}  // namespace event_source
