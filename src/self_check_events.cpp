// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "self_check_events.h"

#ifdef ALMANACCO_FAST_CYCLE

#include <Arduino.h>

#include <string.h>

#include <initializer_list>
#include <memory>
#include <new>

#include "calendar_code.h"
#include "event_source.h"
#include "event_source_google.h"
#include "event_view.h"
#include "http_reader.h"

namespace self_check {

namespace {

using event_source::Error;
using event_source::Event;
using event_source::EventList;
using event_source::kOutsideDay;

int* g_ok = nullptr;
int* g_errors = nullptr;

void report(const char* group, const char* name, const char* got, const char* expected, bool pass) {
  ++*(pass ? g_ok : g_errors);
  Serial.printf("Verifica %s (%s): %s; atteso %s: %s\n", group, name, got, expected,
                pass ? "OK" : "ERRORE");
}

void reportText(const char* group, const char* name, const char* got, const char* expected) {
  report(group, name, got, expected, strcmp(got, expected) == 0);
}

const char* errorText(Error e) {
  static char text[32];
  event_source::formatError(text, sizeof(text), e, 0);
  return e == Error::kNone ? "accettata" : text;
}

// --- Data richiesta -----------------------------------------------------------

void runDateCases() {
  struct Case {
    const char* name;
    int64_t referenceS;
    const char* expected;
    int16_t expectedMinute;
  };
  // L'orologio non entra nel calcolo: è proprio ciò che si verifica. Per il
  // primo caso segnerebbe 27/12/2026 23:59:52, per il secondo 23:00:35.
  static constexpr Case kCases[] = {
      {"riferimento 28/12 00:00", 1798412400, "2026-12-28", 0},      // 27/12 23:00 UTC
      {"riferimento 28/12 23:00", 1798495200, "2026-12-28", 23 * 60},  // 28/12 22:00 UTC
      {"ora legale, 01/07/2027 00:00", 1814392800, "2027-07-01", 0},  // aggiunto: 30/06 22:00 UTC
      {"senza riferimento", 0, "", -1},                                // aggiunto
  };
  for (const Case& c : kCases) {
    char date[event_source::kDateSize];
    event_source::requestDate(c.referenceS, date);
    const bool pass = strcmp(date, c.expected) == 0 &&
                      event_source::referenceMinute(c.referenceS) == c.expectedMinute;
    report("data richiesta", c.name, date, c.expected, pass);
  }
}

// --- Codice unico -------------------------------------------------------------

#define TEST_KEY "0123456789abcdef0123456789abcdef"
#define TEST_URL "https://script.google.com/macros/s/PROVA_abc-123/exec"

const char* codeText(calendar_code::Error e) {
  switch (e) {
    case calendar_code::Error::kNone: return "accettato";
    case calendar_code::Error::kMissingKey: return "manca la chiave";
    case calendar_code::Error::kTestUrl: return "indirizzo di prova";
    case calendar_code::Error::kInvalid: return "non valido";
  }
  return "?";
}

void runCodeCases() {
  using CodeError = calendar_code::Error;
  struct Case {
    const char* name;
    const char* text;
    CodeError expected;
  };
  static const Case kCases[] = {
      {"valido", TEST_URL "#" TEST_KEY, CodeError::kNone},
      {"spazi e a capo ai bordi", " \r\n\t" TEST_URL "#" TEST_KEY " \r\n", CodeError::kNone},
      {"senza #", TEST_URL, CodeError::kMissingKey},
      {"chiave vuota", TEST_URL "#", CodeError::kMissingKey},
      {"chiave di 31 caratteri", TEST_URL "#0123456789abcdef0123456789abcde", CodeError::kInvalid},
      {"URL /dev", "https://script.google.com/macros/s/PROVA/dev#" TEST_KEY, CodeError::kTestUrl},
      {"http", "http://script.google.com/macros/s/PROVA/exec#" TEST_KEY, CodeError::kInvalid},
      {"host script.google.com.example.org",
       "https://script.google.com.example.org/macros/s/PROVA/exec#" TEST_KEY, CodeError::kInvalid},
      // Casi aggiunti.
      {"nome utente nell'URL", "https://script.google.com@example.org/macros/s/PROVA/exec#" TEST_KEY,
       CodeError::kInvalid},
      {"chiave maiuscola", TEST_URL "#0123456789ABCDEF0123456789ABCDEF", CodeError::kInvalid},
      {"due #", TEST_URL "##" TEST_KEY, CodeError::kInvalid},
      {"a capo nell'URL", "https://script.google.com/macros/s/PRO\r\nVA/exec#" TEST_KEY,
       CodeError::kInvalid},
      {"senza identificativo", "https://script.google.com/macros/s//exec#" TEST_KEY,
       CodeError::kInvalid},
  };
  for (const Case& c : kCases) {
    const calendar_code::Parsed p = calendar_code::parse(c.text);
    bool pass = p.error == c.expected;
    if (p.error == CodeError::kNone) {
      pass = pass && strcmp(p.url, TEST_URL) == 0 && strcmp(p.key, TEST_KEY) == 0;
    }
    report("codice unico", c.name, codeText(p.error), codeText(c.expected), pass);
  }
  // Aggiunto: oltre la lunghezza massima.
  String text = "https://script.google.com/macros/s/";
  while (text.length() < CALENDAR_CODE_MAX_LEN) {
    text += 'a';
  }
  text += "/exec#" TEST_KEY;
  const CodeError e = calendar_code::parse(text.c_str()).error;
  report("codice unico", "troppo lungo", codeText(e), "non valido", e == CodeError::kInvalid);
}

// --- Reindirizzamento -----------------------------------------------------------

void runRedirectCases() {
  struct Case {
    const char* location;
    Error expected;
  };
  static const Case kCases[] = {
      {"https://script.googleusercontent.com/macros/echo?lib=a&k=b", Error::kNone},
      {"http://script.googleusercontent.com/macros/echo", Error::kInvalidResponse},
      {"https://script.googleusercontent.com.example.org/macros/echo", Error::kInvalidResponse},
      {"https://accounts.google.com/ServiceLogin", Error::kAccessDenied},
      // Casi aggiunti.
      {"https://script.googleusercontent.com:8443/x", Error::kInvalidResponse},
      {"https://script.googleusercontent.com@example.org/x", Error::kInvalidResponse},
      {"https://script.googleusercontent.com/a b", Error::kInvalidResponse},
      {"/macros/echo", Error::kInvalidResponse},
      {"", Error::kInvalidResponse},
  };
  for (const Case& c : kCases) {
    const char* path = nullptr;
    const Error e = event_source_google::checkRedirect(c.location, &path);
    char expected[32];
    snprintf(expected, sizeof(expected), "%s", errorText(c.expected));
    const bool pathOk = e == Error::kNone
                            ? path != nullptr && strcmp(path, "/macros/echo?lib=a&k=b") == 0
                            : path == nullptr;
    report("destinazione", c.location, errorText(e), expected, e == c.expected && pathOk);
  }
}

// --- Risposta dello script --------------------------------------------------------

constexpr const char* kSample =
    "{\"v\":1,\"ok\":true,\"data\":\"2026-12-28\",\"totale\":3,\"ignorati\":0,\"eventi\":["
    "{\"t\":\"Compleanno di Niccol\xC3\xB2\",\"g\":true,\"i\":null,\"f\":null},"
    "{\"t\":\"Trasferta\",\"g\":false,\"i\":null,\"f\":\"11:00\"},"
    "{\"t\":\"Dentista\",\"g\":false,\"i\":\"15:30\",\"f\":\"16:15\"}]}";

String response(unsigned total, unsigned count, const char* event) {
  String s = "{\"v\":1,\"ok\":true,\"data\":\"2026-12-28\",\"totale\":";
  s += total;
  s += ",\"ignorati\":0,\"eventi\":[";
  for (unsigned i = 0; i < count; ++i) {
    if (i > 0) s += ',';
    s += event;
  }
  s += "]}";
  return s;
}

void runResponseCases() {
  constexpr const char* kPlain = "{\"t\":\"A\",\"g\":false,\"i\":\"09:00\",\"f\":\"10:00\"}";
  EventList& list = event_source::sharedList();
  const auto parse = [&](const String& body, const char* date = "2026-12-28") {
    return event_source_google::parseResponse(body.c_str(), body.length(), date, list);
  };

  Error e = parse(kSample);
  const Event* ev = list.events;
  bool pass = e == Error::kNone && list.count == 3 && list.total == 3 && list.ignored == 0 &&
              strcmp(list.date, "2026-12-28") == 0 && ev[0].allDay &&
              strcmp(ev[0].title, "Compleanno di Niccol\xC3\xB2") == 0 && !ev[1].allDay &&
              ev[1].startMin == kOutsideDay && ev[1].endMin == 660 && ev[2].startMin == 930 &&
              ev[2].endMin == 975;
  report("risposta", "esempio del par. 3.4", errorText(e), "3 eventi", pass);

  e = parse(response(0, 0, ""));
  report("risposta", "zero eventi", errorText(e), "lista vuota",
         e == Error::kNone && list.count == 0 && list.total == 0);

  e = parse(response(23, 20, kPlain));
  report("risposta", "totale 23 con 20 eventi", errorText(e), "20 presenti, totale 23",
         e == Error::kNone && list.count == 20 && list.total == 23);

  e = parse(response(1, 1, "{\"t\":\"A\",\"g\":false,\"i\":\"21:00\",\"f\":\"24:00\"}"));
  report("risposta", "fine 24:00", errorText(e), "1440 minuti",
         e == Error::kNone && list.events[0].endMin == 1440);

  // Aggiunto: risposta senza data richiesta, vale quella dello script.
  e = parse(kSample, nullptr);
  report("risposta", "senza data richiesta", errorText(e), "accettata", e == Error::kNone);

  String sample = kSample;
  String title81;
  for (int i = 0; i < 81; ++i) {
    title81 += "\xC3\xA8";
  }
  String title80 = title81.substring(2);
  const auto titled = [&](const String& t) {
    return response(1, 1, (String("{\"t\":\"") + t + "\",\"g\":true,\"i\":null,\"f\":null}").c_str());
  };
  struct Case {
    const char* name;
    String body;
    Error expected;
  };
  const Case cases[] = {
      {"errore chiave", "{\"v\":1,\"ok\":false,\"errore\":\"chiave\"}", Error::kWrongKey},
      {"pagina HTML", "<!DOCTYPE html><html><body>Errore</body></html>", Error::kInvalidResponse},
      {"JSON troncato", sample.substring(0, sample.length() - 20), Error::kInvalidResponse},
      {"versione 2", "{\"v\":2,\"ok\":true}", Error::kInvalidResponse},
      {"21 eventi", response(21, 21, kPlain), Error::kInvalidResponse},
      {"orario 25:00", response(1, 1, "{\"t\":\"A\",\"g\":false,\"i\":\"25:00\",\"f\":null}"),
       Error::kInvalidResponse},
      // Casi aggiunti.
      {"errore interno", "{\"v\":1,\"ok\":false,\"errore\":\"interno\"}", Error::kScriptInternal},
      {"errore data", "{\"v\":1,\"ok\":false,\"errore\":\"data\"}", Error::kScriptOther},
      {"errore sconosciuto", "{\"v\":1,\"ok\":false,\"errore\":\"boh\"}", Error::kInvalidResponse},
      {"corpo vuoto", "", Error::kInvalidResponse},
      {"totale diverso dall'elenco", response(3, 2, kPlain), Error::kInvalidResponse},
      {"inizio 24:00", response(1, 1, "{\"t\":\"A\",\"g\":false,\"i\":\"24:00\",\"f\":null}"),
       Error::kInvalidResponse},
      {"campo f assente", response(1, 1, "{\"t\":\"A\",\"g\":false,\"i\":\"09:00\"}"),
       Error::kInvalidResponse},
      {"titolo numerico", response(1, 1, "{\"t\":5,\"g\":true,\"i\":null,\"f\":null}"),
       Error::kInvalidResponse},
      {"titolo di 80 caratteri accentati", titled(title80), Error::kNone},
      {"titolo di 81 caratteri", titled(title81), Error::kInvalidResponse},
      {"titolo UTF-8 non valido", titled("a\xC3"), Error::kInvalidResponse},
  };
  for (const Case& c : cases) {
    e = parse(c.body);
    char expected[32];
    snprintf(expected, sizeof(expected), "%s", errorText(c.expected));
    report("risposta", c.name, errorText(e), expected, e == c.expected);
  }

  e = parse(kSample, "2026-12-29");
  report("risposta", "data diversa", errorText(e), "data diversa", e == Error::kWrongDate);
}

// --- Lettura HTTP (aggiunte) --------------------------------------------------------

void runHttpCases() {
  struct Case {
    const char* name;
    const char* raw;
    bool closed;  // la connessione si chiude dopo i dati
    bool expectedDone;
    int expectedStatus;
    const char* expectedBody;
  };
  static const Case kCases[] = {
      {"lunghezza dichiarata", "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nciao!", false, true, 200,
       "ciao!"},
      {"a blocchi",
       "HTTP/1.1 200 OK\r\ntransfer-encoding: chunked\r\n\r\n3\r\ncia\r\n2;x=y\r\no!\r\n0\r\n\r\n", false,
       true, 200, "ciao!"},
      {"fino alla chiusura", "HTTP/1.1 200 OK\r\n\r\nciao!", true, true, 200, "ciao!"},
      {"corpo incompleto", "HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nciao!", true, false, 200,
       "ciao!"},
      {"blocco incompleto", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n9\r\nciao!", true,
       false, 200, "ciao!"},
      {"non e' HTTP", "SSH-2.0-prova\r\n", false, false, 0, ""},
  };
  for (const Case& c : kCases) {
    // Un byte alla volta: è il caso peggiore per un lettore a pezzi.
    std::unique_ptr<http_reader::Reader> r(new (std::nothrow) http_reader::Reader());
    if (!r) {
      report("lettura HTTP", c.name, "memoria esaurita", "lettura", false);
      continue;
    }
    for (const char* p = c.raw; *p != '\0'; ++p) {
      r->feed(reinterpret_cast<const uint8_t*>(p), 1);
    }
    if (c.closed) {
      r->finish();
    }
    const bool pass = r->done() == c.expectedDone && r->failed() == !c.expectedDone &&
                      r->status() == c.expectedStatus && strcmp(r->body(), c.expectedBody) == 0;
    report("lettura HTTP", c.name, r->done() ? "completa" : "errore",
           c.expectedDone ? "completa" : "errore", pass);
  }

  std::unique_ptr<http_reader::Reader> r(new (std::nothrow) http_reader::Reader());
  if (r) {
    constexpr const char* kRedirect =
        "HTTP/1.1 302 Moved Temporarily\r\nlocation: https://a.b/c?d=e\r\n\r\n";
    r->feed(reinterpret_cast<const uint8_t*>(kRedirect), strlen(kRedirect));
    report("lettura HTTP", "reindirizzamento", r->location(), "https://a.b/c?d=e",
           r->headersDone() && r->status() == 302 && strcmp(r->location(), "https://a.b/c?d=e") == 0);
  }
  r.reset(new (std::nothrow) http_reader::Reader());
  if (r) {
    constexpr const char* kHead = "HTTP/1.1 200 OK\r\n\r\n";
    r->feed(reinterpret_cast<const uint8_t*>(kHead), strlen(kHead));
    uint8_t block[256];
    memset(block, 'x', sizeof(block));
    for (size_t n = 0; n < EVENTS_MAX_BODY_BYTES; n += sizeof(block)) {
      r->feed(block, sizeof(block));
    }
    const bool fits = !r->failed() && r->bodyLength() == EVENTS_MAX_BODY_BYTES;
    r->feed(block, 1);
    report("lettura HTTP", "corpo oltre 16 KB", r->failed() ? "errore" : "accettato", "errore",
           fits && r->failed());
  }
}

// --- Filtro e testi -----------------------------------------------------------------

// Evento senza titolo: Event occupa oltre 300 byte e qui riempirebbe lo
// stack.
struct Slot {
  bool allDay;
  int16_t startMin;
  int16_t endMin;
};

void setEvent(Event& e, const Slot& s) {
  e.title[0] = '\0';
  e.allDay = s.allDay;
  e.startMin = s.startMin;
  e.endMin = s.endMin;
}

void setEvents(EventList& list, std::initializer_list<Slot> events) {
  list.count = 0;
  for (const Slot& e : events) {
    setEvent(list.events[list.count++], e);
  }
  list.total = list.count;
  list.ignored = 0;
}

// Posizioni mostrate, per esempio "2,3,4".
void visibleText(char* out, size_t size, const event_view::Visible& v) {
  size_t n = 0;
  out[0] = '\0';
  for (uint8_t i = 0; i < v.shown && n < size; ++i) {
    n += snprintf(out + n, size - n, "%s%u", i > 0 ? "," : "", static_cast<unsigned>(v.index[i]));
  }
}

void runViewCases() {
  char text[48];
  event_view::toAscii(text, sizeof(text), "Perch\xC3\xA9 Niccol\xC3\xB2");
  reportText("titolo ASCII", "accenti", text, "Perch? Niccol?");
  event_view::toAscii(text, sizeof(text), "\xF0\x9F\x8E\x82 torta");  // aggiunto
  reportText("titolo ASCII", "emoji", text, "? torta");

  EventList& list = event_source::sharedList();
  setEvents(list, {{false, 540, 600},
                   {false, 600, 660},
                   {false, 540, 720},
                   {false, 660, 720},
                   {false, 930, 975}});
  visibleText(text, sizeof(text), event_view::select(list, 660));
  reportText("eventi conclusi", "riferimento 11:00", text, "2,3,4");
  visibleText(text, sizeof(text), event_view::select(list, -1));  // aggiunto
  reportText("eventi conclusi", "senza riferimento", text, "0,1,2,3,4");

  setEvents(list, {{true, kOutsideDay, kOutsideDay},
                   {false, 540, kOutsideDay},
                   {false, 540, 1440}});
  visibleText(text, sizeof(text), event_view::select(list, 660));
  reportText("eventi conclusi", "tutto il giorno, fine domani, fine 24:00", text, "0,1,2");

  setEvents(list, {{false, 630, 630}, {false, 660, 660}});
  visibleText(text, sizeof(text), event_view::select(list, 660));
  reportText("eventi conclusi", "durata zero 10:30 e 11:00", text, "1");

  const auto empty = [&](int16_t ref) {
    const char* t = event_view::emptyText(list, event_view::select(list, ref));
    return t != nullptr ? t : "elenco";
  };
  setEvents(list, {{false, 540, 600}});
  reportText("giornata", "riferimento 23:00, evento 09:00-10:00", empty(1380),
             "Nessun altro evento oggi");
  reportText("giornata", "evento ancora da mostrare", empty(540), "elenco");  // aggiunto
  setEvents(list, {});
  reportText("giornata", "nessun evento", empty(1380), "Nessun evento oggi");  // aggiunto

  // Aggiunto: 23 eventi nel giorno, 20 ricevuti, 2 conclusi, 8 mostrati.
  list.count = EVENTS_MAX_COUNT;
  list.total = 23;
  for (uint8_t i = 0; i < list.count; ++i) {
    setEvent(list.events[i], i < 2 ? Slot{false, 480, 540} : Slot{false, 720, 780});
  }
  const event_view::Visible v = event_view::select(list, 660);
  snprintf(text, sizeof(text), "%u mostrati, altri %u", static_cast<unsigned>(v.shown),
           static_cast<unsigned>(v.others));
  reportText("giornata", "elenco lungo", text, "8 mostrati, altri 13");

  struct WhenCase {
    int16_t start;
    int16_t end;
    const char* expected;
  };
  static constexpr WhenCase kWhen[] = {{kOutsideDay, 660, "fino alle 11:00"},
                                       {1260, kOutsideDay, "dalle 21:00"},
                                       {kOutsideDay, kOutsideDay, "Tutto il giorno"},
                                       {1260, 1440, "21:00-24:00"}};
  for (const WhenCase& c : kWhen) {  // aggiunti
    setEvent(list.events[0], {false, c.start, c.end});
    event_view::formatWhen(text, sizeof(text), list.events[0]);
    reportText("orario", c.expected, text, c.expected);
  }
}

// §5.2, tabella del salvataggio del codice nuovo (aggiunti).
void runSaveCases() {
  struct Case {
    const char* name;
    Error error;
    int status;
    bool expected;
  };
  static constexpr Case kCases[] = {
      {"connessione", Error::kConnection, 0, true}, {"tempo scaduto", Error::kTimeout, 0, true},
      {"HTTP 429", Error::kHttpStatus, 429, true},  {"HTTP 503", Error::kHttpStatus, 503, true},
      {"interno", Error::kScriptInternal, 200, true}, {"HTTP 404", Error::kHttpStatus, 404, false},
      {"chiave", Error::kWrongKey, 200, false},     {"accesso negato", Error::kAccessDenied, 302, false},
      {"risposta non valida", Error::kInvalidResponse, 200, false},
  };
  for (const Case& c : kCases) {
    const bool got = event_source::isTemporary(c.error, c.status);
    report("salvataggio del codice", c.name, got ? "si salva" : "non si salva",
           c.expected ? "si salva" : "non si salva", got == c.expected);
  }
}

}  // namespace

void runEventCases(int* ok, int* errors) {
  g_ok = ok;
  g_errors = errors;
  runDateCases();
  runCodeCases();
  runRedirectCases();
  runResponseCases();
  runHttpCases();
  runViewCases();
  runSaveCases();
}

}  // namespace self_check

#endif  // ALMANACCO_FAST_CYCLE
