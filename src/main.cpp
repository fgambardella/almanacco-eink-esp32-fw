// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Almanacco firmware v0.2.0 "WiFi e pagina di configurazione".
//
// A ogni accensione o reset la cornice apre un hotspot protetto con una
// pagina di configurazione in italiano, con le istruzioni sul display.
// Riceve nome e password della rete di casa, li prova in quattro passi
// misurati (associazione, IP, DNS, HTTPS) e li salva solo se nome e
// password sono giusti. Poi mostra l'esito sul display, spegne la driver
// board e va in deep sleep fino al prossimo RESET.
//
// Compilato con ALMANACCO_CLEAR_SCREEN (ambiente lolin_d32_clear) diventa la
// "modalità pulizia schermo": riporta il display tutto a bianco, senza
// accendere il WiFi, da fare prima di lasciare il pannello inutilizzato a
// lungo.

#include <Arduino.h>
#include <esp_mac.h>
#include <esp_sleep.h>
#include <esp_system.h>

#ifndef ALMANACCO_CLEAR_SCREEN
#include <WiFi.h>

#include "connectivity_check.h"
#include "settings.h"
#include "wifi_portal.h"
#endif

#include "board_pins.h"
#include "display_power.h"
#include "screens.h"

namespace {

constexpr const char* kFirmwareBanner = "Almanacco firmware v0.2.0 wifi-config";

const char* resetReasonText(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:
      // Sull'ESP32 il tasto RESET agisce sul pin EN, che riavvia il chip
      // esattamente come un'accensione: per questo i due casi coincidono.
      return "accensione o tasto RESET";
    case ESP_RST_EXT:
      return "reset da pin esterno";
    case ESP_RST_SW:
      return "reset software";
    case ESP_RST_PANIC:
      return "reset dopo un errore del firmware (panic)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
      return "reset del watchdog";
    case ESP_RST_DEEPSLEEP:
      return "risveglio dal deep sleep";
    case ESP_RST_BROWNOUT:
      return "calo di tensione (brownout)";
    default:
      return "altra causa";
  }
}

void printBootInfo() {
  Serial.println(kFirmwareBanner);

  Serial.printf("Chip: %s, revisione %u\n", ESP.getChipModel(),
                static_cast<unsigned>(ESP.getChipRevision()));
  Serial.printf("Flash: %u MB\n",
                static_cast<unsigned>(ESP.getFlashChipSize() / (1024 * 1024)));

  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  Serial.printf("MAC: %02X:%02X:%02X:%02X:%02X:%02X\n", mac[0], mac[1],
                mac[2], mac[3], mac[4], mac[5]);

  const esp_reset_reason_t reason = esp_reset_reason();
  Serial.printf("Causa dell'avvio: %s (codice %d)\n", resetReasonText(reason),
                static_cast<int>(reason));
}

// Chiusura (§5.6): radio spenta, driver board spenta e bloccata, deep sleep
// senza sorgenti di risveglio.
[[noreturn]] void sleepForever() {
#ifndef ALMANACCO_CLEAR_SCREEN
  WiFi.mode(WIFI_OFF);
  Serial.println("WiFi spento");
#endif
  // La driver board è già spenta alla fine di ogni schermata; qui il pin
  // PWR viene bloccato basso per tutta la durata del deep sleep.
  display_power::holdOffDuringSleep();
  Serial.println("Deep sleep: premi RESET per ripetere");
  Serial.flush();  // aspetta che l'ultimo messaggio sia uscito dalla seriale
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_deep_sleep_start();
}

}  // namespace

void setup() {
  // 2. Se arriviamo da un deep sleep, PWR è ancora bloccato basso: lo
  //    sblocchiamo subito, prima di qualsiasi altro uso del pin.
  display_power::releaseHold();

  // 1. Seriale.
  Serial.begin(SERIAL_BAUD);
  delay(SERIAL_WAIT_MS);
  Serial.println();
  printBootInfo();

#ifdef ALMANACCO_CLEAR_SCREEN
  Serial.println("Modalita' pulizia schermo: il display verra' riportato a bianco");
  screens::showBlank();
#else
  // 3. Impostazioni salvate. Il nome della rete si stampa, la password mai.
  settings::Settings s = settings::load();
  if (s.hasWifi()) {
    Serial.printf("Rete salvata: %s\n", s.wifiSsid.c_str());
  } else {
    Serial.println("Nessuna rete salvata");
  }

  // 4. Radio accesa e password dell'hotspot (generata al primo avvio).
  wifi_portal::startRadio(s);

  // 5. Modalità portale dopo ogni accensione o reset, con o senza rete
  //    salvata. Gli errori del display non la fermano (§6).
  const wifi_portal::Outcome outcome = wifi_portal::run(s);

  // L'ultima schermata deve dire il vero (§6): l'hotspot ora è spento,
  // quindi la schermata 1 va sempre sostituita.
  if (outcome.configured) {
    screens::showResult(outcome.ssid, outcome.check);
  } else if (s.hasWifi()) {
    // Spegnimento per inattività o tetto con una rete salvata: si prova
    // quella (§5.3).
    const connectivity_check::Result result =
        connectivity_check::run(s.wifiSsid.c_str(), s.wifiPass.c_str());
    screens::showResult(s.wifiSsid, result);
  } else {
    screens::showNotConfigured();
  }
#endif

  sleepForever();
}

void loop() {
  // Mai raggiunto: setup() termina sempre con il deep sleep.
}
