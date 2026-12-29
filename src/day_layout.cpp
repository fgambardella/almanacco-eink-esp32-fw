// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "day_layout.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "event_view.h"
#include "fonts/fonts.h"
#include "text_encoding.h"
#include "text_layout.h"
#include "weather_source.h"

namespace day_layout {

using event_source::kOutsideDay;

namespace {

// --- Misure del §6, in pixel ------------------------------------------------
//
// Le linee di base (k...Baseline) si contano dall'alto della loro riga e
// coincidono con le immagini di riferimento.

constexpr int16_t kDateHeight = 40;
constexpr int16_t kDateBaseline = 30;
constexpr int16_t kDateGap = 8;

constexpr int16_t kWeatherLine = 25;
constexpr int16_t kWeatherBaseline = 19;
constexpr int16_t kSmallLine = 20;  // fonte del meteo e riga di aggiornamento
constexpr int16_t kSmallBaseline = 15;
constexpr int16_t kWeatherGap = 12;
constexpr int16_t kWeatherColumnGap = 12;  // tra testo (348 px) e icona
// Linea di base dell'icona sotto il centro del blocco: così il sole sta al
// centro, e la nuvola resta alla stessa altezza con ogni tipo di pioggia.
constexpr int16_t kIconBaselineOffset = 16;

constexpr int16_t kRowOneLine = 62;
constexpr int16_t kRowTwoLines = 68;
constexpr int16_t kSeparator = 1;
constexpr int16_t kTitleLine = 27;
constexpr int16_t kTitleBaseline = 21;
constexpr int16_t kTimeFirstBaseline = 28;   // "09:00"
constexpr int16_t kTimeSecondBaseline = 50;  // "10:00", "in poi"
constexpr int16_t kUntilFirstBaseline = 22;  // "fino alle"
constexpr int16_t kUntilSecondBaseline = 48;
constexpr int16_t kAllDayFirstBaseline = 26;  // "Tutto il"
constexpr int16_t kAllDaySecondBaseline = 46;

constexpr int16_t kOthersHeight = 32;
constexpr int16_t kOthersBaseline = 24;
constexpr int16_t kMessageLine = 48;
constexpr int16_t kMessageBaseline = 36;

constexpr int16_t kNoticeHeight = 24;
constexpr int16_t kNoticeBaseline = 15;
constexpr int16_t kFooterGap = 8;

// Scrive un testo UTF-8 nella codifica dei font.
void setText(Text& t, int16_t baseline, const char* utf8) {
  text_encoding::encode(t.text, sizeof(t.text), utf8);
  t.baseline = baseline;
}

struct tm localTime(int64_t t) {
  const time_t when = static_cast<time_t>(t);
  struct tm local;
  localtime_r(&when, &local);
  return local;
}

// "Martedì 29 dicembre".
void formatDate(char* out, size_t size, const struct tm& day) {
  static const char* const kDays[] = {"Domenica", "Lunedì",  "Martedì", "Mercoledì",
                                      "Giovedì",  "Venerdì", "Sabato"};
  static const char* const kMonths[] = {"gennaio",   "febbraio", "marzo",    "aprile",
                                        "maggio",    "giugno",   "luglio",   "agosto",
                                        "settembre", "ottobre",  "novembre", "dicembre"};
  snprintf(out, size, "%s %d %s", kDays[day.tm_wday % 7], day.tm_mday, kMonths[day.tm_mon % 12]);
}

void layoutDate(Layout& out, const Input& in, bool listValid) {
  char text[kTextSize] = "Ora non disponibile";
  if (in.referenceS != 0) {
    formatDate(text, sizeof(text), localTime(in.referenceS));
  } else if (listValid) {
    struct tm day = {};
    if (sscanf(in.list->date, "%d-%d-%d", &day.tm_year, &day.tm_mon, &day.tm_mday) == 3) {
      day.tm_year -= 1900;
      day.tm_mon -= 1;
      // Mezzogiorno: lontano dai cambi d'ora, il giorno non può scivolare.
      day.tm_hour = 12;
      day.tm_isdst = -1;
      mktime(&day);  // calcola il giorno della settimana
      formatDate(text, sizeof(text), day);
    }
  }
  setText(out.date, kDateBaseline, text);
}

// Blocco del meteo da y in giù; restituisce dove comincia il filetto.
int16_t layoutWeather(Layout& out, const Input& in, int16_t y, int16_t width) {
  if (!in.hasPlace) {
    return y;
  }
  const weather_summary::DayTexts& w = in.weather;
  const int16_t top = y;
  const int16_t textWidth = width - kIconColumn - kWeatherColumnGap;
  if (!w.available) {
    setText(out.detail[out.detailCount++], y + kWeatherBaseline, "Meteo non disponibile");
    return y + kWeatherLine + kWeatherGap;
  }

  // Condizioni: tutte su una riga se ci stanno, altrimenti una per riga.
  if (w.count > 0) {
    char joined[3 * (sizeof(w.condition[0]) + 2)] = "";
    size_t n = 0;
    for (uint8_t i = 0; i < w.count; ++i) {
      n += static_cast<size_t>(
          snprintf(joined + n, sizeof(joined) - n, "%s%s", i > 0 ? ", " : "", w.condition[i]));
    }
    // Nomi e ore delle condizioni sono solo ASCII: la larghezza si misura
    // prima della conversione, e l'iniziale si alza senza altre regole.
    const auto capitalize = [](char* text) {
      if (text[0] >= 'a' && text[0] <= 'z') {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
      }
    };
    capitalize(joined);
    const bool oneLine = n < kTextSize && text_layout::width(fonts::testo_forte_20, joined) <= textWidth;
    out.conditionCount = oneLine ? 1 : w.count;
    for (uint8_t i = 0; i < out.conditionCount; ++i) {
      setText(out.condition[i], y + kWeatherBaseline, oneLine ? joined : w.condition[i]);
      capitalize(out.condition[i].text);
      y += kWeatherLine;
    }
  }

  // Temperature e pioggia, insieme se ci stanno.
  if (w.temps[0] != '\0' && w.rain[0] != '\0') {
    char both[kTextSize];
    snprintf(both, sizeof(both), "%s. %s", w.temps, w.rain);
    setText(out.detail[0], y + kWeatherBaseline, both);
    out.detailCount = 1;
    if (text_layout::width(fonts::testo_20, out.detail[0].text) > textWidth) {
      setText(out.detail[0], y + kWeatherBaseline, w.temps);
      y += kWeatherLine;
      setText(out.detail[1], y + kWeatherBaseline, w.rain);
      out.detailCount = 2;
    }
    y += kWeatherLine;
  } else if (w.temps[0] != '\0' || w.rain[0] != '\0') {
    setText(out.detail[0], y + kWeatherBaseline, w.temps[0] != '\0' ? w.temps : w.rain);
    out.detailCount = 1;
    y += kWeatherLine;
  }

  setText(out.source, y + kSmallBaseline, w.source);
  y += kSmallLine;
  if (w.count > 0) {
    out.hasIcon = true;
    out.icon = w.icon;
    out.iconBaseline = (top + y) / 2 + kIconBaselineOffset;
  }
  return y + kWeatherGap;
}

// "Non aggiornato dalle 14:00", "... da ieri alle 23:00", "... dal 27/12 alle
// 23:00". Testi corti: accanto deve starci il nome con la versione.
void formatLastUpdate(char* out, size_t size, int64_t updateS, int64_t referenceS) {
  const struct tm t = localTime(updateS);
  char since[20] = "dalle";
  if (referenceS != 0 && updateS < weather_source::localMidnight(referenceS, 0)) {
    if (updateS >= weather_source::localMidnight(referenceS, -1)) {
      snprintf(since, sizeof(since), "da ieri alle");
    } else {
      snprintf(since, sizeof(since), "dal %d/%d alle", t.tm_mday % 100, (t.tm_mon + 1) % 100);
    }
  }
  snprintf(out, size, "Non aggiornato %s %02d:%02d", since, t.tm_hour % 100, t.tm_min % 100);
}

// Riga di aggiornamento e avviso (§6.7); restituisce dove finisce lo spazio
// per gli eventi.
int16_t layoutFooter(Layout& out, const Input& in, bool listValid, int16_t width,
                     int16_t height) {
  int16_t y = height - kSmallLine;
  char text[kTextSize];
  if (!in.hasUpdate) {
    snprintf(text, sizeof(text), "Mai aggiornato");
  } else if (in.lastUpdateS == 0) {
    snprintf(text, sizeof(text), "Ora non disponibile");
  } else if (in.lastOk) {
    const struct tm t = localTime(in.lastUpdateS);
    snprintf(text, sizeof(text), "Aggiornato alle %02d:%02d", t.tm_hour % 100, t.tm_min % 100);
  } else {
    formatLastUpdate(text, sizeof(text), in.lastUpdateS, in.referenceS);
  }
  setText(out.update, y + kSmallBaseline, text);
  setText(out.version, y + kSmallBaseline, "Almanacco v" FIRMWARE_VERSION);
  out.versionX = width - text_layout::width(fonts::piccolo_17, out.version.text);

  text[0] = '\0';
  if (in.codeRejected) {
    snprintf(text, sizeof(text), "Codice del calendario rifiutato: premi RESET");
  } else if (listValid && in.list->ignored > 0) {
    snprintf(text, sizeof(text), "Attenzione: %u %s", static_cast<unsigned>(in.list->ignored),
             in.list->ignored == 1 ? "calendario non letto" : "calendari non letti");
  }
  if (text[0] != '\0') {
    y -= kNoticeHeight;
    setText(out.notice, y + kNoticeBaseline, text);
  }
  return y - kFooterGap;
}

// Colonna dell'orario di una riga (§6.3).
void layoutTime(Row& row, const event_store::Event& e) {
  char start[8];
  char end[8];
  const auto format = [](char* out, size_t size, int16_t minutes) {
    const unsigned m = static_cast<unsigned>(minutes);
    snprintf(out, size, "%02u:%02u", m / 60 % 100, m % 60);
  };
  format(start, sizeof(start), e.startMin);
  format(end, sizeof(end), e.endMin);
  // Il blocco dell'orario è centrato nella riga più alta.
  const int16_t y = row.top + (row.height - kRowOneLine) / 2;
  const bool before = e.startMin == kOutsideDay;
  const bool after = e.endMin == kOutsideDay;
  if (e.allDay || (before && after)) {
    row.style = TimeStyle::kAllDay;
    setText(row.time[0], y + kAllDayFirstBaseline, "Tutto il");
    setText(row.time[1], y + kAllDaySecondBaseline, "giorno");
  } else if (before) {
    row.style = TimeStyle::kUntil;
    setText(row.time[0], y + kUntilFirstBaseline, "fino alle");
    setText(row.time[1], y + kUntilSecondBaseline, end);
  } else {
    row.style = after ? TimeStyle::kOnwards : TimeStyle::kRange;
    setText(row.time[0], y + kTimeFirstBaseline, start);
    setText(row.time[1], y + kTimeSecondBaseline,
            after ? "in poi" : (e.startMin == e.endMin ? "" : end));
  }
}

// Una riga da top in giù, titolo compreso.
void layoutRow(Row& row, const event_store::Event& e, bool highlighted, int16_t top,
               int16_t width) {
  row = {};
  row.top = top;
  row.highlighted = highlighted;
  const GFXfont& font = highlighted ? fonts::evento_forte_25 : fonts::evento_25;
  const int16_t titleWidth = width - kTitleX - kRowPaddingX;
  const char* rest =
      text_layout::takeLine(font, e.title, titleWidth, row.title[0].text, kTextSize);
  row.titleLines = 1;
  if (*rest != '\0') {
    text_layout::fitLine(font, rest, titleWidth, row.title[1].text, kTextSize);
    row.titleLines = 2;
  }
  row.height = row.titleLines == 1 ? kRowOneLine : kRowTwoLines;
  const int16_t titleTop = top + (row.height - row.titleLines * kTitleLine) / 2;
  for (uint8_t i = 0; i < row.titleLines; ++i) {
    row.title[i].baseline = titleTop + i * kTitleLine + kTitleBaseline;
  }
  layoutTime(row, e);
}

// Righe degli eventi tra top e limit (§6.5): prima si prova a mostrarli
// tutti, poi si rifà lasciando il posto alla riga finale.
void layoutRows(Layout& out, const event_store::List& list, int16_t refMin, int16_t top,
                int16_t limit, int16_t width) {
  const bool tryAll = out.remaining <= DAY_ROWS_MAX;
  for (int pass = tryAll ? 0 : 1; pass < 2; ++pass) {
    const bool all = pass == 0;
    const uint8_t maxRows = all ? DAY_ROWS_MAX : DAY_ROWS_MAX - 1;
    // La riga finale ha sopra il filetto dell'ultimo evento.
    const int16_t rowsLimit = all ? limit : limit - kOthersHeight - kSeparator;
    out.rowCount = 0;
    out.highlighted = 0;
    out.listBottom = top;
    bool highlightFound = false;
    for (uint8_t i = 0; i < list.count && out.rowCount < maxRows; ++i) {
      const event_store::Event& e = list.events[i];
      if (event_view::isConcluded(e.allDay, e.startMin, e.endMin, refMin)) {
        continue;
      }
      // Il primo con un orario: in corso o il prossimo (§6.4).
      const bool timed = !e.allDay && !(e.startMin == kOutsideDay && e.endMin == kOutsideDay);
      const bool highlight = refMin >= 0 && timed && !highlightFound;
      Row& row = out.rows[out.rowCount];
      const int16_t rowTop = out.rowCount == 0 ? top : out.listBottom + kSeparator;
      layoutRow(row, e, highlight, rowTop, width);
      if (row.top + row.height > rowsLimit) {
        break;
      }
      ++out.rowCount;
      out.listBottom = row.top + row.height;
      if (highlight) {
        highlightFound = true;
        out.highlighted = out.rowCount;
      }
    }
    if (all && out.rowCount == out.remaining) {
      break;
    }
  }

  const uint16_t others = static_cast<uint16_t>(out.remaining - out.rowCount);
  // Filetto tra due righe, tranne accanto alla fascia nera.
  for (uint8_t i = 0; i < out.rowCount; ++i) {
    const bool last = i + 1 == out.rowCount;
    out.rows[i].separator = !out.rows[i].highlighted &&
                            (last ? others > 0 : !out.rows[i + 1].highlighted);
  }
  if (others > 0) {
    char text[kTextSize];
    if (others == 1) {
      snprintf(text, sizeof(text), "e un altro impegno");
    } else {
      snprintf(text, sizeof(text), "e altri %u impegni", static_cast<unsigned>(others));
    }
    const int16_t y = out.rowCount == 0 ? top : out.listBottom + kSeparator;
    setText(out.others, y + kOthersBaseline, text);
    out.listBottom = y + kOthersHeight;
  }
}

// L'a capo è scritto qui, per avere due righe equilibrate. Solo "Nessun evento
// oggi" sta su una riga: misura 414 px sui 416 della zona sicura.
struct Message {
  const char* first;
  const char* second;  // nullptr: una riga sola
};
constexpr Message kNotLinked = {"Calendario", "non collegato"};
constexpr Message kNotAvailable = {"Eventi non", "disponibili"};
constexpr Message kNoEvents = {"Nessun evento oggi", nullptr};
constexpr Message kNoMoreEvents = {"Nessun altro", "evento oggi"};

// Messaggio al posto degli eventi, centrato in verticale (§6.6).
void layoutMessage(Layout& out, const Message& message, int16_t top, int16_t limit) {
  out.messageLines = message.second == nullptr ? 1 : 2;
  const int16_t y = top + (limit - top - out.messageLines * kMessageLine) / 2;
  setText(out.message[0], y + kMessageBaseline, message.first);
  if (message.second != nullptr) {
    setText(out.message[1], y + kMessageLine + kMessageBaseline, message.second);
  }
}

// Eventi della lista non ancora conclusi, compresi quelli che la risposta ha
// solo contato.
uint16_t countRemaining(const event_store::List& list, int16_t refMin) {
  uint16_t concluded = 0;
  for (uint8_t i = 0; i < list.count; ++i) {
    const event_store::Event& e = list.events[i];
    if (event_view::isConcluded(e.allDay, e.startMin, e.endMin, refMin)) {
      ++concluded;
    }
  }
  return static_cast<uint16_t>(list.total - concluded);
}

}  // namespace

void compute(Layout& out, const Input& in, int16_t width, int16_t height) {
  memset(&out, 0, sizeof(out));
  // Senza ora di riferimento vale solo la lista appena ricevuta: dopo un
  // errore non si può dire di che giorno sia.
  const bool listValid =
      in.linked && (in.referenceS != 0 ? event_store::isValidFor(*in.list, in.referenceS)
                                       : in.lastOk && event_source::isValidDate(in.list->date));
  layoutDate(out, in, listValid);
  out.ruleTop = layoutWeather(out, in, kDateHeight + kDateGap, width);

  const int16_t top = out.ruleTop + kRuleHeight;
  out.listLimit = layoutFooter(out, in, listValid, width, height);
  out.listBottom = top;

  const Message* message = nullptr;
  if (!in.linked) {
    message = &kNotLinked;
  } else if (!listValid) {
    message = &kNotAvailable;
  } else if (in.list->total == 0) {
    message = &kNoEvents;
  } else {
    const int16_t refMin = event_source::referenceMinute(in.referenceS);
    out.remaining = countRemaining(*in.list, refMin);
    if (out.remaining > 0) {
      layoutRows(out, *in.list, refMin, top, out.listLimit, width);
      return;
    }
    message = &kNoMoreEvents;
  }
  layoutMessage(out, *message, top, out.listLimit);
}

}  // namespace day_layout
