// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "self_check_day.h"

#ifdef ALMANACCO_FAST_CYCLE

#include <Arduino.h>

#include <string.h>

#include <initializer_list>
#include <memory>
#include <new>

#include "day_layout.h"
#include "event_source.h"
#include "event_store.h"
#include "event_view.h"
#include "fonts/fonts.h"
#include "text_encoding.h"
#include "text_layout.h"
#include "weather_summary.h"

namespace self_check {

namespace {

using event_source::kOutsideDay;

int* g_ok = nullptr;
int* g_errors = nullptr;

// Testo a un byte in UTF-8, per la seriale: Latin-1 e "…".
String readable(const char* encoded) {
  String out;
  for (; *encoded != '\0'; ++encoded) {
    const uint8_t c = static_cast<uint8_t>(*encoded);
    if (*encoded == text_encoding::kEllipsis) {
      out += "…";
    } else if (c < 0x80) {
      out += *encoded;
    } else if (c >= 0xA0) {
      out += static_cast<char>(0xC0 | (c >> 6));
      out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
      out += "<";
      out += String(static_cast<unsigned>(c));
      out += ">";
    }
  }
  return out;
}

void report(const char* group, const char* name, const char* got, const char* expected) {
  const bool pass = strcmp(got, expected) == 0;
  ++*(pass ? g_ok : g_errors);
  Serial.printf("Verifica %s (%s): %s, atteso %s: %s\n", group, name, got, expected,
                pass ? "OK" : "ERRORE");
}

void report(const char* group, const char* name, const String& got, const char* expected) {
  report(group, name, got.c_str(), expected);
}

// Istanti UTC, calcolati con `date -u`.
constexpr int64_t kHourS = 3600;
constexpr int64_t kDec29 = 1798498800;  // 29/12/2026 00:00 CET
constexpr int64_t kJan1 = 1798758000;   // 01/01/2027 00:00 CET

// Titoli di prova: su due righe, e più lungo di due righe.
constexpr const char* kTwoLines = "Colloquio con le maestre di Giulia a scuola";
constexpr const char* kTooLong = "Riunione con il commercialista per la dichiarazione annuale";

// Tutto sullo heap: allo stack di setup() serve lo spazio.
struct Bench {
  event_store::List list;
  day_layout::Layout layout;
  day_layout::Input in;
};
Bench* g = nullptr;

struct Slot {
  bool allDay;
  int16_t startMin;
  int16_t endMin;
};

// Prepara una giornata del 29/12/2026 con una riga di condizioni.
void reset(int hour) {
  memset(&g->list, 0, sizeof(g->list));
  g->in = {};
  g->in.referenceS = kDec29 + hour * kHourS;
  g->in.linked = true;
  g->in.list = &g->list;
  g->in.lastOk = true;
  g->in.hasUpdate = true;
  g->in.lastUpdateS = g->in.referenceS;
  g->in.hasPlace = true;
  weather_summary::DayTexts& w = g->in.weather;
  w.available = true;
  w.count = 1;
  snprintf(w.condition[0], sizeof(w.condition[0]), "pioggia alle 17");
  snprintf(w.temps, sizeof(w.temps), "Min 3°, max 11°");
  snprintf(w.rain, sizeof(w.rain), "Pioggia fino al 70%%");
  snprintf(w.source, sizeof(w.source), "da Open-Meteo");
}

// Tre condizioni che non stanno su una riga; temperature e pioggia su due.
void setLongWeather() {
  weather_summary::DayTexts& w = g->in.weather;
  w.count = 3;
  snprintf(w.condition[0], sizeof(w.condition[0]), "temporale alle 17");
  snprintf(w.condition[1], sizeof(w.condition[1]), "neve moderata alle 21");
  snprintf(w.condition[2], sizeof(w.condition[2]), "nebbia molto fitta alle 23");
  snprintf(w.temps, sizeof(w.temps), "Min -10°, max -2°");
  snprintf(w.rain, sizeof(w.rain), "Pioggia o neve fino al 100%%");
}

void addEvent(const Slot& s, const char* title) {
  event_store::Event& e = g->list.events[g->list.count++];
  e.allDay = s.allDay;
  e.startMin = s.startMin;
  e.endMin = s.endMin;
  text_encoding::encodeTitle(e.title, sizeof(e.title), title, EVENT_STORED_TITLE_CHARS);
  g->list.total = g->list.count;
  snprintf(g->list.date, sizeof(g->list.date), "2026-12-29");
}

void setEvents(std::initializer_list<Slot> slots, const char* title = "Prova") {
  g->list.count = 0;
  g->list.total = 0;
  snprintf(g->list.date, sizeof(g->list.date), "2026-12-29");
  for (const Slot& s : slots) {
    addEvent(s, title);
  }
}

void setManyEvents(uint8_t count, const char* title) {
  setEvents({});
  for (uint8_t i = 0; i < count; ++i) {
    addEvent({false, 1200, 1260}, title);
  }
}

void compute() {
  day_layout::compute(g->layout, g->in);
}

// "6 mostrati, e altri 2 impegni".
String shownText() {
  compute();
  String out(static_cast<unsigned>(g->layout.rowCount));
  out += " mostrati, ";
  out += g->layout.others.text[0] != '\0' ? readable(g->layout.others.text) : String("tutti");
  if (g->layout.listBottom > g->layout.listLimit) {
    out += ", FUORI SPAZIO";
  }
  return out;
}

// Orario della riga evidenziata, o "nessuna fascia".
String highlightText() {
  compute();
  const uint8_t n = g->layout.highlighted;
  return n == 0 ? String("nessuna fascia") : readable(g->layout.rows[n - 1].time[0].text);
}

String messageText() {
  compute();
  if (g->layout.messageLines == 0) {
    return "elenco";
  }
  String out = readable(g->layout.message[0].text);
  if (g->layout.messageLines > 1) {
    out += " ";
    out += readable(g->layout.message[1].text);
  }
  return out;
}

// --- Codifica (§4.2) ----------------------------------------------------------

void runEncodingCases() {
  struct Case {
    const char* text;
    const char* expected;  // come lo ritraduce readable()
  };
  static constexpr Case kCases[] = {
      {"Perché Niccolò", "Perché Niccolò"},
      {"L’ora", "L<146>ora"},  // 146 è ’ nella codifica interna
      {"Jovanović", "Jovanovic"},
      {"Festa 🎉 di Anna", "Festa di Anna"},
      {"🎂", "(senza titolo)"},
      {"Где", "???"},
      // Accenti scritti come carattere a parte.
      {"Niccolo\xCC\x80", "Niccolò"},
      {"c\xCC\x81", "c"},
      // Casi aggiunti.
      {"", "(senza titolo)"},
      {"🎂 Festa di Niccolò 🎉", "Festa di Niccolò"},
      {"a\xFF\xE2\x82", "a??"},
      {"bed\xE2\x80\x91\xE2\x80\x89x", "bed- x"},
  };
  char out[EVENT_STORED_TITLE_CHARS + 1];
  for (const Case& c : kCases) {
    text_encoding::encodeTitle(out, sizeof(out), c.text, EVENT_STORED_TITLE_CHARS);
    report("titolo", c.text, readable(out), c.expected);
  }
  char title[62];
  memset(title, 'x', sizeof(title));
  title[61] = '\0';
  for (int length : {60, 61}) {
    title[60] = length == 60 ? '\0' : 'x';
    title[length] = '\0';
    const size_t n = text_encoding::encodeTitle(out, sizeof(out), title, EVENT_STORED_TITLE_CHARS);
    char got[32];
    snprintf(got, sizeof(got), "%u, %s", static_cast<unsigned>(n),
             out[n - 1] == text_encoding::kEllipsis ? "tagliato" : "intero");
    report("titolo", length == 60 ? "60 caratteri" : "61 caratteri", got,
           length == 60 ? "60, intero" : "60, tagliato");
  }
}

// --- Titoli (§6.3) --------------------------------------------------------------

void runTitleCases() {
  char longWord[EVENT_STORED_TITLE_CHARS + 1];
  memset(longWord, 'm', sizeof(longWord) - 1);
  longWord[sizeof(longWord) - 1] = '\0';
  struct Case {
    const char* name;
    const char* title;
    const char* expected;
  };
  const Case cases[] = {{"corto", "Dentista", "1 riga, intero"},
                        {"di due righe", kTwoLines, "2 righe, intero"},
                        {"molto lungo", kTooLong, "2 righe, tagliato"},
                        {"una parola lunghissima", longWord, "2 righe, tagliato"}};
  for (const Case& c : cases) {
    // Riga evidenziata e riga normale: hanno font diversi.
    reset(8);
    setEvents({{false, 540, 600}, {false, 600, 660}}, c.title);
    compute();
    for (uint8_t i = 0; i < 2; ++i) {
      const day_layout::Row& row = g->layout.rows[i];
      const GFXfont& font = row.highlighted ? fonts::evento_forte_25 : fonts::evento_25;
      bool fits = true;
      for (uint8_t k = 0; k < row.titleLines; ++k) {
        fits = fits && text_layout::width(font, row.title[k].text) <= 318;
      }
      const char* last = row.title[row.titleLines - 1].text;
      const bool cut = last[strlen(last) - 1] == text_encoding::kEllipsis;
      char got[48];
      snprintf(got, sizeof(got), "%s, %s%s", row.titleLines == 1 ? "1 riga" : "2 righe",
               cut ? "tagliato" : "intero", fits ? "" : ", TROPPO LARGO");
      report(i == 0 ? "titolo evidenziato" : "titolo su righe", c.name, got, c.expected);
    }
  }
}

// --- Eventi conclusi ed evidenziati (§6.4) -------------------------------------------

// Posizioni degli eventi non conclusi, per esempio "2,3,4".
String remainingText(int16_t refMin) {
  String out;
  for (uint8_t i = 0; i < g->list.count; ++i) {
    const event_store::Event& e = g->list.events[i];
    if (!event_view::isConcluded(e.allDay, e.startMin, e.endMin, refMin)) {
      if (out.length() > 0) {
        out += ",";
      }
      out += String(static_cast<unsigned>(i));
    }
  }
  return out;
}

void runEventCases() {
  // Casi della v0.4.
  reset(11);
  setEvents({{false, 540, 600}, {false, 600, 660}, {false, 540, 720}, {false, 660, 720},
             {false, 930, 975}});
  report("eventi conclusi", "riferimento 11:00", remainingText(660), "2,3,4");
  report("eventi conclusi", "senza riferimento", remainingText(-1), "0,1,2,3,4");
  setEvents({{true, kOutsideDay, kOutsideDay}, {false, 540, kOutsideDay}, {false, 540, 1440}});
  report("eventi conclusi", "tutto il giorno, fine domani, fine 24:00", remainingText(660),
         "0,1,2");
  setEvents({{false, 630, 630}, {false, 660, 660}});
  report("eventi conclusi", "durata zero 10:30 e 11:00", remainingText(660), "1");

  struct Case {
    const char* name;
    int hour;
    const char* expected;
  };
  static constexpr Case kCases[] = {{"riferimento 15:00", 15, "15:30"},
                                    {"riferimento 16:00, in corso", 16, "15:30"},
                                    {"riferimento 17:00, il primo e' concluso", 17, "17:00"}};
  for (const Case& c : kCases) {
    reset(c.hour);
    setEvents({{false, 930, 975}, {false, 1020, 1050}});
    report("evidenziato", c.name, highlightText(), c.expected);
  }
  reset(8);
  setEvents({{true, kOutsideDay, kOutsideDay}, {false, kOutsideDay, kOutsideDay}});
  report("evidenziato", "solo tutto il giorno", highlightText(), "nessuna fascia");
  reset(8);
  setEvents({{false, 930, 975}});
  g->in.referenceS = 0;
  report("evidenziato", "ora di riferimento assente", highlightText(), "nessuna fascia");
  report("data", "ora di riferimento assente", readable(g->layout.date.text),
         "Martedì 29 dicembre");  // aggiunto

  struct TimeCase {
    int16_t start;
    int16_t end;
    const char* expected;
  };
  static constexpr TimeCase kTimes[] = {{540, 600, "09:00 / 10:00"},
                                        {540, 540, "09:00 / "},
                                        {kOutsideDay, 660, "fino alle / 11:00"},
                                        {1260, kOutsideDay, "21:00 / in poi"},
                                        {kOutsideDay, kOutsideDay, "Tutto il / giorno"},
                                        {1260, 1440, "21:00 / 24:00"}};
  for (const TimeCase& c : kTimes) {
    reset(8);
    setEvents({{false, c.start, c.end}});
    compute();
    String got = readable(g->layout.rows[0].time[0].text);
    got += " / ";
    got += readable(g->layout.rows[0].time[1].text);
    report("orario", c.expected, got, c.expected);
  }
}

// --- Quanti eventi (§6.5) ------------------------------------------------------------

void runCountCases() {
  reset(8);
  setManyEvents(7, kTwoLines);
  report("elenco", "7 eventi su due righe", shownText(), "7 mostrati, tutti");
  setManyEvents(8, kTwoLines);
  report("elenco", "8 eventi su due righe", shownText(), "6 mostrati, e altri 2 impegni");
  setLongWeather();
  setManyEvents(7, kTwoLines);
  report("elenco", "7 eventi, spazio insufficiente", shownText(), "5 mostrati, e altri 2 impegni");
  // L'avviso toglie 24 px: senza, i 6 eventi ci starebbero tutti.
  g->list.ignored = 1;
  setManyEvents(6, kTwoLines);
  report("elenco", "uno solo non mostrato", shownText(), "5 mostrati, e un altro impegno");
  setManyEvents(13, kTwoLines);
  report("elenco", "13 eventi, meteo lungo, un avviso", shownText(),
         "5 mostrati, e altri 8 impegni");
  report("avviso", "un calendario", readable(g->layout.notice.text),
         "Attenzione: 1 calendario non letto");  // aggiunto
  g->in.codeRejected = true;
  compute();
  report("avviso", "codice rifiutato prima", readable(g->layout.notice.text),
         "Codice del calendario rifiutato: premi RESET");  // aggiunto

  reset(11);
  setEvents({{false, 480, 540}, {false, 480, 540}});
  while (g->list.count < EVENTS_MAX_COUNT) {
    addEvent({false, 720, 780}, "Prova");
  }
  g->list.total = 23;
  report("elenco", "totale 23, 20 ricevuti, 2 conclusi", shownText(),
         "6 mostrati, e altri 15 impegni");
}

// --- Messaggi e lista conservata (§5, §6.6) --------------------------------------------

void runMessageCases() {
  reset(23);
  setEvents({{false, 540, 600}});
  report("giornata", "riferimento 23:00, evento 09:00-10:00", messageText(),
         "Nessun altro evento oggi");
  g->in.referenceS = kDec29 + 9 * kHourS;
  report("giornata", "evento ancora da mostrare", messageText(), "elenco");
  setEvents({});
  report("giornata", "nessun evento", messageText(), "Nessun evento oggi");
  g->in.linked = false;
  report("giornata", "calendario non collegato", messageText(), "Calendario non collegato");

  for (int hour : {23, 24}) {
    reset(hour);
    setEvents({{true, kOutsideDay, kOutsideDay}});
    g->in.lastOk = false;
    report("lista in memoria dopo un errore", hour == 23 ? "29/12 23:00" : "30/12 00:00",
           messageText(), hour == 23 ? "elenco" : "Eventi non disponibili");
  }
  // Aggiunti: senza ora di riferimento vale solo una lista appena ricevuta.
  reset(8);
  setEvents({{true, kOutsideDay, kOutsideDay}});
  g->in.referenceS = 0;
  report("lista senza ora", "appena ricevuta", messageText(), "elenco");
  g->in.lastOk = false;
  report("lista senza ora", "dopo un errore", messageText(), "Eventi non disponibili");
  report("data", "ora mai arrivata, dopo un errore", readable(g->layout.date.text),
         "Ora non disponibile");
}

// --- Riga di aggiornamento (§6.7) --------------------------------------------------------

void runUpdateCases() {
  struct Case {
    const char* name;
    bool ok;
    bool hasUpdate;
    int64_t updateS;
    int64_t referenceS;
    const char* expected;
  };
  static constexpr int64_t kRef = kDec29 + 15 * kHourS;
  static constexpr Case kCases[] = {
      {"riuscito", true, true, kRef + 40, kRef, "Aggiornato alle 15:00"},
      {"oggi", false, true, kDec29 + 14 * kHourS, kRef, "Non aggiornato dalle 14:00"},
      {"ieri", false, true, kDec29 - kHourS, kRef,
       "Non aggiornato da ieri alle 23:00"},
      {"tre giorni fa", false, true, kDec29 - 49 * kHourS, kRef,
       "Non aggiornato dal 26/12 alle 23:00"},
      {"mai", false, false, 0, kRef, "Mai aggiornato"},
      {"ora mai sincronizzata", true, true, 0, 0, "Ora non disponibile"},
      {"31/12, riferimento 01/01", false, true, kJan1 - kHourS, kJan1,
       "Non aggiornato da ieri alle 23:00"},
  };
  for (const Case& c : kCases) {
    reset(8);
    g->in.lastOk = c.ok;
    g->in.hasUpdate = c.hasUpdate;
    g->in.lastUpdateS = c.updateS;
    g->in.referenceS = c.referenceS;
    compute();
    report("aggiornamento", c.name, readable(g->layout.update.text), c.expected);
  }

  // Nome e versione stanno sulla stessa riga anche con il testo più lungo.
  reset(8);
  g->in.lastOk = false;
  g->in.lastUpdateS = kDec29 - 49 * kHourS;
  compute();
  const int16_t gap = g->layout.versionX -
                      text_layout::width(fonts::piccolo_17, g->layout.update.text);
  char name[88];
  snprintf(name, sizeof(name), "%s, spazio %d px", g->layout.version.text, gap);
  report("riga in fondo", name, gap >= 16 ? "ci sta" : "troppo larga", "ci sta");
}

// --- Meteo e data (§4.3, §6.1, §6.2) --------------------------------------------------------

weather_summary::Worst worst(uint8_t level, uint8_t hour) {
  return {true, level, 0, hour, false};
}

void runWeatherTextCases() {
  using weather_summary::Fog;
  using weather_summary::Sky;
  using weather_summary::Snow;
  using weather_summary::Summary;
  const auto rain = [](uint8_t hour) { return worst(static_cast<uint8_t>(Sky::kRain), hour); };
  struct HourCase {
    uint8_t hour;
    const char* expected;
  };
  static constexpr HourCase kHours[] = {{17, "pioggia alle 17"},
                                        {9, "pioggia alle 9"},
                                        {1, "pioggia all'1"},
                                        {0, "pioggia a mezzanotte"}};
  for (const HourCase& c : kHours) {
    Summary s = {};
    s.available = true;
    s.sky = rain(c.hour);
    report("ora del meteo", c.expected, weather_summary::buildDayTexts(s, nullptr).condition[0],
           c.expected);
  }

  static constexpr const char* kIconNames[] = {"thunderstorm", "sleet",  "snow",
                                               "rain",         "sprinkle", "fog",
                                               "cloudy",       "day-cloudy", "day-sunny"};
  const auto icon = [&](const char* name, const Summary& s, const char* expected) {
    const weather_summary::DayTexts t = weather_summary::buildDayTexts(s, nullptr);
    report("icona", name, kIconNames[static_cast<uint8_t>(t.icon)], expected);
  };
  Summary s = {};
  s.available = true;
  s.sky = rain(17);
  s.fog = worst(static_cast<uint8_t>(Fog::kDense), 21);
  icon("pioggia e nebbia", s, "rain");
  s.fog = {};
  s.sky = worst(static_cast<uint8_t>(Sky::kThunderstorm), 17);
  s.snow = worst(static_cast<uint8_t>(Snow::kHeavy), 21);
  icon("temporale e neve", s, "thunderstorm");
  s.sky = worst(static_cast<uint8_t>(Sky::kClear), 8);
  s.snow = {};
  icon("sereno", s, "day-sunny");
  s.fog = worst(static_cast<uint8_t>(Fog::kFog), 21);
  icon("solo nebbia", s, "fog");

  // Aggiunti: come si dispone il testo nel blocco.
  reset(8);
  compute();
  report("blocco del meteo", "su una riga", readable(g->layout.detail[0].text),
         "Min 3°, max 11°. Pioggia fino al 70%");
  setLongWeather();
  compute();
  char got[24];
  snprintf(got, sizeof(got), "%u + %u righe", static_cast<unsigned>(g->layout.conditionCount),
           static_cast<unsigned>(g->layout.detailCount));
  report("blocco del meteo", "tre condizioni", got, "3 + 2 righe");

  // Data più larga dell'anno: tutti i giorni del 2026 e del 2027, a mezzogiorno.
  int16_t widest = 0;
  char widestText[day_layout::kTextSize] = "";
  setEvents({});
  g->in.hasPlace = false;
  for (int day = 0; day < 730; ++day) {
    g->in.referenceS = kJan1 + (day - 365) * 24 * kHourS + 12 * kHourS;
    compute();
    const int16_t w = text_layout::width(fonts::titolo_36, g->layout.date.text);
    if (w > widest) {
      widest = w;
      strcpy(widestText, g->layout.date.text);
    }
  }
  String name = readable(widestText);
  name += ", ";
  name += String(static_cast<int>(widest));
  name += " px";
  report("data piu' larga", name.c_str(), widest <= SAFE_WIDTH ? "ci sta" : "troppo larga",
         "ci sta");
}

}  // namespace

void runDayCases(int* ok, int* errors) {
  g_ok = ok;
  g_errors = errors;
  std::unique_ptr<Bench> bench(new (std::nothrow) Bench());
  if (!bench) {
    report("giornata", "memoria", "esaurita", "disponibile");
    return;
  }
  g = bench.get();
  runEncodingCases();
  runTitleCases();
  runEventCases();
  runCountCases();
  runMessageCases();
  runUpdateCases();
  runWeatherTextCases();
  g = nullptr;
}

}  // namespace self_check

#endif  // ALMANACCO_FAST_CYCLE
