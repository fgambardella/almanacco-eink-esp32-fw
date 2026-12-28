// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "place_search.h"

#include <ArduinoJson.h>

#include <math.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <new>

#include "http_reader.h"
#include "https_client.h"

namespace place_search {

using weather_source::Error;

namespace {

constexpr const char* kHost = "geocoding-api.open-meteo.com";

// Lettera minuscola senza accento per i caratteri dell'alfabeto latino da
// U+00C0 a U+017F che compaiono nei nomi italiani e di confine; 0 per gli
// altri.
char foldLatin(uint32_t code) {
  // Le maiuscole U+00C0-U+00DE precedono di 0x20 le minuscole.
  if (code >= 0xC0 && code <= 0xDE && code != 0xD7) {
    code += 0x20;
  }
  if (code >= 0xE0 && code <= 0xE5) return 'a';
  if (code >= 0xE8 && code <= 0xEB) return 'e';
  if (code >= 0xEC && code <= 0xEF) return 'i';
  if ((code >= 0xF2 && code <= 0xF6) || code == 0xF8) return 'o';
  if (code >= 0xF9 && code <= 0xFC) return 'u';
  if (code == 0xE7 || (code >= 0x106 && code <= 0x10D)) return 'c';
  if (code == 0xF1) return 'n';
  if (code >= 0x15A && code <= 0x161) return 's';
  if (code >= 0x179 && code <= 0x17E) return 'z';
  return 0;
}

// Prossimo carattere di un testo UTF-8. Un byte fuori posto vale da solo.
uint32_t nextChar(const char*& p) {
  const uint8_t c = static_cast<uint8_t>(*p++);
  if (c < 0xC0) {
    return c;
  }
  int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
  uint32_t code = c & (0x3F >> extra);
  while (extra-- > 0 && (static_cast<uint8_t>(*p) & 0xC0) == 0x80) {
    code = (code << 6) | (static_cast<uint8_t>(*p++) & 0x3F);
  }
  return code;
}

// Testo per i confronti: ASCII minuscolo, senza accenti.
String fold(const String& text) {
  String out;
  out.reserve(text.length());
  for (const char* p = text.c_str(); *p != '\0';) {
    const uint32_t code = nextChar(p);
    if (code >= 0x300 && code <= 0x36F) {
      continue;  // accento scritto come carattere a parte (alcuni telefoni)
    }
    if (code == 0x2019 || code == 0x2018) {
      out += '\'';  // apostrofo tipografico
    } else if (code < 0x80) {
      out += static_cast<char>(tolower(static_cast<int>(code)));
    } else {
      const char base = foldLatin(code);
      out += base != 0 ? base : '?';
    }
  }
  return out;
}

struct Province {
  const char* name;  // solo lettere minuscole
  const char* code;
};

// Sigle delle province italiane. Le province sarde nate da poco non ci sono:
// di quelle si mostra il nome.
constexpr Province kProvinces[] = {
    {"agrigento", "AG"},      {"alessandria", "AL"},   {"ancona", "AN"},
    {"aosta", "AO"},          {"arezzo", "AR"},        {"ascolipiceno", "AP"},
    {"asti", "AT"},           {"avellino", "AV"},      {"bari", "BA"},
    {"barlettaandriatrani", "BT"}, {"belluno", "BL"},  {"benevento", "BN"},
    {"bergamo", "BG"},        {"biella", "BI"},        {"bologna", "BO"},
    {"bolzano", "BZ"},        {"brescia", "BS"},       {"brindisi", "BR"},
    {"cagliari", "CA"},       {"caltanissetta", "CL"}, {"campobasso", "CB"},
    {"caserta", "CE"},        {"catania", "CT"},       {"catanzaro", "CZ"},
    {"chieti", "CH"},         {"como", "CO"},          {"cosenza", "CS"},
    {"cremona", "CR"},        {"crotone", "KR"},       {"cuneo", "CN"},
    {"enna", "EN"},           {"fermo", "FM"},         {"ferrara", "FE"},
    {"firenze", "FI"},        {"foggia", "FG"},        {"forlicesena", "FC"},
    {"frosinone", "FR"},      {"genova", "GE"},        {"gorizia", "GO"},
    {"grosseto", "GR"},       {"imperia", "IM"},       {"isernia", "IS"},
    {"laquila", "AQ"},        {"laspezia", "SP"},      {"latina", "LT"},
    {"lecce", "LE"},          {"lecco", "LC"},         {"livorno", "LI"},
    {"lodi", "LO"},           {"lucca", "LU"},         {"macerata", "MC"},
    {"mantova", "MN"},        {"massacarrara", "MS"},  {"matera", "MT"},
    {"messina", "ME"},        {"milano", "MI"},        {"modena", "MO"},
    {"monzaebrianza", "MB"},  {"monzaedellabrianza", "MB"}, {"napoli", "NA"},
    {"novara", "NO"},         {"nuoro", "NU"},         {"oristano", "OR"},
    {"padova", "PD"},         {"palermo", "PA"},       {"parma", "PR"},
    {"pavia", "PV"},          {"perugia", "PG"},       {"pesaroeurbino", "PU"},
    {"pescara", "PE"},        {"piacenza", "PC"},      {"pisa", "PI"},
    {"pistoia", "PT"},        {"pordenone", "PN"},     {"potenza", "PZ"},
    {"prato", "PO"},          {"ragusa", "RG"},        {"ravenna", "RA"},
    {"reggiocalabria", "RC"}, {"reggiodicalabria", "RC"}, {"reggioemilia", "RE"},
    {"reggionellemilia", "RE"}, {"rieti", "RI"},       {"rimini", "RN"},
    {"roma", "RM"},           {"romacapitale", "RM"},  {"rovigo", "RO"},
    {"salerno", "SA"},        {"sassari", "SS"},       {"savona", "SV"},
    {"siena", "SI"},          {"siracusa", "SR"},      {"sondrio", "SO"},
    {"sudsardegna", "SU"},    {"taranto", "TA"},       {"teramo", "TE"},
    {"terni", "TR"},          {"torino", "TO"},        {"trapani", "TP"},
    {"trento", "TN"},         {"treviso", "TV"},       {"trieste", "TS"},
    {"udine", "UD"},          {"varese", "VA"},        {"venezia", "VE"},
    {"verbanocusioossola", "VB"}, {"vercelli", "VC"},  {"verona", "VR"},
    {"vibovalentia", "VV"},   {"vicenza", "VI"},       {"viterbo", "VT"},
};

// Parole davanti al nome della provincia, dalla più lunga.
constexpr const char* kProvincePrefixes[] = {
    "liberoconsorziocomunaledi", "cittametropolitanadi", "provinciaautonomadi",
    "provinciadi", "provinciadella", "provinciadel", "provincia",
};

// Un nome esce dalla rete e finisce in seriale, sul display e nella flash:
// senza caratteri di controllo e di lunghezza limitata.
String safeName(JsonVariantConst value) {
  const char* text = value.as<const char*>();
  if (text == nullptr || strlen(text) > PLACE_LABEL_MAX_BYTES / 3) {
    return "";
  }
  for (const char* p = text; *p != '\0'; ++p) {
    if (static_cast<uint8_t>(*p) < 0x20 || *p == 0x7F) {
      return "";
    }
  }
  return text;
}

template <typename... Input>
Error parse(std::vector<Place>& out, Input&&... input) {
  // I risultati contengono campi lunghi che non servono (codici postali,
  // identificativi): il filtro non li porta nemmeno in memoria.
  JsonDocument filter;
  filter["error"] = true;
  filter["generationtime_ms"] = true;
  JsonObject item = filter["results"].add<JsonObject>();
  for (const char* field :
       {"name", "latitude", "longitude", "feature_code", "population", "admin1", "admin2"}) {
    item[field] = true;
  }
  JsonDocument doc;
  if (deserializeJson(doc, std::forward<Input>(input)..., DeserializationOption::Filter(filter),
                      DeserializationOption::NestingLimit(6))) {
    return Error::kInvalidResponse;
  }
  const JsonVariantConst root = doc.as<JsonVariantConst>();
  if (!root.is<JsonObjectConst>() || root["error"].as<bool>()) {
    return Error::kInvalidResponse;
  }
  const JsonVariantConst results = root["results"];
  if (results.isUnbound()) {
    // Senza risultati Open-Meteo non mette nemmeno l'elenco (verificato il
    // 28/12/2026; la documentazione non lo dice). L'altro campo distingue
    // questa risposta da un oggetto qualsiasi.
    return root["generationtime_ms"].isUnbound() ? Error::kInvalidResponse : Error::kNone;
  }
  if (!results.is<JsonArrayConst>()) {
    return Error::kInvalidResponse;
  }
  for (JsonVariantConst value : results.as<JsonArrayConst>()) {
    const char* feature = value["feature_code"].as<const char*>();
    // Solo centri abitati: niente aeroporti, monti o stazioni (§5.2).
    if (feature == nullptr || strncmp(feature, "PPL", 3) != 0) {
      continue;
    }
    Place place;
    place.name = safeName(value["name"]);
    if (place.name.length() == 0 || !value["latitude"].is<double>() ||
        !value["longitude"].is<double>()) {
      return Error::kInvalidResponse;
    }
    const double lat = value["latitude"].as<double>();
    const double lon = value["longitude"].as<double>();
    if (fabs(lat) > 90.0 || fabs(lon) > 180.0) {
      return Error::kInvalidResponse;
    }
    // Due decimali, circa 1 km: bastano per il meteo e sono meno precisi di
    // un indirizzo.
    place.location = {static_cast<int32_t>(lround(lat * 100.0)),
                      static_cast<int32_t>(lround(lon * 100.0))};
    place.population = value["population"].is<uint32_t>() ? value["population"].as<uint32_t>() : 0;
    place.region = safeName(value["admin1"]);
    place.province = safeName(value["admin2"]);
    const char* code = provinceCode(place.province);
    if (code != nullptr) {
      place.province = code;
    }
    const bool duplicate = std::any_of(out.begin(), out.end(), [&](const Place& p) {
      return p.name == place.name && p.province == place.province && p.region == place.region;
    });
    if (!duplicate) {
      out.push_back(place);
    }
  }
  return Error::kNone;
}

// Testo dell'utente dentro l'indirizzo: tutto ciò che non è una lettera o
// una cifra ASCII diventa %XX, quindi non può aggiungere parametri né righe.
void appendUrlEncoded(String& out, const String& text) {
  for (const char* p = text.c_str(); *p != '\0'; ++p) {
    if (isalnum(static_cast<unsigned char>(*p)) && static_cast<uint8_t>(*p) < 0x80) {
      out += *p;
    } else {
      char escaped[4];
      snprintf(escaped, sizeof(escaped), "%%%02X", static_cast<unsigned>(static_cast<uint8_t>(*p)));
      out += escaped;
    }
  }
}

Error request(const String& name, std::vector<Place>& out, int* httpStatus) {
  const https_client::Deadline deadline(PLACE_TOTAL_TIMEOUT_MS);
  std::unique_ptr<http_reader::Reader> reader(new (std::nothrow)
                                                  http_reader::Reader(PLACE_MAX_BODY_BYTES));
  if (!reader) {
    return Error::kConnection;
  }
  String text;
  text.reserve(512);
  text += "GET /v1/search?name=";
  appendUrlEncoded(text, name);
  text += "&count=";
  text += PLACE_REQUEST_COUNT;
  text += "&language=it&countryCode=IT&format=json HTTP/1.1\r\nHost: ";
  text += kHost;
  text += "\r\nUser-Agent: Almanacco\r\nConnection: close\r\n\r\n";

  https_client::Connection connection("Localita'", deadline, *reader);
  https_client::Status status = connection.open(kHost, text);
  *httpStatus = reader->status();
  Error error = Error::kNone;
  if (status == https_client::Status::kOk) {
    if (reader->status() == 200) {
      error = parse(out, connection);
      status = connection.status();
    } else {
      error = reader->status() == 429 ? Error::kQuota : Error::kHttpStatus;
    }
  }
  switch (status) {
    case https_client::Status::kOk: break;
    case https_client::Status::kConnection: error = Error::kConnection; break;
    case https_client::Status::kTimeout: error = Error::kTimeout; break;
    case https_client::Status::kInvalidResponse: error = Error::kInvalidResponse; break;
  }
  Serial.printf("Localita': ricerca, totale %lu ms, %u byte, %u centri abitati, memoria libera "
                "minima %lu KB\n",
                static_cast<unsigned long>(deadline.elapsed()),
                static_cast<unsigned>(reader->bodyTotal()), static_cast<unsigned>(out.size()),
                static_cast<unsigned long>(ESP.getMinFreeHeap() / 1024));
  if (error != Error::kNone) {
    out.clear();
    char message[32];
    weather_source::formatError(message, sizeof(message), error, *httpStatus);
    Serial.printf("Localita': ERRORE (%s)\n", message);
  }
  return error;
}

}  // namespace

Result search(const String& text) {
  Result r;
  r.error = request(text, r.places, &r.httpStatus);
  size_t limit = PLACE_SHOWN_MAX;
  // Nome senza risultati: una sola seconda ricerca. Un CAP sbagliato invece
  // non si corregge (§5.3).
  if (r.error == Error::kNone && r.places.empty() && !isPostcode(text)) {
    const String prefix = prefixForRetry(text);
    if (prefix.length() > 0) {
      r.error = request(prefix, r.places, &r.httpStatus);
      r.suggestions = true;
      sortBySimilarity(r.places, text);
      limit = PLACE_SUGGESTIONS_MAX;
    }
  }
  if (r.places.size() > limit) {
    r.places.resize(limit);
  }
  return r;
}

String label(const Place& place) {
  String out = place.name;
  if (place.province.length() > 0 || place.region.length() > 0) {
    out += " (";
    out += place.province;
    if (place.province.length() > 0 && place.region.length() > 0) {
      out += ", ";
    }
    out += place.region;
    out += ')';
  }
  return out;
}

String cleanText(const String& text) {
  String out;
  out.reserve(text.length());
  bool pendingSpace = false;
  for (size_t i = 0; i < text.length(); ++i) {
    const uint8_t c = static_cast<uint8_t>(text[i]);
    if (c <= 0x20 || c == 0x7F) {
      pendingSpace = out.length() > 0;
      continue;
    }
    if (pendingSpace) {
      out += ' ';
      pendingSpace = false;
    }
    out += static_cast<char>(c);
  }
  return out;
}

size_t charCount(const String& text) {
  size_t n = 0;
  for (size_t i = 0; i < text.length(); ++i) {
    if ((static_cast<uint8_t>(text[i]) & 0xC0) != 0x80) {
      ++n;
    }
  }
  return n;
}

bool isPostcode(const String& text) {
  if (text.length() != 5) {
    return false;
  }
  for (size_t i = 0; i < 5; ++i) {
    if (text[i] < '0' || text[i] > '9') {
      return false;
    }
  }
  return true;
}

String prefixForRetry(const String& text) {
  size_t letters = 0;
  size_t ends[PLACE_PREFIX_LETTERS] = {};  // dove finisce ciascuna delle prime lettere
  const char* start = text.c_str();
  for (const char* p = start; *p != '\0';) {
    const uint32_t code = nextChar(p);
    if (code >= 0x300 && code <= 0x36F) {
      // Un accento a parte appartiene alla lettera che lo precede.
      if (letters > 0 && letters <= PLACE_PREFIX_LETTERS) {
        ends[letters - 1] = static_cast<size_t>(p - start);
      }
      continue;
    }
    if (code < 0x80 && !isalnum(static_cast<int>(code))) {
      continue;
    }
    if (code == 0x2018 || code == 0x2019) {
      continue;
    }
    if (letters < PLACE_PREFIX_LETTERS) {
      ends[letters] = static_cast<size_t>(p - start);
    }
    ++letters;
  }
  if (letters < PLACE_PREFIX_LETTERS) {
    return "";
  }
  const size_t keep = letters == PLACE_PREFIX_LETTERS ? PLACE_PREFIX_LETTERS - 1 : PLACE_PREFIX_LETTERS;
  return text.substring(0, ends[keep - 1]);
}

unsigned editDistance(const String& first, const String& second) {
  const String a = fold(first);
  const String b = fold(second);
  // Una sola riga della tabella: la precedente si sovrascrive.
  std::vector<unsigned> row(b.length() + 1);
  for (size_t j = 0; j <= b.length(); ++j) {
    row[j] = static_cast<unsigned>(j);
  }
  for (size_t i = 1; i <= a.length(); ++i) {
    unsigned diagonal = row[0];
    row[0] = static_cast<unsigned>(i);
    for (size_t j = 1; j <= b.length(); ++j) {
      const unsigned replace = diagonal + (a[i - 1] == b[j - 1] ? 0 : 1);
      diagonal = row[j];
      row[j] = std::min(replace, std::min(row[j], row[j - 1]) + 1);
    }
  }
  return row[b.length()];
}

void sortBySimilarity(std::vector<Place>& places, const String& text) {
  std::stable_sort(places.begin(), places.end(), [&](const Place& a, const Place& b) {
    const unsigned da = editDistance(a.name, text);
    const unsigned db = editDistance(b.name, text);
    return da != db ? da < db : a.population > b.population;
  });
}

const char* provinceCode(const String& name) {
  // Solo le lettere: Open-Meteo scrive "Barletta - Andria - Trani",
  // "Provincia dell’Aquila", "Ferrara".
  const String folded = fold(name);
  String key;
  for (size_t i = 0; i < folded.length(); ++i) {
    if (folded[i] >= 'a' && folded[i] <= 'z') {
      key += folded[i];
    }
  }
  const auto find = [](const char* wanted) -> const char* {
    for (const Province& p : kProvinces) {
      if (strcmp(p.name, wanted) == 0) {
        return p.code;
      }
    }
    return nullptr;
  };
  const char* code = find(key.c_str());
  for (const char* prefix : kProvincePrefixes) {
    if (code != nullptr) {
      break;
    }
    if (key.startsWith(prefix)) {
      const char* rest = key.c_str() + strlen(prefix);
      code = find(rest);
      if (code == nullptr) {
        // "dell'Aquila" e "della Spezia": l'articolo è unito alla preposizione.
        code = find((String("la") + rest).c_str());
      }
    }
  }
  return code;
}

Error parseResponse(const char* body, size_t len, std::vector<Place>& out) {
  return parse(out, body, len);
}

}  // namespace place_search
