// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "screens.h"

#include <SPI.h>
#include <GxEPD2_BW.h>

#include <functional>

#include <Fonts/FreeMonoBold18pt7b.h>
#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>

#include "board_pins.h"
#include "display_power.h"
#include "time_sync.h"

namespace screens {

namespace {

// Display bianco/nero 800x480 con controller GDEW075T7 (Waveshare 7.5" V2).
// Il secondo parametro del template è l'altezza del buffer in RAM: con
// l'altezza intera l'immagine sta tutta in memoria (800x480 / 8 = 48 000
// byte) e viene inviata al pannello in un colpo solo.
GxEPD2_BW<GxEPD2_750_T7, GxEPD2_750_T7::HEIGHT> display(
    GxEPD2_750_T7(PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST, PIN_EPD_BUSY));

void initDisplay() {
  // Il bus SPI va configurato con i nostri pin prima di inizializzare il
  // display: altrimenti la libreria userebbe i pin SPI predefiniti dell'ESP32
  // (18 e 23), che sulla nostra breadboard non sono collegati. Va rifatto a
  // ogni schermata perché display.end() chiude il bus.
  SPI.begin(PIN_EPD_SCK, PIN_EPD_MISO, PIN_EPD_MOSI, PIN_EPD_CS);

  // Parametri di init:
  // - SERIAL_BAUD: attiva la diagnostica seriale di GxEPD2 (stampa i tempi
  //   di attesa del pin BUSY e gli eventuali "Busy Timeout!");
  // - true: il pannello è appena stato alimentato (PWR era basso), quindi il
  //   controller non ricorda nulla e serve un refresh completo;
  // - EPD_RESET_PULSE_MS: durata dell'impulso su RST (vedi board_pins.h);
  // - false: RST pilotato normalmente (alto/basso), come vuole la driver HAT.
  display.init(SERIAL_BAUD, true, EPD_RESET_PULSE_MS, false, SPI,
               SPISettings(EPD_SPI_HZ, MSBFIRST, SPI_MODE0));
  display.setRotation(EPD_ROTATION);
}

// Il controller tiene BUSY basso mentre lavora. Se dopo un'operazione è
// ancora basso, la libreria ha smesso di aspettare per timeout.
bool displayStillBusy() {
  return digitalRead(PIN_EPD_BUSY) == LOW;
}

// Unico punto in cui si decide l'esito del refresh. BUSY va letto una volta
// sola, subito dopo il refresh: da qui in poi tutti i messaggi usano questo
// esito, così non possono contraddirsi.
RefreshOutcome classifyRefresh(uint32_t refreshMs) {
  if (displayStillBusy()) {
    return RefreshOutcome::kBusyTimeout;
  }
  // Con BUSY scollegato il pin flottante può sembrare subito "libero": le
  // attese finiscono in un attimo e il refresh pare riuscito anche se il
  // pannello non ha ridisegnato nulla (vedi EPD_FULL_REFRESH_MIN_MS).
  if (refreshMs < EPD_FULL_REFRESH_MIN_MS) {
    return RefreshOutcome::kTooShort;
  }
  return RefreshOutcome::kOk;
}

void printRefreshResult(RefreshOutcome outcome, uint32_t refreshMs) {
  const unsigned long ms = static_cast<unsigned long>(refreshMs);
  switch (outcome) {
    case RefreshOutcome::kOk:
      Serial.printf("Refresh completo: %lu ms\n", ms);
      break;
    case RefreshOutcome::kBusyTimeout:
      Serial.printf("Refresh NON riuscito: timeout BUSY (durata %lu ms)\n", ms);
      break;
    case RefreshOutcome::kTooShort:
      Serial.printf(
          "Refresh NON verificato: durata %lu ms, troppo breve (minimo atteso %lu ms)\n",
          ms, static_cast<unsigned long>(EPD_FULL_REFRESH_MIN_MS));
      break;
  }
}

// Lista di controllo stampata in caso di errore. Dice quale dei due casi si
// è verificato e mette per primo il controllo più probabile.
void printErrorChecklist(RefreshOutcome outcome) {
  if (outcome == RefreshOutcome::kTooShort) {
    Serial.println("ERRORE: refresh troppo breve, il pin BUSY probabilmente non e' collegato.");
    Serial.println("Controlla, a scheda scollegata:");
    Serial.printf("  - BUSY collegato a GPIO %d?\n", PIN_EPD_BUSY);
    Serial.printf("  - PWR alto? Il pin PWR della driver board e' su GPIO %d?\n", PIN_EPD_PWR);
  } else {
    Serial.println("ERRORE: il display non ha risposto (timeout del pin BUSY).");
    Serial.println("Controlla, a scheda scollegata:");
    Serial.printf("  - PWR alto? Il pin PWR della driver board e' su GPIO %d?\n", PIN_EPD_PWR);
    Serial.printf("  - BUSY collegato a GPIO %d?\n", PIN_EPD_BUSY);
  }
  Serial.println("  - VCC sul pin 3V della D32 (non 5V/USB)?");
  Serial.println("  - Cavo a 9 poli inserito bene sulla driver board?");
  Serial.println("  - Cavo piatto del pannello inserito a fondo, blocchetto chiuso?");
}

// Ciclo completo di una schermata (§3 della specifica): la driver board è
// accesa solo qui dentro. Waveshare avverte che un pannello alimentato
// senza refresh in corso può danneggiarsi, quindi durante l'attesa del
// portale (anche per minuti) PWR resta basso.
RefreshOutcome refresh(const char* name, const std::function<void()>& draw) {
  Serial.printf("Display: schermata \"%s\"\n", name);

  // Accensione della driver board: senza PWR alto il pannello resta spento
  // anche con VCC collegato.
  display_power::on();
  Serial.println("PWR: driver board accesa");
  initDisplay();

  display.setFullWindow();
  display.fillScreen(GxEPD_WHITE);
  draw();

  // display(false) = refresh completo: trasferisce l'immagine, aspetta che
  // il pannello abbia finito (BUSY torna alto) e spegne i generatori di
  // tensione del pannello. L'esito si decide una volta sola, qui.
  const uint32_t refreshStart = millis();
  display.display(false);
  const uint32_t refreshMs = millis() - refreshStart;
  const RefreshOutcome outcome = classifyRefresh(refreshMs);
  printRefreshResult(outcome, refreshMs);

  // Spegnimento, eseguito anche in caso di errore. hibernate() mette il
  // controller in sonno profondo; end() mette in alta impedenza i pin di
  // controllo, così non spingono corrente nella driver board spenta.
  display.hibernate();
  display.end();
  display_power::off();
  Serial.println("PWR: driver board spenta");

  if (outcome != RefreshOutcome::kOk) {
    printErrorChecklist(outcome);
  }
  return outcome;
}

// --- Impaginazione ---------------------------------------------------------

constexpr int16_t kMarginX = 40;   // margine sinistro del testo
constexpr int16_t kIndentX = 64;   // rientro dei dati da copiare (nome, password, indirizzo)
constexpr int16_t kLine12 = 38;    // interlinea dei font da 12 punti
constexpr int16_t kLine18 = 54;    // interlinea dei font da 18 punti

// Bordo nero di 2 px a 4 px dai margini, come nella v0.1.
void drawBorder() {
  const int16_t w = display.width();
  const int16_t h = display.height();
  display.drawRect(4, 4, w - 8, h - 8, GxEPD_BLACK);
  display.drawRect(5, 5, w - 10, h - 10, GxEPD_BLACK);
}

int16_t textWidth(const String& text) {
  int16_t x1 = 0;
  int16_t y1 = 0;
  uint16_t w = 0;
  uint16_t h = 0;
  display.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
  return static_cast<int16_t>(w) + x1;
}

// I font di Adafruit GFX contengono solo i caratteri ASCII stampabili, e
// fino alla v0.6 il display resta in ASCII (§6): ogni carattere non ASCII
// del nome di una rete diventa un solo "?". In UTF-8 un carattere accentato
// occupa più byte: i byte di continuazione (10xxxxxx) si saltano.
String toDisplayAscii(const String& text) {
  String out;
  out.reserve(text.length());
  for (size_t i = 0; i < text.length(); ++i) {
    const uint8_t c = static_cast<uint8_t>(text[i]);
    if (c >= 0x20 && c < 0x7F) {
      out += static_cast<char>(c);
    } else if ((c & 0xC0) != 0x80) {
      out += '?';
    }
  }
  return out;
}

// Scrive una riga a partire da x; se è troppo larga la accorcia con "...".
void drawFitted(const String& text, int16_t x, int16_t baselineY) {
  const int16_t maxWidth = display.width() - x - kMarginX / 2;
  String shown = text;
  if (textWidth(shown) > maxWidth) {
    while (shown.length() > 0 && textWidth(shown + "...") > maxWidth) {
      shown.remove(shown.length() - 1);
    }
    shown += "...";
  }
  display.setCursor(x, baselineY);
  display.print(shown);
}

// Scrive un testo andando a capo tra le parole; restituisce la linea di base
// della riga successiva.
int16_t drawWrapped(const String& text, int16_t x, int16_t baselineY, int16_t lineHeight) {
  const int16_t maxWidth = display.width() - x - kMarginX;
  String line;
  int start = 0;
  while (start <= static_cast<int>(text.length())) {
    int space = text.indexOf(' ', start);
    if (space < 0) space = text.length();
    const String word = text.substring(start, space);
    const String candidate = line.length() == 0 ? word : line + " " + word;
    if (line.length() > 0 && textWidth(candidate) > maxWidth) {
      display.setCursor(x, baselineY);
      display.print(line);
      baselineY += lineHeight;
      line = word;
    } else {
      line = candidate;
    }
    start = space + 1;
  }
  if (line.length() > 0) {
    display.setCursor(x, baselineY);
    display.print(line);
    baselineY += lineHeight;
  }
  return baselineY;
}

int16_t drawTitle(const String& title, int16_t baselineY) {
  display.setFont(&FreeSansBold18pt7b);
  return drawWrapped(title, kMarginX, baselineY, kLine18);
}

String apUrl() {
  char url[24];
  snprintf(url, sizeof(url), "http://%u.%u.%u.%u", AP_IP[0], AP_IP[1], AP_IP[2], AP_IP[3]);
  return String(url);
}

// Testo dell'errore ai passi 1-2 per la schermata 2 (solo ASCII).
String wifiErrorText(const connectivity_check::Result& r) {
  using connectivity_check::Error;
  switch (r.error) {
    case Error::kNetworkNotFound: return "rete non trovata";
    case Error::kWrongPassword: return "password errata";
    case Error::kNoIpAddress: return "nessun indirizzo IP";
    case Error::kAssociationTimeout: return "nessuna risposta";
    default: return "codice WiFi " + String(r.wifiReason);
  }
}

}  // namespace

RefreshOutcome showBlank() {
  // Nessun disegno: il refresh completo del pannello tutto bianco pilota
  // ogni pixel, quindi cancella anche eventuali tracce delle immagini
  // precedenti.
  return refresh("Pulizia", [] {});
}

RefreshOutcome showInstructions(const String& apSsid, const String& apPass) {
  return refresh("Istruzioni", [&] {
    drawBorder();
    display.setTextColor(GxEPD_BLACK);
    int16_t y = drawTitle("Configura Almanacco", 90);

    y += kLine12;
    display.setFont(&FreeSans12pt7b);
    display.setCursor(kMarginX, y);
    display.print("1. Collegati alla rete WiFi");
    y += kLine18;
    // Font a spaziatura fissa per i dati da ricopiare sul telefono: ogni
    // carattere è ben distinto.
    display.setFont(&FreeMonoBold18pt7b);
    drawFitted(toDisplayAscii(apSsid), kIndentX, y);
    y += kLine12 + 6;
    display.setFont(&FreeSans12pt7b);
    display.setCursor(kIndentX, y);
    display.print("Password:");
    y += kLine18;
    display.setFont(&FreeMonoBold18pt7b);
    drawFitted(apPass, kIndentX, y);

    y += kLine18 + kLine12;
    display.setFont(&FreeSans12pt7b);
    display.setCursor(kMarginX, y);
    display.print("2. Apri la pagina");
    y += kLine18;
    display.setFont(&FreeMonoBold18pt7b);
    drawFitted(apUrl(), kIndentX - 16, y);
    y += kLine12 + 4;
    display.setFont(&FreeSans12pt7b);
    display.setCursor(kIndentX, y);
    display.print("(di solito si apre da sola)");

    // Il numero di minuti viene dalla costante, arrotondato per eccesso.
    const unsigned minutes = (AP_IDLE_TIMEOUT_MS + 59999UL) / 60000UL;
    char idleLine[48];
    snprintf(idleLine, sizeof(idleLine), "se non la usi per %u %s.", minutes,
             minutes == 1 ? "minuto" : "minuti");
    y = display.height() - 40 - 2 * kLine12;
    display.setCursor(kMarginX, y);
    display.print("La rete Almanacco si spegne");
    display.setCursor(kMarginX, y + kLine12);
    display.print(idleLine);
  });
}

RefreshOutcome showResult(const String& wifiSsid, const connectivity_check::Result& result,
                          const String& timeLine, const String& nextUpdateLine) {
  using connectivity_check::Step;
  return refresh("Esito", [&] {
    drawBorder();
    display.setTextColor(GxEPD_BLACK);
    const bool credentialsOk = result.credentialsValid();
    int16_t y = drawTitle(credentialsOk ? "Configurazione completata" : "Rete non raggiungibile", 90);

    y += kLine12;
    display.setFont(&FreeSans12pt7b);
    drawFitted("Rete: " + toDisplayAscii(wifiSsid), kMarginX, y);
    y += kLine12 + 8;
    display.setCursor(kMarginX, y);
    if (!credentialsOk) {
      display.print("Errore: " + wifiErrorText(result));
    } else if (result.ok) {
      display.print("Internet: OK");
    } else {
      display.printf("Internet: errore (%s)", connectivity_check::stepName(result.failedStep));
    }
    if (timeLine.length() > 0) {
      y += kLine12 + 8;
      display.setCursor(kMarginX, y);
      display.print(timeLine);
    }

    y += 2 * kLine12 + 8;
    display.setFont(&FreeSans12pt7b);
    drawFitted(nextUpdateLine, kMarginX, y);
    display.setCursor(kMarginX, y + kLine12);
    display.print("Premi RESET per riconfigurarla.");
  });
}

RefreshOutcome showNotConfigured() {
  return refresh("Configurazione non completata", [] {
    drawBorder();
    display.setTextColor(GxEPD_BLACK);
    int16_t y = drawTitle("Configurazione non completata", 90);
    y += kLine12;
    display.setFont(&FreeSans12pt7b);
    display.setCursor(kMarginX, y);
    display.print("Nessuna rete WiFi salvata.");
    display.setCursor(kMarginX, y + kLine12);
    display.print("Premi RESET per riprovare.");
  });
}

RefreshOutcome showCycle(const cycle_state::State& st, const String& nextUpdateLine) {
  using cycle_state::Outcome;
  return refresh("Prova del ciclo orario", [&] {
    drawBorder();
    display.setTextColor(GxEPD_BLACK);
    int16_t y = drawTitle("Almanacco v0.3", 90);

    // Ultimo aggiornamento RIUSCITO (non l'ora attuale): se la rete manca,
    // chi guarda la cornice capisce da quanto i dati non si aggiornano.
    y += kLine18 + 8;
    display.setFont(&FreeSansBold18pt7b);
    if (st.everSynced) {
      char line[40];
      char hhmm[8];
      time_sync::formatLocal(hhmm, sizeof(hhmm), static_cast<time_t>(st.lastSyncS), "%H:%M");
      snprintf(line, sizeof(line), "Aggiornato alle %s", hhmm);
      display.setCursor(kMarginX, y);
      display.print(line);
      y += kLine18;
      time_sync::formatDayDate(line, sizeof(line), static_cast<time_t>(st.lastSyncS));
      display.setCursor(kMarginX, y);
      display.print(line);
    } else {
      display.setCursor(kMarginX, y);
      display.print("Ora non disponibile");
    }

    y += kLine18 + kLine12;
    display.setFont(&FreeSans12pt7b);
    char line[64];
    snprintf(line, sizeof(line), "Risvegli: %lu (falliti: %lu)",
             static_cast<unsigned long>(st.wakeCount), static_cast<unsigned long>(st.failedCount));
    display.setCursor(kMarginX, y);
    display.print(line);

    y += kLine12;
    char seconds[16];
    time_sync::formatDecimal(seconds, sizeof(seconds), st.lastRadioMs / 1000.0, 1);
    const bool lastOk = st.lastOutcome == Outcome::kOk;
    snprintf(line, sizeof(line), "Ultima connessione: %s, %s s", lastOk ? "OK" : "errore", seconds);
    display.setCursor(kMarginX, y);
    display.print(line);

    if (!lastOk) {
      y += kLine12;
      char hhmm[8];
      time_sync::formatLocal(hhmm, sizeof(hhmm), static_cast<time_t>(st.lastAttemptS), "%H:%M");
      String text = String("Ultimo tentativo ") + hhmm + ": errore (" +
                    cycle_state::outcomeText(st.lastOutcome);
      if (st.lastOutcome == Outcome::kAssociationOther) {
        text += ", codice WiFi " + String(st.lastWifiReason);
      }
      text += ")";
      drawFitted(text, kMarginX, y);
    }

    // Deriva stimata, quella usata per correggere i sonni (§6 della v0.3.1).
    y += kLine12;
    if (st.driftEstimateValid) {
      char drift[16];
      time_sync::formatDecimal(drift, sizeof(drift), st.driftEstimatePct, 1, true);
      snprintf(line, sizeof(line), "Deriva stimata: %s %%", drift);
    } else {
      snprintf(line, sizeof(line), "Deriva stimata: non ancora misurata");
    }
    display.setCursor(kMarginX, y);
    display.print(line);

    y += kLine12;
    snprintf(line, sizeof(line), "Risvegli anticipati: %lu", static_cast<unsigned long>(st.earlyCount));
    display.setCursor(kMarginX, y);
    display.print(line);

    y += 2 * kLine12;
    drawFitted(nextUpdateLine, kMarginX, y);
  });
}

}  // namespace screens
