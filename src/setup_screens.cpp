// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "setup_screens.h"

#include "board_pins.h"
#include "fonts/fonts.h"
#include "text_encoding.h"
#include "text_layout.h"

namespace setup_screens {

namespace {

constexpr int16_t kTitleLine = 40;     // righe in titolo_36
constexpr int16_t kTitleBaseline = 30;
constexpr int16_t kTextLine = 26;      // righe in testo_20
constexpr int16_t kTextBaseline = 19;
constexpr int16_t kParagraphGap = 12;  // tra un'informazione e la successiva
constexpr int16_t kSectionGap = 28;    // tra un passo e il successivo

// Pagina di testo dentro la zona sicura, riempita dall'alto in basso. I testi
// arrivano in UTF-8 e vanno a capo da soli.
class Page {
 public:
  Page(Adafruit_GFX& gfx, uint16_t color) : gfx_(gfx) {
    gfx_.setTextWrap(false);
    gfx_.setTextColor(color);
  }

  void title(const String& utf8) { print(fonts::titolo_36, utf8, kTitleLine, kTitleBaseline); }
  void text(const String& utf8) { print(fonts::testo_20, utf8, kTextLine, kTextBaseline); }
  void gap(int16_t height) { y_ += height; }

  // Sposta la penna perché height pixel arrivino in fondo alla zona sicura.
  void fromBottom(int16_t height) { y_ = SAFE_HEIGHT - height; }

 private:
  void print(const GFXfont& font, const String& utf8, int16_t lineHeight, int16_t baseline) {
    char encoded[256];
    char line[96];
    text_encoding::encode(encoded, sizeof(encoded), utf8.c_str());
    gfx_.setFont(&font);
    const char* rest = encoded;
    while (*rest != '\0') {
      rest = text_layout::takeLine(font, rest, SAFE_WIDTH, line, sizeof(line));
      gfx_.setCursor(SAFE_X, SAFE_Y + y_ + baseline);
      gfx_.print(line);
      y_ += lineHeight;
    }
  }

  Adafruit_GFX& gfx_;
  int16_t y_ = 0;
};

String apUrl() {
  char url[24];
  snprintf(url, sizeof(url), "http://%u.%u.%u.%u", AP_IP[0], AP_IP[1], AP_IP[2], AP_IP[3]);
  return String(url);
}

// Testo dell'errore ai passi 1-2 per la schermata 2.
String wifiErrorText(const connectivity_check::Result& r) {
  using connectivity_check::Error;
  switch (r.error) {
    case Error::kNetworkNotFound: return "rete non trovata";
    case Error::kWrongPassword: return "password errata";
    case Error::kNoIpAddress: return "nessun indirizzo IP";
    case Error::kAssociationTimeout: return "nessuna risposta";
    default: return String("codice WiFi ") + String(r.wifiReason);
  }
}

// Riga del calendario per la schermata 2, vuota se la richiesta non si è
// potuta fare per un errore del WiFi (che è già scritto sopra).
String calendarLine(const setup_check::Outcome& check) {
  if (!check.linked) {
    return "Calendario: non collegato";
  }
  if (!check.net.credentialsValid()) {
    return "";
  }
  if (!check.eventsTried) {
    return String("Calendario: errore (") + connectivity_check::stepName(check.net.failedStep) + ")";
  }
  if (!check.events.ok) {
    char error[32];
    event_source::formatError(error, sizeof(error), check.events.error, check.events.httpStatus);
    return String("Calendario: errore (") + error + ")";
  }
  return String("Calendario: OK, ") + String(check.eventsTotal) +
         (check.eventsTotal == 1 ? " evento oggi" : " eventi oggi");
}

}  // namespace

void drawInstructions(Adafruit_GFX& gfx, uint16_t black, const String& apSsid,
                      const String& apPass) {
  Page page(gfx, black);
  page.title("Configura Almanacco");
  page.gap(kSectionGap);
  // Nome, password e indirizzo in grande: vanno ricopiati sul telefono.
  page.text("1. Collegati alla rete WiFi");
  page.gap(kParagraphGap);
  page.title(apSsid);
  page.gap(kParagraphGap);
  page.text("Password:");
  page.gap(kParagraphGap);
  page.title(apPass);
  page.gap(kSectionGap);
  page.text("2. Apri la pagina");
  page.gap(kParagraphGap);
  page.title(apUrl());
  page.gap(kParagraphGap);
  page.text("(di solito si apre da sola)");

  // Il numero di minuti viene dalla costante, arrotondato per eccesso.
  const unsigned minutes = (AP_IDLE_TIMEOUT_MS + 59999UL) / 60000UL;
  char idle[48];
  snprintf(idle, sizeof(idle), "se non la usi per %u %s.", minutes,
           minutes == 1 ? "minuto" : "minuti");
  page.fromBottom(2 * kTextLine);
  page.text("La rete Almanacco si spegne");
  page.text(idle);
}

void drawResult(Adafruit_GFX& gfx, uint16_t black, const String& wifiSsid,
                const setup_check::Outcome& check, const String& weatherLine,
                const String& timeLine, const String& nextUpdateLine) {
  const connectivity_check::Result& result = check.net;
  const bool credentialsOk = result.credentialsValid();
  Page page(gfx, black);
  page.title(credentialsOk ? "Configurazione completata" : "Rete non raggiungibile");
  page.gap(kSectionGap);

  const auto item = [&](const String& text) {
    if (text.length() > 0) {
      page.text(text);
      page.gap(kParagraphGap);
    }
  };
  item(String("Rete: ") + wifiSsid);
  if (!credentialsOk) {
    item(String("Errore: ") + wifiErrorText(result));
  } else if (check.internetOk()) {
    item("Internet: OK");
  } else {
    // Con il calendario la prova della rete si ferma al DNS: se quello è
    // riuscito, a mancare è la connessione sicura a Google.
    const connectivity_check::Step step =
        result.ok ? connectivity_check::Step::kHttps : result.failedStep;
    item(String("Internet: errore (") + connectivity_check::stepName(step) + ")");
  }
  item(calendarLine(check));
  item(weatherLine);
  item(timeLine);
  page.gap(kSectionGap - kParagraphGap);
  page.text(nextUpdateLine);
  page.text("Premi RESET per riconfigurarla.");
}

void drawNotConfigured(Adafruit_GFX& gfx, uint16_t black) {
  Page page(gfx, black);
  page.title("Configurazione non completata");
  page.gap(kSectionGap);
  page.text("Nessuna rete WiFi salvata.");
  page.text("Premi RESET per riprovare.");
}

}  // namespace setup_screens
