// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "event_source_google.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_timer.h>

#include <string.h>

#include <memory>
#include <new>

#include "calendar_code.h"
#include "http_reader.h"
#include "https_client.h"

// Con il log "verbose" il core può stampare il contenuto delle connessioni,
// quindi la chiave e l'indirizzo monouso (§5.6: non compaiono mai).
#if defined(CORE_DEBUG_LEVEL) && CORE_DEBUG_LEVEL >= 5
#error "CORE_DEBUG_LEVEL 5 potrebbe stampare in seriale la chiave del calendario: usa un livello piu' basso"
#endif

namespace event_source_google {

using event_source::Error;
using event_source::Event;
using event_source::EventList;
using event_source::kOutsideDay;

namespace {

constexpr const char* kScheme = "https://";
constexpr const char* kScriptHost = "script.google.com";
constexpr const char* kContentHost = "script.googleusercontent.com";
constexpr const char* kLoginHost = "accounts.google.com";
constexpr int kFormatVersion = 1;

// --- Interpretazione --------------------------------------------------------

// "HH:MM" in minuti dalla mezzanotte. "24:00" solo se allow24.
bool parseTime(const char* text, bool allow24, int16_t* out) {
  if (strlen(text) != 5 || text[2] != ':') {
    return false;
  }
  for (int i : {0, 1, 3, 4}) {
    if (text[i] < '0' || text[i] > '9') {
      return false;
    }
  }
  const int hours = (text[0] - '0') * 10 + text[1] - '0';
  const int minutes = (text[3] - '0') * 10 + text[4] - '0';
  if (minutes > 59 || hours > 24 || (hours == 24 && (minutes != 0 || !allow24))) {
    return false;
  }
  *out = static_cast<int16_t>(hours * 60 + minutes);
  return true;
}

// UTF-8 ben formato, da 1 a EVENT_TITLE_MAX_CHARS caratteri, nessun
// carattere di controllo (in seriale e sul display farebbe danni).
bool isValidTitle(const char* text, size_t len) {
  size_t chars = 0;
  size_t i = 0;
  while (i < len) {
    const uint8_t c = static_cast<uint8_t>(text[i]);
    size_t extra;
    uint32_t code;
    uint32_t smallest;
    if (c < 0x80) {
      extra = 0, code = c, smallest = 0;
    } else if ((c & 0xE0) == 0xC0) {
      extra = 1, code = c & 0x1F, smallest = 0x80;
    } else if ((c & 0xF0) == 0xE0) {
      extra = 2, code = c & 0x0F, smallest = 0x800;
    } else if ((c & 0xF8) == 0xF0) {
      extra = 3, code = c & 0x07, smallest = 0x10000;
    } else {
      return false;
    }
    if (len - i <= extra) {
      return false;
    }
    for (size_t k = 1; k <= extra; ++k) {
      const uint8_t next = static_cast<uint8_t>(text[i + k]);
      if ((next & 0xC0) != 0x80) {
        return false;
      }
      code = (code << 6) | (next & 0x3F);
    }
    if (code < smallest || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF) || code < 0x20 ||
        (code >= 0x7F && code < 0xA0)) {
      return false;
    }
    i += extra + 1;
    ++chars;
  }
  return chars >= 1 && chars <= EVENT_TITLE_MAX_CHARS;
}

// Orario facoltativo: null vale "fuori dal giorno", un campo assente no.
bool readTime(JsonVariantConst value, bool allow24, int16_t* out) {
  if (value.isUnbound()) {
    return false;
  }
  if (value.isNull()) {
    *out = kOutsideDay;
    return true;
  }
  return value.is<const char*>() && parseTime(value.as<const char*>(), allow24, out);
}

bool readEvent(JsonVariantConst value, Event& e) {
  const JsonVariantConst title = value["t"];
  const JsonVariantConst allDay = value["g"];
  if (!title.is<JsonString>() || !allDay.is<bool>()) {
    return false;
  }
  const JsonString text = title.as<JsonString>();
  if (text.size() > EVENT_TITLE_MAX_BYTES || !isValidTitle(text.c_str(), text.size())) {
    return false;
  }
  memcpy(e.title, text.c_str(), text.size());
  e.title[text.size()] = '\0';
  e.allDay = allDay.as<bool>();
  if (!readTime(value["i"], false, &e.startMin) || !readTime(value["f"], true, &e.endMin)) {
    return false;
  }
  // Non si controlla che la fine segua l'inizio: la notte del ritorno
  // all'ora solare un evento può andare dalle 02:30 alle 02:15.
  return !e.allDay || (e.startMin == kOutsideDay && e.endMin == kOutsideDay);
}

Error scriptError(const char* code, const char** known) {
  if (code == nullptr) {
    return Error::kInvalidResponse;
  }
  if (strcmp(code, "chiave") == 0) {
    return Error::kWrongKey;
  }
  // Si riporta solo un codice previsto dalla specifica, mai un testo
  // qualsiasi arrivato dalla rete.
  for (const char* k : {"interno", "richiesta", "data", "metodo"}) {
    if (strcmp(code, k) == 0) {
      if (known != nullptr) {
        *known = k;
      }
      return strcmp(k, "interno") == 0 ? Error::kScriptInternal : Error::kScriptOther;
    }
  }
  return Error::kInvalidResponse;
}

// --- Connessione ------------------------------------------------------------

// Una connessione completa, chiusa alla fine: così le due di questa richiesta
// non stanno mai insieme in memoria (§5.4.2). Del corpo si legge solo quello
// di un 200.
Error exchange(const char* host, const String& request, const https_client::Deadline& deadline,
               http_reader::Reader& reader, bool* connected) {
  https_client::Connection connection("Eventi", deadline, reader);
  https_client::Status status = connection.open(host, request);
  *connected = *connected || connection.connected();
  if (status == https_client::Status::kOk) {
    status = connection.readAll();
  }
  switch (status) {
    case https_client::Status::kOk: return Error::kNone;
    case https_client::Status::kConnection: return Error::kConnection;
    case https_client::Status::kTimeout: return Error::kTimeout;
    case https_client::Status::kInvalidResponse: break;
  }
  return Error::kInvalidResponse;
}

bool isRedirect(int status) {
  return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

// Le due richieste del §5.4. Scrive in r tempi e codice HTTP.
Error request(const event_source::Link& link, const char* date, const https_client::Deadline& deadline,
              EventList& out, event_source::Result& r, const char** scriptCode) {
  // Ricontrollato qui: la chiave non deve mai partire verso un altro host,
  // nemmeno se la flash contenesse un indirizzo rovinato.
  if (!calendar_code::isValidUrl(link.url) || !calendar_code::isValidKey(link.key)) {
    return Error::kInvalidResponse;
  }
  std::unique_ptr<http_reader::Reader> reader(new (std::nothrow) http_reader::Reader());
  if (!reader) {
    return Error::kConnection;
  }

  // La chiave sta nel corpo: un indirizzo finisce nei registri dei server.
  char body[128];
  if (date != nullptr) {
    snprintf(body, sizeof(body), "{\"v\":%d,\"chiave\":\"%s\",\"data\":\"%s\"}", kFormatVersion,
             link.key, date);
  } else {
    snprintf(body, sizeof(body), "{\"v\":%d,\"chiave\":\"%s\"}", kFormatVersion, link.key);
  }
  String text;
  text.reserve(512);
  text += "POST ";
  text += link.url + strlen(kScheme) + strlen(kScriptHost);
  text += " HTTP/1.1\r\nHost: ";
  text += kScriptHost;
  text += "\r\nUser-Agent: Almanacco\r\nContent-Type: application/json\r\nContent-Length: ";
  text += static_cast<unsigned>(strlen(body));
  text += "\r\nConnection: close\r\n\r\n";
  text += body;

  Error error = exchange(kScriptHost, text, deadline, *reader, &r.connected);
  r.scriptMs = deadline.elapsed();
  r.httpStatus = reader->status();
  if (error != Error::kNone) {
    return error;
  }

  if (isRedirect(reader->status())) {
    const char* path = nullptr;
    error = checkRedirect(reader->location(), &path);
    if (error != Error::kNone) {
      return error;
    }
    // Sempre GET, senza corpo e senza chiave: l'indirizzo monouso contiene
    // già tutto. L'indirizzo è segreto quanto gli eventi: mai in seriale.
    text = "GET ";
    text += path;
    text += " HTTP/1.1\r\nHost: ";
    text += kContentHost;
    text += "\r\nUser-Agent: Almanacco\r\nConnection: close\r\n\r\n";
    reader.reset(new (std::nothrow) http_reader::Reader());
    if (!reader) {
      return Error::kConnection;
    }
    error = exchange(kContentHost, text, deadline, *reader, &r.connected);
    r.responseMs = deadline.elapsed() - r.scriptMs;
    r.httpStatus = reader->status();
    if (error != Error::kNone) {
      return error;
    }
    if (isRedirect(reader->status())) {
      // Un solo reindirizzamento: il secondo non si segue mai.
      error = checkRedirect(reader->location(), &path);
      return error == Error::kAccessDenied ? error : Error::kInvalidResponse;
    }
  }
  if (reader->status() != 200) {
    return Error::kHttpStatus;
  }
  r.bytes = reader->bodyLength();
  r.receivedAtUs = esp_timer_get_time();
  return parseResponse(reader->body(), reader->bodyLength(), date, out, scriptCode);
}

}  // namespace

Error checkRedirect(const char* location, const char** path) {
  *path = nullptr;
  if (strncasecmp(location, kScheme, strlen(kScheme)) != 0) {
    return Error::kInvalidResponse;
  }
  // L'host è tutto ciò che precede il percorso: se contiene una porta o un
  // nome utente il confronto esatto fallisce, come deve.
  const char* host = location + strlen(kScheme);
  const size_t hostLen = strcspn(host, "/?#");
  const auto hostIs = [&](const char* name) {
    return hostLen == strlen(name) && strncasecmp(host, name, hostLen) == 0;
  };
  if (hostIs(kLoginHost)) {
    return Error::kAccessDenied;
  }
  const char* rest = host + hostLen;
  if (!hostIs(kContentHost) || *rest != '/') {
    return Error::kInvalidResponse;
  }
  // Il percorso finisce nella riga di richiesta: niente spazi, controlli o
  // frammenti.
  for (const char* p = rest; *p != '\0'; ++p) {
    if (*p <= 0x20 || *p >= 0x7F || *p == '#') {
      return Error::kInvalidResponse;
    }
  }
  *path = rest;
  return Error::kNone;
}

Error parseResponse(const char* body, size_t len, const char* requestedDate, EventList& out,
                    const char** scriptCode) {
  out.date[0] = '\0';
  out.total = 0;
  out.ignored = 0;
  out.count = 0;

  JsonDocument doc;
  // Tre livelli bastano al formato (oggetto, elenco, evento): il limite
  // ferma un JSON costruito per esaurire lo stack.
  if (deserializeJson(doc, body, len, DeserializationOption::NestingLimit(3))) {
    return Error::kInvalidResponse;
  }
  const JsonVariantConst root = doc.as<JsonVariantConst>();
  if (!root["v"].is<int>() || root["v"].as<int>() != kFormatVersion || !root["ok"].is<bool>()) {
    return Error::kInvalidResponse;
  }
  if (!root["ok"].as<bool>()) {
    return scriptError(root["errore"].as<const char*>(), scriptCode);
  }

  const JsonVariantConst date = root["data"];
  if (!date.is<const char*>() || !event_source::isValidDate(date.as<const char*>()) ||
      !root["totale"].is<uint16_t>() || !root["ignorati"].is<uint8_t>() ||
      !root["eventi"].is<JsonArrayConst>()) {
    return Error::kInvalidResponse;
  }
  const JsonArrayConst events = root["eventi"].as<JsonArrayConst>();
  const uint16_t total = root["totale"].as<uint16_t>();
  // Lo script taglia solo oltre il massimo: altrimenti elenco e totale
  // devono coincidere, o mancherebbe un impegno senza che si veda.
  if (events.size() != std::min<size_t>(total, EVENTS_MAX_COUNT)) {
    return Error::kInvalidResponse;
  }
  size_t count = 0;
  for (JsonVariantConst value : events) {
    if (!readEvent(value, out.events[count])) {
      return Error::kInvalidResponse;
    }
    ++count;
  }
  if (requestedDate != nullptr && strcmp(date.as<const char*>(), requestedDate) != 0) {
    return Error::kWrongDate;
  }
  strcpy(out.date, date.as<const char*>());
  out.total = total;
  out.ignored = root["ignorati"].as<uint8_t>();
  out.count = static_cast<uint8_t>(count);
  return Error::kNone;
}

}  // namespace event_source_google

// --- Interfaccia generica ----------------------------------------------------

namespace event_source {

Result fetch(const Link& link, const char* date, EventList& out) {
  if (date != nullptr) {
    Serial.printf("Eventi: richiesta per il %s\n", date);
  } else {
    Serial.println("Eventi: richiesta per oggi, senza data");
  }
  Result r;
  const char* scriptCode = nullptr;
  const https_client::Deadline deadline(EVENTS_TOTAL_TIMEOUT_MS);
  r.error = event_source_google::request(link, date, deadline, out, r, &scriptCode);
  r.ok = r.error == Error::kNone;
  r.totalMs = deadline.elapsed();
  r.minFreeHeap = ESP.getMinFreeHeap();
  if (scriptCode != nullptr) {
    Serial.printf("Eventi: lo script segnala l'errore \"%s\"\n", scriptCode);
  }
  return r;
}

}  // namespace event_source
