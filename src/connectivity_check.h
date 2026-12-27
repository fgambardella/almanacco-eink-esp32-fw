// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Prova di connettività in quattro passi misurati (§5.5 della specifica):
// 1. associazione alla rete WiFi; 2. indirizzo IP dal router (DHCP);
// 3. risoluzione DNS; 4. richiesta HTTPS con verifica del certificato.
// Dalla v0.4 la prova può fermarsi al DNS: il passo 4 lo sostituisce la
// richiesta degli eventi, e nel ciclo orario non si fa mai.
//
// Il risultato è una struttura riusabile nelle versioni successive, dove la
// stessa prova misurerà il tempo di radio accesa a ogni risveglio orario.

#pragma once

#include <stdint.h>

namespace connectivity_check {

enum class Step : uint8_t {
  kNone = 0,
  kAssociation = 1,
  kIpAddress = 2,
  kDns = 3,
  kHttps = 4,
};

enum class Error : uint8_t {
  kNone,
  kNetworkNotFound,     // passo 1: la rete non risponde (nome sbagliato, 5 GHz, troppo lontana)
  kWrongPassword,       // passo 1: autenticazione fallita
  kAssociationOther,    // passo 1: altro motivo, vedi wifiReason
  kAssociationTimeout,  // passo 1: nessuna risposta entro il timeout
  kNoIpAddress,         // passo 2: il router non ha assegnato un indirizzo
  kDnsFailed,           // passo 3: nome non risolto
  kTlsFailed,           // passo 4: connessione o certificato non riusciti
  kUnexpectedStatus,    // passo 4: risposta HTTP diversa da quella attesa
};

struct Result {
  bool ok = false;
  Step failedStep = Step::kNone;  // kNone se ok
  Error error = Error::kNone;

  int wifiReason = 0;  // codice del WiFi (motivo di disconnessione di ESP-IDF), 0 se assente
  int tlsError = 0;    // codice di errore di mbedTLS, 0 se assente
  int httpStatus = 0;  // codice HTTP ricevuto, 0 se nessuna risposta

  int32_t channel = 0;  // canale della rete di casa (dopo il passo 1)
  int32_t rssi = 0;     // potenza del segnale in dBm (dopo il passo 1)

  // Durate in millisecondi; 0 per i passi non eseguiti.
  uint32_t assocMs = 0;
  uint32_t ipMs = 0;
  uint32_t dnsMs = 0;
  uint32_t httpsMs = 0;
  bool httpsTried = false;  // il passo 4 era previsto ed è stato eseguito
  uint32_t totalMs = 0;

  // Nome e password sono giusti se l'associazione e l'indirizzo IP sono
  // riusciti: gli errori ai passi 3-4 dipendono dal router o dalla linea.
  bool credentialsValid() const {
    return ok || failedStep == Step::kDns || failedStep == Step::kHttps;
  }

  // Il DNS (passo 3) è riuscito, anche se poi è fallito l'HTTPS: solo in
  // questo caso ha senso tentare l'NTP, che deve risolvere il nome del
  // server con lo stesso DNS (§4 della specifica v0.3.1).
  bool dnsOk() const { return ok || failedStep == Step::kHttps; }
};

// Chiamata all'inizio di ogni passo (dal task che esegue la prova).
using StepCallback = void (*)(Step step);

// Esegue la prova fino al passo lastStep (kDns o kHttps), bloccante (al
// massimo la somma dei timeout). Il WiFi deve
// essere già acceso in modalità STA o AP+STA. Alla fine la cornice resta
// collegata alla rete se i passi 1-2 sono riusciti; altrimenti il tentativo
// di collegamento viene interrotto. Stampa in seriale ogni passo, i tempi e
// la riga riassuntiva, ma mai la password.
Result run(const char* ssid, const char* pass, Step lastStep, StepCallback onStep = nullptr);

// Testo breve del passo, in ASCII (per seriale e display).
const char* stepName(Step step);

// Risolve il nome host in un indirizzo IPv4 (in ordine di rete, come
// ip4_addr_t) con il client DNS di lwIP, aspettando al massimo timeoutMs.
// Con clearCache la cache DNS viene svuotata prima, per misurare una vera
// richiesta al server. Usata dal passo 3 e dal client NTP.
bool resolveName(const char* host, uint32_t timeoutMs, bool clearCache, uint32_t* ipv4Out);

}  // namespace connectivity_check
