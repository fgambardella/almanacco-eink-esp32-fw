// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Connessione HTTPS con verifica del certificato e tempo massimo
// complessivo, comune a eventi, meteo e ricerca della località.
//
// Mai due insieme: una sessione TLS occupa decine di KB, e con l'hotspot
// acceso la memoria non basterebbe per la seconda. Ogni Connection va quindi
// distrutta (o chiusa) prima di aprirne un'altra.

#pragma once

#include <Arduino.h>

#include <memory>

#include "http_reader.h"

class NetworkClientSecure;

namespace https_client {

// Tempo complessivo di una richiesta, contato dalla costruzione.
class Deadline {
 public:
  explicit Deadline(uint32_t totalMs) : start_(millis()), total_(totalMs) {}
  uint32_t elapsed() const { return millis() - start_; }
  uint32_t remaining() const {
    const uint32_t e = elapsed();
    return e >= total_ ? 0 : total_ - e;
  }
  bool expired() const { return remaining() == 0; }

 private:
  uint32_t start_;
  uint32_t total_;
};

enum class Status : uint8_t {
  kOk,
  kConnection,       // nome non risolto, TLS non riuscito, connessione caduta
  kTimeout,          // tempo complessivo finito
  kInvalidResponse,  // risposta incompleta, malformata o oltre il massimo
};

class Connection {
 public:
  // label: prefisso delle righe in seriale ("Eventi", "Meteo").
  Connection(const char* label, const Deadline& deadline, http_reader::Reader& reader);
  ~Connection();
  Connection(const Connection&) = delete;
  Connection& operator=(const Connection&) = delete;

  // DNS, TLS con verifica del certificato, invio della richiesta e lettura
  // delle intestazioni. Le richieste non si stampano mai: possono contenere
  // la chiave del calendario o le coordinate di casa.
  Status open(const char* host, const String& request);

  // Legge tutto il corpo nel lettore, solo se il codice è 200.
  Status readAll();

  // Lettura del corpo un pezzo alla volta, con i nomi che ArduinoJson si
  // aspetta da una fonte. Alla fine del corpo o a un errore restituiscono -1
  // e 0: il motivo è in status().
  int read();
  size_t readBytes(char* buffer, size_t length);

  Status status() const { return status_; }
  // La connessione sicura è riuscita: internet c'è.
  bool connected() const { return connected_; }
  // Durata di DNS e TLS.
  uint32_t connectMs() const { return connectMs_; }

  void close();

 private:
  // Aspetta altri byte e li passa al lettore. false se non ne arriveranno
  // più: risposta finita, tempo scaduto o errore (vedi status_).
  bool pump();
  Status fail(Status status);

  const char* label_;
  const Deadline& deadline_;
  http_reader::Reader& reader_;
  std::unique_ptr<NetworkClientSecure> client_;
  Status status_ = Status::kOk;
  bool connected_ = false;
  uint32_t connectMs_ = 0;
  size_t position_ = 0;  // prossimo byte da restituire del corpo nel lettore
};

}  // namespace https_client
