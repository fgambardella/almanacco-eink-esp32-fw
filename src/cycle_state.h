// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Stato del ciclo di aggiornamento in memoria RTC (§4.2 e §5.6 della
// specifica v0.3; deriva stimata e ora piena di riferimento dal §5 della
// v0.3.1).
//
// La memoria RTC è un piccolo blocco di RAM che resta alimentato durante il
// deep sleep: è l'unico posto dove lo stato sopravvive da una veglia
// all'altra senza scrivere nella flash. Si azzera con il tasto RESET,
// all'accensione e dopo un caricamento del firmware (accettato, §10).

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "connectivity_check.h"
#include "event_source.h"
#include "event_store.h"
#include "weather_source.h"

namespace cycle_state {

// Esito dell'ultimo tentativo: riuscito o passo fallito (testi del §6).
enum class Outcome : uint8_t {
  kNone = 0,          // nessun tentativo ancora
  kOk,                // aggiornamento riuscito (vedi State::hasUpdate)
  kNetworkNotFound,   // rete non trovata
  kWrongPassword,     // password errata
  kNoRouterAnswer,    // associazione senza risposta entro il timeout
  kAssociationOther,  // associazione rifiutata per un altro motivo (vedi wifiReason)
  kNoIpAddress,       // nessun indirizzo IP
  kDns,               // DNS
  kNoTime,            // ora non ricevuta (solo senza calendario)
  kEvents,            // eventi non ricevuti (vedi lastEventError)
};

// Minimo, media e massimo di una grandezza misurata a ogni risveglio.
struct Stat {
  uint32_t count;
  float min;
  float max;
  float sum;

  void add(float value);
  float mean() const { return count > 0 ? sum / static_cast<float>(count) : 0.0f; }
};

struct Stats {
  Stat assocMs;  // passo 1 della prova di connettività
  Stat ipMs;     // passo 2
  Stat dnsMs;    // passo 3
  Stat scriptMs;    // eventi: dalla connessione al reindirizzamento
  Stat responseMs;  // eventi: seconda connessione
  Stat eventsMs;    // eventi: richiesta completa
  Stat ntpMs;    // sincronizzazione NTP riuscita
  Stat weatherMs;  // meteo: scaricamento completo riuscito
  // Radio accesa nei risvegli con e senza scaricamento del meteo (brevi
  // sonni esclusi): la differenza è il costo del meteo.
  Stat radioWeatherMs;
  Stat radioPlainMs;
  Stat radioMs;  // radio accesa in totale, dall'accensione allo spegnimento del WiFi
  Stat driftPct;  // deriva misurata del timer del deep sleep, in percento
  // Risveglio vero (ora NTP) meno ora piena di riferimento, in secondi, per
  // ogni veglia che accende la radio e riceve l'ora.
  Stat delayS;
};

// Tutto lo stato del ciclo. Struttura senza costruttori: un costruttore
// verrebbe eseguito a ogni avvio, compreso il risveglio dal deep sleep, e
// cancellerebbe proprio i dati da conservare.
struct State {
  uint32_t marker;  // vale kValidMarker solo se lo stato è stato inizializzato da questo firmware

  bool everSynced;       // l'ora è stata sincronizzata almeno una volta
  int64_t lastSyncS;     // istante dell'ultima sincronizzazione riuscita (UTC)

  // Ora reale stimata e ora interna. Timer del deep sleep e ora interna
  // contano con lo stesso oscillatore, quindi derivano insieme: dopo un
  // sonno l'ora interna è avanti di circa la deriva. Finché non arriva l'ora
  // NTP, l'ora reale si stima togliendo dall'ora interna questo anticipo,
  // calcolato con la deriva stimata (§5.4 della v0.3.1). Zero dopo ogni
  // sincronizzazione riuscita.
  int64_t internalAheadUs;

  // Ora piena di riferimento del prossimo risveglio, in secondi UTC: quella
  // per cui il risveglio è programmato (§5.1). 0 se il sonno non è
  // allineato (ora mai sincronizzata).
  int64_t referenceS;
  // Ora piena di riferimento dell'ultimo aggiornamento riuscito.
  int64_t lastOkReferenceS;
  // Ultimo aggiornamento riuscito (§5.3 della v0.4): con il calendario
  // collegato quando sono arrivati eventi validi, altrimenti quando è stata
  // sincronizzata l'ora. lastUpdateS è 0 se l'ora non era nota.
  bool hasUpdate;
  int64_t lastUpdateS;
  uint8_t shortSleeps;  // brevi sonni consecutivi dopo l'NTP per referenceS

  int64_t expectedWakeUs;    // istante previsto del prossimo risveglio (ora reale stimata, UTC)
  int64_t sleepStartUs;      // istante in cui la cornice è andata a dormire (ora interna)
  int64_t sleepStartRealUs;  // lo stesso istante in ora reale stimata
  // Somma dei sonni programmati dall'ultima sincronizzazione riuscita: lo
  // scarto dell'ora interna si accumula su tutti, anche se nel mezzo una
  // veglia non ha ricevuto l'ora.
  int64_t sleepSinceSyncUs;
  uint32_t sleepsSinceSync;

  // Deriva stimata del timer, in percento (positiva: il timer fa svegliare
  // in anticipo). Finché non è valida vale 0: nessuna correzione.
  bool driftEstimateValid;
  float driftEstimatePct;

  uint32_t wakeCount;        // risvegli dal timer, compresi quelli finiti con un breve sonno
  uint32_t failedCount;      // risvegli senza un aggiornamento riuscito
  uint32_t earlyCount;       // anticipi scoperti dopo l'NTP e corretti con un breve sonno
  uint32_t uncorrectedCount;  // anticipi non corretti (già MAX_SHORT_SLEEPS brevi sonni)

  Outcome lastOutcome;
  event_source::Error lastEventError;  // errore degli eventi, se lastOutcome è kEvents
  int lastEventHttpStatus;             // codice HTTP, se l'errore è kHttpStatus
  uint32_t lastRadioMs;      // radio accesa nell'ultimo tentativo

  // Meteo di oggi e domani, conservato tra uno scaricamento e l'altro. Non
  // influisce su aggiornamento, falliti, sonno e deriva (§6.4 della v0.5).
  weather_source::Forecast forecast;
  // Uno scaricamento previsto non è riuscito, o non si è potuto tentare: si
  // riprova al prossimo aggiornamento.
  bool weatherFailed;

  // Ultima risposta valida degli eventi (§5 della v0.6), circa 1,3 KB. La
  // schermata si disegna sempre da qui; un errore non la modifica.
  event_store::List events;

  Stats stats;
};

// Stato in memoria RTC. Valido solo se isValid().
State& state();

// true se la memoria RTC contiene uno stato scritto da questo firmware.
bool isValid();

// Azzera lo stato e lo segna valido: all'ingresso nel ciclo dal portale.
void reset();

// Ora reale stimata adesso, in microsecondi UTC: l'ora interna meno
// l'anticipo stimato (internalAheadUs).
int64_t realNowUs();

// Esito della prova di connettività tradotto in quello del ciclo.
Outcome outcomeFromCheck(const connectivity_check::Result& check);

// true se l'ultimo tentativo è fallito perché Google rifiuta il collegamento
// (chiave errata, accesso negato, HTTP 404): serve un codice nuovo.
bool codeRejected();

// Testo breve di un passo della rete o dell'ora (mai kEvents).
const char* outcomeText(Outcome outcome);

// Aggiunge alle statistiche i tempi della prova di connettività (solo i
// passi eseguiti e riusciti).
void addCheckTimes(const connectivity_check::Result& check);

// Aggiunge alle statistiche i tempi di una richiesta di eventi riuscita.
void addEventTimes(const event_source::Result& events);

// Stampa in seriale il blocco completo delle statistiche.
void printStats();

}  // namespace cycle_state
