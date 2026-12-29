// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "screens.h"

#include <SPI.h>
#include <GxEPD2_BW.h>

#include <functional>

#include "board_pins.h"
#include "center_target.h"
#include "day_screen.h"
#include "display_power.h"
#include "setup_screens.h"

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

}  // namespace

RefreshOutcome showBlank() {
  // Nessun disegno: il refresh completo del pannello tutto bianco pilota
  // ogni pixel, quindi cancella anche eventuali tracce delle immagini
  // precedenti.
  return refresh("Pulizia", [] {});
}

RefreshOutcome showCenterTarget() {
  return refresh("Centramento", [] { center_target::draw(display, GxEPD_BLACK); });
}

RefreshOutcome showDay(const day_layout::Input& input) {
  // Statica: sullo stack del task principale peserebbe troppo.
  static day_layout::Layout layout;
  day_layout::compute(layout, input);
  const RefreshOutcome outcome = refresh("Giornata", [] {
    day_screen::draw(display, layout, GxEPD_BLACK, GxEPD_WHITE);
  });
  char highlighted[24] = "nessun evidenziato";
  if (layout.highlighted > 0) {
    snprintf(highlighted, sizeof(highlighted), "evidenziato %u",
             static_cast<unsigned>(layout.highlighted));
  }
  const unsigned weatherLines = static_cast<unsigned>(layout.conditionCount + layout.detailCount);
  Serial.printf("Schermata: giornata, eventi mostrati %u su %u, %s, meteo %u %s, "
                "fine lista a %d su %d px\n",
                static_cast<unsigned>(layout.rowCount), static_cast<unsigned>(layout.remaining),
                highlighted, weatherLines, weatherLines == 1 ? "riga" : "righe",
                layout.listBottom, layout.listLimit);
  return outcome;
}

RefreshOutcome showInstructions(const String& apSsid, const String& apPass) {
  return refresh("Istruzioni", [&] {
    setup_screens::drawInstructions(display, GxEPD_BLACK, apSsid, apPass);
  });
}

RefreshOutcome showResult(const String& wifiSsid, const setup_check::Outcome& check,
                          const String& weatherLine, const String& timeLine,
                          const String& nextUpdateLine) {
  return refresh("Esito", [&] {
    setup_screens::drawResult(display, GxEPD_BLACK, wifiSsid, check, weatherLine, timeLine,
                              nextUpdateLine);
  });
}

RefreshOutcome showNotConfigured() {
  return refresh("Configurazione non completata",
                 [] { setup_screens::drawNotConfigured(display, GxEPD_BLACK); });
}

}  // namespace screens
