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
#include "portal_page.h"
#include "screens.h"

// Con il livello di log "verbose" la libreria WebServer stampa in seriale il
// corpo delle richieste, e quindi anche la password della rete di casa
// inviata dalla pagina. La specifica vieta di stamparla (§5.1, §8).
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
// La prova dura fino a 35 s ed è bloccante (TLS compreso). Se girasse nel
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
// Scritto dal task della prova prima di passare a kDone; letto dal task
// principale solo dopo aver visto kDone.
Result g_checkResult;
// Gestione dell'esito, solo nel task principale.
bool g_doneHandled = false;
bool g_checkSaved = false;
uint32_t g_savedAtMs = 0;

void onCheckStep(Step step) {
  g_checkStep.store(static_cast<uint8_t>(step));
}

void checkTask(void* /*arg*/) {
  // Se è in corso una scansione delle reti, la radio è impegnata a passare
  // da un canale all'altro: il collegamento parte quando ha finito.
  while (WiFi.scanComplete() == WIFI_SCAN_RUNNING) {
    delay(50);
  }
  g_checkResult = connectivity_check::run(g_checkSsid.c_str(), g_checkPass.c_str(), onCheckStep);
  g_checkState.store(CheckState::kDone);
  vTaskDelete(nullptr);
}

bool startCheck(const String& ssid, const String& pass) {
  g_checkSsid = ssid;
  g_checkPass = pass;
  g_checkStep.store(0);
  g_doneHandled = false;
  g_checkSaved = false;
  g_checkState.store(CheckState::kRunning);
  if (xTaskCreatePinnedToCore(checkTask, "conn_check", kCheckTaskStack, nullptr, 1, nullptr,
                              ARDUINO_RUNNING_CORE) != pdPASS) {
    Serial.println("ERRORE: impossibile avviare il task della prova di connettivita'");
    g_checkState.store(CheckState::kIdle);
    g_checkPass = "";
    return false;
  }
  return true;
}

// Chiamata dal ciclo principale quando la prova è finita: salva le
// credenziali solo se nome e password sono giusti (passi 1-2, §5.4.4).
void handleCheckDone() {
  g_doneHandled = true;
  touchActivity();
  if (g_checkResult.credentialsValid()) {
    if (settings::saveWifi(g_checkSsid, g_checkPass)) {
      g_settings->wifiSsid = g_checkSsid;
      g_settings->wifiPass = g_checkPass;
      g_checkSaved = true;
      g_savedAtMs = millis();
      Serial.printf("Rete salvata: %s\n", g_checkSsid.c_str());
    } else {
      Serial.println("ERRORE: impossibile salvare la rete nella flash");
      WiFi.disconnect();
    }
  } else {
    Serial.println("Credenziali non salvate: associazione o indirizzo IP non riusciti");
  }
  // La password non serve più: non la teniamo in memoria più del necessario.
  g_checkPass = "";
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

// Codici di errore per la pagina, che li traduce in frasi italiane.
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

uint32_t elapsedSince(uint32_t startMs) {
  return millis() - startMs;
}

uint32_t remainingMs(uint32_t elapsed, uint32_t limit) {
  return elapsed >= limit ? 0 : limit - elapsed;
}

// Stato per la pagina. Contiene il nome della rete salvata ma MAI la sua
// password (§5.2).
String stateJson() {
  String out;
  out.reserve(640);
  out += "{\"saved\":";
  if (g_settings->hasWifi()) {
    appendJsonString(out, g_settings->wifiSsid);
  } else {
    out += "null";
  }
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
    const Result& r = g_checkResult;
    out += "\"done\",\"ssid\":";
    appendJsonString(out, g_checkSsid);
    out += ",\"saved\":";
    out += g_checkSaved ? "true" : "false";
    out += ",\"error\":\"";
    out += errorCode(r, g_checkSaved);
    out += '"';
    appendJsonField(out, "wifi_reason", r.wifiReason);
    appendJsonField(out, "tls_error", r.tlsError);
    appendJsonField(out, "http_status", r.httpStatus);
    appendJsonField(out, "assoc_ms", r.assocMs);
    appendJsonField(out, "ip_ms", r.ipMs);
    appendJsonField(out, "dns_ms", r.dnsMs);
    appendJsonField(out, "https_ms", r.httpsMs);
    appendJsonField(out, "total_ms", r.totalMs);
    if (g_checkSaved) {
      appendJsonField(out, "close_s",
                      (remainingMs(elapsedSince(g_savedAtMs), PORTAL_RESULT_SHOW_MS) + 999) / 1000);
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
  if (state == CheckState::kRunning || g_checkSaved) {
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

    if (g_checkSaved) {
      // Esito riuscito: la pagina lo mostra per PORTAL_RESULT_SHOW_MS, poi
      // l'hotspot si spegne anche oltre il tetto massimo.
      if (now - g_savedAtMs >= PORTAL_RESULT_SHOW_MS) {
        reason = "configurazione completata";
        outcome.configured = true;
      }
    } else if (state != CheckState::kRunning) {
      // Durante una prova si aspetta la sua fine (al massimo ~35 s), anche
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
