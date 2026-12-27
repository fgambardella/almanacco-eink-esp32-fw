// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Fonte degli eventi: interfaccia e formato interno (§5.5 della specifica
// v0.4).
//
// Il resto del firmware conosce solo questo file. Chi interroga davvero il
// calendario (oggi lo script di Google, event_source_google) realizza
// fetch() ed è sostituibile senza toccare il ciclo né le schermate.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_pins.h"

namespace event_source {

// Al posto di un orario: l'evento comincia prima del giorno (startMin) o
// finisce dopo (endMin).
constexpr int16_t kOutsideDay = -1;

// Data "AAAA-MM-GG" con il terminatore.
constexpr size_t kDateSize = 11;

struct Event {
  char title[EVENT_TITLE_MAX_BYTES + 1];  // UTF-8
  bool allDay;
  // Minuti dalla mezzanotte locale, 0-1440, oppure kOutsideDay. Negli eventi
  // di tutto il giorno valgono entrambi kOutsideDay.
  int16_t startMin;
  int16_t endMin;
};

// Circa 6,5 KB: mai sullo stack (quello del task principale è di 8 KB).
struct EventList {
  char date[kDateSize];
  uint16_t total;   // eventi del giorno, anche quelli tagliati oltre EVENTS_MAX_COUNT
  uint8_t ignored;  // calendari che non si sono potuti leggere
  uint8_t count;    // eventi presenti in events
  Event events[EVENTS_MAX_COUNT];
};

enum class Error : uint8_t {
  kNone = 0,
  kConnection,       // connessione
  kTimeout,          // tempo scaduto
  kAccessDenied,     // accesso negato
  kWrongKey,         // chiave errata
  kHttpStatus,       // HTTP <codice>
  kInvalidResponse,  // risposta non valida
  kWrongDate,        // data diversa
  kScriptInternal,   // errore dello script, passeggero ("interno")
  kScriptOther,      // errore dello script, richiesta non accettata
};

struct Result {
  bool ok = false;
  Error error = Error::kNone;
  int httpStatus = 0;      // ultimo codice HTTP ricevuto, 0 se nessuno
  bool connected = false;  // almeno una connessione sicura riuscita: internet c'è
  uint32_t scriptMs = 0;   // dalla connessione al reindirizzamento, script compreso
  uint32_t responseMs = 0;  // seconda connessione
  uint32_t totalMs = 0;
  size_t bytes = 0;           // corpo della risposta
  uint32_t minFreeHeap = 0;   // memoria libera minima dall'avvio, in byte
  int64_t receivedAtUs = 0;   // esp_timer_get_time() alla fine della risposta
};

// Collegamento al calendario. Segreto: non va mai stampato.
struct Link {
  const char* url;
  const char* key;
};

// Chiede gli eventi del giorno date ("AAAA-MM-GG"), o di oggi secondo la
// fonte se date è nullptr. Richiede rete e DNS funzionanti; bloccante, al
// massimo circa EVENTS_TOTAL_TIMEOUT_MS; nessun nuovo tentativo. out è valida
// solo se il risultato è ok.
Result fetch(const Link& link, const char* date, EventList& out);

// Unica lista del firmware, in memoria statica: portale e ciclo non la usano
// mai nello stesso momento.
EventList& sharedList();

// Testo dell'errore in ASCII, per seriale e display: "HTTP 404".
void formatError(char* out, size_t size, Error error, int httpStatus);

// true se l'errore dipende dalla rete o da un problema momentaneo di
// Google: un codice nuovo può essere giusto e si salva lo stesso (§5.2).
bool isTemporary(Error error, int httpStatus);

// Data da chiedere: quella locale dell'ora piena di riferimento, mai quella
// dell'orologio (§5.3), che poco prima di mezzanotte direbbe ancora ieri.
// Restituisce false se il riferimento manca (0): si chiede senza data.
bool requestDate(int64_t referenceS, char out[kDateSize]);

// Minuti dalla mezzanotte locale dell'ora piena di riferimento, oppure -1 se
// manca.
int16_t referenceMinute(int64_t referenceS);

// true se il testo è una data esistente nel formato "AAAA-MM-GG".
bool isValidDate(const char* text);

}  // namespace event_source
