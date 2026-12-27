// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "wifi_portal.h"

#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <esp_random.h>

#include <algorithm>
#include <atomic>
#include <vector>

#include "board_pins.h"
#include "calendar_code.h"
#include "portal_page.h"
#include "screens.h"

// Con il livello di log "verbose" la libreria WebServer stampa in seriale il
// corpo delle richieste, e quindi anche la password della rete di casa e il
// codice del calendario inviati dalla pagina. La specifica vieta di stamparla (§5.1, §8).
#if defined(CORE_DEBUG_LEVEL) && CORE_DEBUG_LEVEL >= 5
#error "CORE_DEBUG_LEVEL 5 farebbe stampare in seriale la password WiFi: usa un livello piu' basso"
#endif

namespace wifi_portal {

namespace {

using connectivity_check::Error;
using connectivity_check::Result;
using connectivity_check::Step;

const IPAddress kApIp(AP_IP[0], AP_IP[1], AP_IP[2], AP_IP[3]);
constexpr uint16_t kDnsPort = 53;
constexpr uint16_t kHttpPort = 80;

// Il task della prova usa il TLS di mbedTLS, che da solo richiede diversi
// kB di stack: 12 kB lasciano margine anche per la verifica del certificato.
constexpr uint32_t kCheckTaskStack = 12 * 1024;

DNSServer dnsServer;
WebServer server(kHttpPort);
settings::Settings* g_settings = nullptr;

// --- Attività e timer (§5.3) -----------------------------------------------
//
// L'attività arriva sia dal task principale (richieste alla pagina) sia dal
// task degli eventi WiFi (dispositivo collegato): per questo è atomica.

uint32_t g_apStartMs = 0;
std::atomic<uint32_t> g_lastActivityMs{0};
std::atomic<int> g_stationsJoined{0};
std::atomic<int> g_stationsLeft{0};

void touchActivity() {
  g_lastActivityMs.store(millis());
}

void onApEvent(arduino_event_id_t event, arduino_event_info_t /*info*/) {
  if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED) {
    g_stationsJoined.fetch_add(1);
    touchActivity();
  } else if (event == ARDUINO_EVENT_WIFI_AP_STADISCONNECTED) {
    g_stationsLeft.fetch_add(1);
  }
}

// --- Prova di connettività in un task separato -------------------------------
//
// La prova dura fino a 45 s ed è bloccante (TLS compreso). Se girasse nel
// task principale la pagina non riceverebbe risposte e non potrebbe
// mostrare "Collegamento in corso…": per questo gira in un task a parte,
// mentre il task principale continua a servire la pagina.

enum class CheckState : uint8_t { kIdle, kRunning, kDone };

std::atomic<CheckState> g_checkState{CheckState::kIdle};
std::atomic<uint8_t> g_checkStep{0};
// Scritti dal task principale prima di avviare il task della prova e letti
// dal task della prova: mai modificati mentre la prova è in corso.
String g_checkSsid;
String g_checkPass;
// Collegamento al calendario da usare nella prova, vuoto se non c'è, e che
// cosa ha chiesto la pagina.
enum class CalendarAction : uint8_t { kKeep, kNew, kRemove };
CalendarAction g_calAction = CalendarAction::kKeep;
String g_checkCalUrl;
String g_checkCalKey;
// Scritto dal task della prova prima di passare a kDone; letto dal task
// principale solo dopo aver visto kDone.
setup_check::Outcome g_checkResult;
// Gestione dell'esito, solo nel task principale.
bool g_doneHandled = false;
bool g_wifiSaved = false;
// Esito del collegamento al calendario, per la pagina.
enum class CalendarOutcome : uint8_t {
  kUnchanged,   // nessuna richiesta di cambiarlo, o WiFi non riuscito
  kSaved,       // codice nuovo salvato
  kRejected,    // codice nuovo sbagliato: resta quello precedente
  kSaveFailed,  // codice giusto ma flash non scritta
  kRemoved,
};
CalendarOutcome g_calOutcome = CalendarOutcome::kUnchanged;
// Configurazione completata: l'hotspot si spegne dopo PORTAL_RESULT_SHOW_MS.
bool g_closing = false;
uint32_t g_closingAtMs = 0;

void onCheckStep(Step step) {
  g_checkStep.store(static_cast<uint8_t>(step));
}

void checkTask(void* /*arg*/) {
  // Se è in corso una scansione delle reti, la radio è impegnata a passare
  // da un canale all'altro: il collegamento parte quando ha finito.
  while (WiFi.scanComplete() == WIFI_SCAN_RUNNING) {
    delay(50);
  }
  const event_source::Link link = {g_checkCalUrl.c_str(), g_checkCalKey.c_str()};
  g_checkResult = setup_check::run(g_checkSsid.c_str(), g_checkPass.c_str(),
                                   g_checkCalUrl.length() > 0 ? &link : nullptr, onCheckStep);
  g_checkState.store(CheckState::kDone);
  vTaskDelete(nullptr);
}

void forgetCheckSecrets() {
  g_checkPass = "";
  g_checkCalUrl = "";
  g_checkCalKey = "";
}

// Gli altri dati della prova (calendario) sono già stati scritti da
// handleConnect().
bool startCheck(const String& ssid, const String& pass) {
  g_checkSsid = ssid;
  g_checkPass = pass;
  g_checkStep.store(0);
  g_doneHandled = false;
  g_wifiSaved = false;
  g_calOutcome = CalendarOutcome::kUnchanged;
  g_checkState.store(CheckState::kRunning);
  if (xTaskCreatePinnedToCore(checkTask, "conn_check", kCheckTaskStack, nullptr, 1, nullptr,
                              ARDUINO_RUNNING_CORE) != pdPASS) {
    Serial.println("ERRORE: impossibile avviare il task della prova di connettivita'");
    g_checkState.store(CheckState::kIdle);
    forgetCheckSecrets();
    return false;
  }
  return true;
}

// true se Google ha rifiutato il codice usato nella prova, nuovo o già
// salvato: va corretto, riprovare più tardi non servirebbe.
bool calendarRejected() {
  const event_source::Result& events = g_checkResult.events;
  return g_checkResult.eventsTried && !events.ok &&
         !event_source::isTemporary(events.error, events.httpStatus);
}

// Salva o rimuove il collegamento al calendario secondo l'esito della prova
// (tabella del §5.2 della v0.4). Da chiamare solo con il WiFi riuscito.
CalendarOutcome applyCalendar() {
  if (g_calAction == CalendarAction::kRemove) {
    if (!settings::clearCalendar()) {
      Serial.println("ERRORE: collegamento al calendario non rimosso dalla flash");
      return CalendarOutcome::kSaveFailed;
    }
    g_settings->calUrl = "";
    g_settings->calKey = "";
    Serial.println("Collegamento al calendario rimosso");
    return CalendarOutcome::kRemoved;
  }
  if (g_calAction != CalendarAction::kNew) {
    return CalendarOutcome::kUnchanged;
  }
  // Senza DNS la richiesta non si è fatta: il codice può essere giusto.
  if (calendarRejected()) {
    Serial.println("Codice del calendario non salvato: rifiutato da Google");
    return CalendarOutcome::kRejected;
  }
  if (!settings::saveCalendar(g_checkCalUrl, g_checkCalKey)) {
    Serial.println("ERRORE: impossibile salvare il codice del calendario nella flash");
    return CalendarOutcome::kSaveFailed;
  }
  g_settings->calUrl = g_checkCalUrl;
  g_settings->calKey = g_checkCalKey;
  Serial.println("Collegamento al calendario salvato");
  return CalendarOutcome::kSaved;
}

// Chiamata dal ciclo principale quando la prova è finita: salva le
// credenziali solo se nome e password sono giusti (passi 1-2, §5.4.4), poi
// il collegamento al calendario.
void handleCheckDone() {
  g_doneHandled = true;
  touchActivity();
  if (g_checkResult.net.credentialsValid()) {
    if (settings::saveWifi(g_checkSsid, g_checkPass)) {
      g_settings->wifiSsid = g_checkSsid;
      g_settings->wifiPass = g_checkPass;
      g_wifiSaved = true;
      Serial.printf("Rete salvata: %s\n", g_checkSsid.c_str());
      g_calOutcome = applyCalendar();
      // Con un codice sbagliato, nuovo o già salvato, l'hotspot resta aperto,
      // così si corregge subito senza RESET (scelta di Flavio, 27/12/2026).
      g_closing = !calendarRejected() && g_calOutcome != CalendarOutcome::kSaveFailed;
      if (calendarRejected() && g_calOutcome == CalendarOutcome::kUnchanged) {
        Serial.println("Codice del calendario salvato rifiutato da Google: hotspot aperto per correggerlo");
      }
      g_closingAtMs = millis();
    } else {
      Serial.println("ERRORE: impossibile salvare la rete nella flash");
      WiFi.disconnect();
    }
  } else {
    Serial.println("Credenziali non salvate: associazione o indirizzo IP non riusciti");
  }
  // I segreti non servono più: non li teniamo in memoria più del necessario.
  forgetCheckSecrets();
}

// --- Scansione delle reti ----------------------------------------------------

struct Network {
  String ssid;
  int32_t rssi;
  bool open;
};

std::vector<Network> g_networks;
bool g_scanning = false;

void startScan() {
  if (g_scanning || g_checkState.load() == CheckState::kRunning) {
    return;
  }
  // Scansione asincrona: il server web continua a rispondere nel frattempo.
  if (WiFi.scanNetworks(true) == WIFI_SCAN_FAILED) {
    Serial.println("Scansione delle reti non avviata");
    return;
  }
  g_scanning = true;
}

void collectScan() {
  if (!g_scanning) {
    return;
  }
  const int16_t count = WiFi.scanComplete();
  if (count == WIFI_SCAN_RUNNING) {
    return;
  }
  g_scanning = false;
  if (count < 0) {
    Serial.println("Scansione delle reti non riuscita");
    return;
  }
  g_networks.clear();
  for (int16_t i = 0; i < count; ++i) {
    const String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) {
      continue;  // rete nascosta: si scrive il nome a mano
    }
    const int32_t rssi = WiFi.RSSI(i);
    const bool open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    // Più router con lo stesso nome (ripetitori, mesh): una riga sola, col
    // segnale migliore.
    auto same = std::find_if(g_networks.begin(), g_networks.end(),
                             [&](const Network& n) { return n.ssid == ssid; });
    if (same == g_networks.end()) {
      g_networks.push_back({ssid, rssi, open});
    } else if (rssi > same->rssi) {
      same->rssi = rssi;
      same->open = open;
    }
  }
  WiFi.scanDelete();
  std::sort(g_networks.begin(), g_networks.end(),
            [](const Network& a, const Network& b) { return a.rssi > b.rssi; });
  Serial.printf("Scansione: %u reti trovate\n", static_cast<unsigned>(g_networks.size()));
}

// --- JSON --------------------------------------------------------------------

// Stringa JSON tra virgolette. I nomi delle reti possono contenere qualsiasi
// byte: virgolette, barre e caratteri di controllo vanno protetti.
void appendJsonString(String& out, const String& s) {
  out += '"';
  for (size_t i = 0; i < s.length(); ++i) {
    const char c = s[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<uint8_t>(c) < 0x20) {
      char esc[8];
      snprintf(esc, sizeof(esc), "\\u%04x", static_cast<unsigned>(static_cast<uint8_t>(c)));
      out += esc;
    } else {
      out += c;
    }
  }
  out += '"';
}

void appendJsonField(String& out, const char* name, long value) {
  out += ",\"";
  out += name;
  out += "\":";
  out += value;
}

// Codici di errore della rete per la pagina, che li traduce in frasi
// italiane.
const char* errorCode(const Result& r, bool saved) {
  if (r.credentialsValid() && !saved) {
    return "save_failed";
  }
  switch (r.error) {
    case Error::kNone: return "none";
    case Error::kNetworkNotFound: return "not_found";
    case Error::kWrongPassword: return "wrong_password";
    case Error::kAssociationOther: return "assoc_other";
    case Error::kAssociationTimeout: return "assoc_timeout";
    case Error::kNoIpAddress: return "no_ip";
    case Error::kDnsFailed: return "dns";
    case Error::kTlsFailed: return "tls";
    case Error::kUnexpectedStatus: return "http_status";
  }
  return "none";
}

// Esito della richiesta degli eventi, per la pagina.
const char* eventErrorCode(const event_source::Result& r) {
  using EventError = event_source::Error;
  switch (r.error) {
    case EventError::kNone: return "none";
    case EventError::kConnection: return "connection";
    case EventError::kTimeout: return "timeout";
    case EventError::kAccessDenied: return "access";
    case EventError::kWrongKey: return "key";
    case EventError::kHttpStatus: return "http";
    case EventError::kInvalidResponse:
    case EventError::kWrongDate: return "invalid";
    case EventError::kScriptInternal: return "internal";
    case EventError::kScriptOther: return "script";
  }
  return "none";
}

const char* calendarOutcomeCode(CalendarOutcome outcome) {
  switch (outcome) {
    case CalendarOutcome::kUnchanged: return "unchanged";
    case CalendarOutcome::kSaved: return "saved";
    case CalendarOutcome::kRejected: return "rejected";
    case CalendarOutcome::kSaveFailed: return "save_failed";
    case CalendarOutcome::kRemoved: return "removed";
  }
  return "unchanged";
}

uint32_t elapsedSince(uint32_t startMs) {
  return millis() - startMs;
}

uint32_t remainingMs(uint32_t elapsed, uint32_t limit) {
  return elapsed >= limit ? 0 : limit - elapsed;
}

// Stato per la pagina. Contiene il nome della rete salvata ma MAI la sua
// password (§5.2), e dice se il calendario è collegato ma MAI codice, URL o
// chiave, nemmeno mascherati (§5.1 della v0.4).
String stateJson() {
  String out;
  out.reserve(896);
  out += "{\"saved\":";
  if (g_settings->hasWifi()) {
    appendJsonString(out, g_settings->wifiSsid);
  } else {
    out += "null";
  }
  out += ",\"linked\":";
  out += g_settings->hasCalendar() ? "true" : "false";
  out += ",\"guide\":";
  appendJsonString(out, CALENDAR_GUIDE_URL);
  appendJsonField(out, "idle_s", AP_IDLE_TIMEOUT_MS / 1000);
  appendJsonField(out, "left_s", remainingMs(elapsedSince(g_apStartMs), AP_MAX_ON_MS) / 1000);
  appendJsonField(out, "heartbeat_s", PORTAL_HEARTBEAT_MS / 1000);
  appendJsonField(out, "poll_s", PORTAL_POLL_MS / 1000);
  appendJsonField(out, "wifi_timeout_s", CHECK_WIFI_TIMEOUT_MS / 1000);
  appendJsonField(out, "rssi_excellent", RSSI_EXCELLENT_DBM);
  appendJsonField(out, "rssi_good", RSSI_GOOD_DBM);
  appendJsonField(out, "expected_status", CHECK_EXPECTED_STATUS);

  out += ",\"check\":{\"state\":";
  const CheckState state = g_checkState.load();
  // kDone conta come esito solo dopo che il ciclo principale l'ha gestito
  // (salvataggio compreso): prima la pagina vede ancora "in corso".
  const bool done = state == CheckState::kDone && g_doneHandled;
  if (state == CheckState::kIdle) {
    out += "\"idle\"";
  } else if (!done) {
    out += "\"running\"";
    appendJsonField(out, "step", std::max<uint8_t>(g_checkStep.load(), 1));
  } else {
    const Result& r = g_checkResult.net;
    out += "\"done\",\"ssid\":";
    appendJsonString(out, g_checkSsid);
    out += ",\"saved\":";
    out += g_wifiSaved ? "true" : "false";
    out += ",\"closing\":";
    out += g_closing ? "true" : "false";
    out += ",\"error\":\"";
    out += errorCode(r, g_wifiSaved);
    out += "\",\"calendar\":{\"linked\":";
    out += g_checkResult.linked ? "true" : "false";
    out += ",\"tried\":";
    out += g_checkResult.eventsTried ? "true" : "false";
    out += ",\"outcome\":\"";
    out += calendarOutcomeCode(g_calOutcome);
    out += "\",\"error\":\"";
    out += eventErrorCode(g_checkResult.events);
    out += '"';
    appendJsonField(out, "http_status", g_checkResult.events.httpStatus);
    appendJsonField(out, "total", g_checkResult.eventsTotal);
    appendJsonField(out, "ignored", g_checkResult.ignored);
    appendJsonField(out, "ms", g_checkResult.events.totalMs);
    out += '}';
    appendJsonField(out, "wifi_reason", r.wifiReason);
    appendJsonField(out, "tls_error", r.tlsError);
    appendJsonField(out, "http_status", r.httpStatus);
    appendJsonField(out, "assoc_ms", r.assocMs);
    appendJsonField(out, "ip_ms", r.ipMs);
    appendJsonField(out, "dns_ms", r.dnsMs);
    appendJsonField(out, "https_ms", r.httpsMs);
    appendJsonField(out, "total_ms", r.totalMs);
    if (g_closing) {
      appendJsonField(out, "close_s",
                      (remainingMs(elapsedSince(g_closingAtMs), PORTAL_RESULT_SHOW_MS) + 999) / 1000);
    }
  }
  out += "}}";
  return out;
}

String scanJson() {
  String out;
  out.reserve(64 + g_networks.size() * 64);
  out += "{\"scanning\":";
  out += g_scanning ? "true" : "false";
  out += ",\"networks\":[";
  for (size_t i = 0; i < g_networks.size(); ++i) {
    if (i > 0) out += ',';
    out += "{\"ssid\":";
    appendJsonString(out, g_networks[i].ssid);
    appendJsonField(out, "rssi", g_networks[i].rssi);
    out += ",\"open\":";
    out += g_networks[i].open ? "true" : "false";
    out += '}';
  }
  out += "]}";
  return out;
}

// --- Server web -------------------------------------------------------------

void sendJson(int code, const String& body) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", body);
}

void sendJsonError(int code, const char* error) {
  sendJson(code, String("{\"error\":\"") + error + "\"}");
}

// Captive portal: il telefono, appena collegato, prova ad aprire un suo
// indirizzo di controllo (per esempio connectivitycheck.gstatic.com o
// captive.apple.com). Il nostro DNS gli risponde con l'indirizzo della
// cornice, e qui lo rimandiamo alla pagina: il telefono capisce che serve
// una pagina di accesso e la apre da solo.
void redirectToPortal() {
  server.sendHeader("Location", String("http://") + kApIp.toString() + "/", true);
  server.send(302, "text/plain", "");
}

// true se la richiesta era per un altro nome (arrivata qui grazie al DNS).
bool isForeignHost() {
  String host = server.hostHeader();
  const int colon = host.indexOf(':');
  if (colon >= 0) {
    host = host.substring(0, colon);
  }
  return host.length() > 0 && host != kApIp.toString();
}

// Le richieste di controllo del telefono NON contano come attività: solo le
// richieste alla pagina (§5.3). Altrimenti un telefono collegato con la
// pagina chiusa terrebbe acceso l'hotspot fino al tetto massimo.
void handleRoot() {
  if (isForeignHost()) {
    redirectToPortal();
    return;
  }
  touchActivity();
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", portal_page::kHtml, sizeof(portal_page::kHtml) - 1);
}

void handleState() {
  touchActivity();
  sendJson(200, stateJson());
}

void handleScan() {
  touchActivity();
  if (server.hasArg("refresh")) {
    startScan();
  }
  sendJson(200, scanJson());
}

void handleConnect() {
  touchActivity();
  const CheckState state = g_checkState.load();
  if (state == CheckState::kRunning || g_closing) {
    sendJsonError(409, "busy");
    return;
  }

  String ssid;
  String pass;
  if (server.arg("saved") == "1") {
    // "Mantieni questa rete": la password salvata resta nella cornice, la
    // pagina non l'ha mai vista.
    if (!g_settings->hasWifi()) {
      sendJsonError(400, "no_saved");
      return;
    }
    ssid = g_settings->wifiSsid;
    pass = g_settings->wifiPass;
  } else {
    ssid = server.arg("ssid");
    pass = server.arg("pass");
    // Limiti di WPA2 e di ESP-IDF, in byte: nome fino a 32, password da 8 a
    // 63 (oppure vuota per le reti aperte).
    if (ssid.length() == 0) {
      sendJsonError(400, "ssid_empty");
      return;
    }
    if (ssid.length() > 32) {
      sendJsonError(400, "ssid_long");
      return;
    }
    if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 63)) {
      sendJsonError(400, "pass_length");
      return;
    }
  }

  // Calendario (§5.1 della v0.4). Il codice si controlla qui, prima di
  // provare la rete; campo vuoto = il collegamento salvato resta com'è.
  String code = server.arg("cal_code");
  code.trim();
  const bool removeCalendar = server.arg("cal_remove") == "1";
  CalendarAction action = CalendarAction::kKeep;
  String calUrl;
  String calKey;
  if (code.length() > 0) {
    if (removeCalendar) {
      sendJsonError(400, "code_and_remove");
      return;
    }
    const calendar_code::Parsed parsed = calendar_code::parse(code.c_str());
    switch (parsed.error) {
      case calendar_code::Error::kNone: break;
      case calendar_code::Error::kMissingKey: sendJsonError(400, "code_no_key"); return;
      case calendar_code::Error::kTestUrl: sendJsonError(400, "code_dev"); return;
      case calendar_code::Error::kInvalid: sendJsonError(400, "code_invalid"); return;
    }
    action = CalendarAction::kNew;
    calUrl = parsed.url;
    calKey = parsed.key;
  } else if (removeCalendar) {
    action = CalendarAction::kRemove;
  } else if (g_settings->hasCalendar()) {
    calUrl = g_settings->calUrl;
    calKey = g_settings->calKey;
  }
  g_calAction = action;
  g_checkCalUrl = calUrl;
  g_checkCalKey = calKey;

  // Se una scansione è in corso il task della prova aspetta che finisca:
  // l'elenco va comunque raccolto prima di iniziare il collegamento.
  if (!startCheck(ssid, pass)) {
    sendJsonError(500, "busy");
    return;
  }
  sendJson(202, "{\"ok\":true}");
}

void handleNotFound() {
  redirectToPortal();
}

// --- Hotspot ----------------------------------------------------------------

String makeApSsid() {
  // Stesso MAC stampato in seriale all'avvio: le ultime due cifre del nome
  // si possono confrontare con la seriale.
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  char ssid[24];
  snprintf(ssid, sizeof(ssid), "%s%02X%02X", AP_SSID_PREFIX, mac[4], mac[5]);
  return String(ssid);
}

// Password casuale dell'hotspot. esp_random() è il generatore hardware
// dell'ESP32: dà numeri veramente casuali quando la radio è accesa, per
// questo startRadio() accende il WiFi prima di chiamarla. Lo scarto dei
// byte >= 248 (8 x 31) evita che alcuni caratteri escano più spesso.
String generateApPassword() {
  const size_t alphabetLen = strlen(AP_PASS_ALPHABET);
  const uint32_t limit = 256 - (256 % alphabetLen);
  String pass;
  while (pass.length() < AP_PASS_LEN) {
    uint32_t random = esp_random();
    for (int i = 0; i < 4 && pass.length() < AP_PASS_LEN; ++i) {
      const uint32_t byte = random & 0xFF;
      random >>= 8;
      if (byte < limit) {
        pass += AP_PASS_ALPHABET[byte % alphabetLen];
      }
    }
  }
  return pass;
}

void printStationChanges() {
  const int joined = g_stationsJoined.exchange(0);
  const int left = g_stationsLeft.exchange(0);
  for (int i = 0; i < joined; ++i) {
    Serial.printf("Hotspot: dispositivo collegato (%u collegati)\n", WiFi.softAPgetStationNum());
  }
  for (int i = 0; i < left; ++i) {
    Serial.printf("Hotspot: dispositivo scollegato (%u collegati)\n", WiFi.softAPgetStationNum());
  }
}

void stopPortal() {
  server.stop();
  dnsServer.stop();
  if (g_scanning) {
    WiFi.scanDelete();
    g_scanning = false;
  }
  // Solo STA: l'hotspot si spegne, il collegamento alla rete di casa (se
  // c'è) resta, e la prova con la rete salvata può partire subito.
  WiFi.mode(WIFI_STA);
}

}  // namespace

void startRadio(settings::Settings& s) {
  // Le credenziali le salva solo il modulo settings (vedi connectivity_check).
  WiFi.persistent(false);
  // AP+STA fin dall'inizio: l'hotspot serve la pagina, la parte STA serve
  // alla scansione delle reti e alla prova del collegamento, senza dover
  // spegnere l'hotspot.
  WiFi.mode(WIFI_AP_STA);

  if (s.apPass.length() < AP_PASS_LEN) {
    s.apPass = generateApPassword();
    if (settings::saveApPass(s.apPass)) {
      Serial.println("Password dell'hotspot generata e salvata");
    } else {
      Serial.println("ERRORE: password dell'hotspot generata ma non salvata");
    }
  }
}

Outcome run(settings::Settings& s) {
  g_settings = &s;
  Outcome outcome;

  static bool eventsRegistered = false;
  if (!eventsRegistered) {
    WiFi.onEvent(onApEvent, ARDUINO_EVENT_WIFI_AP_STACONNECTED);
    WiFi.onEvent(onApEvent, ARDUINO_EVENT_WIFI_AP_STADISCONNECTED);
    eventsRegistered = true;
  }

  const String apSsid = makeApSsid();
  // WPA2 con la password generata. Il canale è solo quello di partenza:
  // collegandosi alla rete di casa l'hotspot passa al canale del router.
  if (!WiFi.softAP(apSsid.c_str(), s.apPass.c_str(), AP_CHANNEL, 0, AP_MAX_CLIENTS)) {
    Serial.println("ERRORE: hotspot non avviato");
  }
  WiFi.softAPConfig(kApIp, kApIp, IPAddress(255, 255, 255, 0));
  // Opzione DHCP 114 (RFC 8910): dice ai telefoni recenti l'indirizzo della
  // pagina già al collegamento, in aggiunta al trucco del DNS.
  WiFi.AP.enableDhcpCaptivePortal();
  // DNS "pigliatutto": ogni nome risolve nell'indirizzo della cornice.
  dnsServer.start(kDnsPort, "*", kApIp);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/scan", HTTP_GET, handleScan);
  server.on("/api/connect", HTTP_POST, handleConnect);
  server.onNotFound(handleNotFound);
  server.begin();

  // La password dell'hotspot si può stampare (è anche sul display); quella
  // della rete di casa mai.
  Serial.printf("Hotspot aperto: %s, password %s, pagina http://%s\n", apSsid.c_str(),
                s.apPass.c_str(), kApIp.toString().c_str());

  g_apStartMs = millis();
  touchActivity();
  startScan();

  // Schermata 1, una volta sola. Il refresh dura qualche secondo: nel
  // frattempo le richieste della pagina aspettano, ma l'hotspot è già attivo.
  screens::showInstructions(apSsid, s.apPass);

  uint32_t nextLogAt = AP_STATUS_LOG_INTERVAL_MS;
  const char* reason = nullptr;
  while (reason == nullptr) {
    server.handleClient();
    collectScan();
    printStationChanges();

    const CheckState state = g_checkState.load();
    if (state == CheckState::kDone && !g_doneHandled) {
      handleCheckDone();
    }

    // L'istante dell'ultima attività va letto PRIMA di millis(): se un
    // evento lo aggiornasse tra le due letture, la differenza diventerebbe
    // negativa e, con i numeri senza segno, enorme.
    const uint32_t lastActivity = g_lastActivityMs.load();
    const uint32_t now = millis();
    const uint32_t onFor = now - g_apStartMs;
    const uint32_t idleFor = now - lastActivity;

    if (g_closing) {
      // Esito riuscito: la pagina lo mostra per PORTAL_RESULT_SHOW_MS, poi
      // l'hotspot si spegne anche oltre il tetto massimo.
      if (now - g_closingAtMs >= PORTAL_RESULT_SHOW_MS) {
        reason = "configurazione completata";
        outcome.configured = true;
      }
    } else if (state != CheckState::kRunning) {
      // Durante una prova si aspetta la sua fine (al massimo ~45 s), anche
      // oltre i limiti: interromperla lascerebbe la radio a metà.
      if (onFor >= AP_MAX_ON_MS) {
        reason = "tetto massimo raggiunto";
      } else if (idleFor >= AP_IDLE_TIMEOUT_MS) {
        reason = "inattivita'";
      } else if (onFor >= nextLogAt) {
        // Dice quale dei due limiti spegnerà l'hotspot: negli ultimi minuti
        // prima del tetto massimo è il tetto, anche con la pagina in uso.
        const uint32_t idleLeft = remainingMs(idleFor, AP_IDLE_TIMEOUT_MS);
        const uint32_t capLeft = remainingMs(onFor, AP_MAX_ON_MS);
        const bool capFirst = capLeft <= idleLeft;
        Serial.printf("Hotspot: si spegne tra %lu s (%s)\n",
                      static_cast<unsigned long>((std::min(idleLeft, capLeft) + 999) / 1000),
                      capFirst ? "tetto massimo" : "senza attivita'");
        // Prossima riga al multiplo successivo dell'intervallo, anche se
        // una prova lunga ne ha fatte saltare alcune.
        nextLogAt = (onFor / AP_STATUS_LOG_INTERVAL_MS + 1) * AP_STATUS_LOG_INTERVAL_MS;
      }
    }
    // Lascia tempo agli altri task (WiFi, DNS, prova di connettività).
    delay(2);
  }

  stopPortal();
  Serial.printf("Hotspot spento: %s\n", reason);

  if (outcome.configured) {
    outcome.ssid = g_settings->wifiSsid;
    outcome.check = g_checkResult;
  }
  return outcome;
}

}  // namespace wifi_portal
