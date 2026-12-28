// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Lettore di risposte HTTP/1.1 a pezzi, senza rete: riceve i byte così come
// arrivano e ne ricava codice, Location e corpo (§5.4 della specifica v0.4).
//
// Scritto nel progetto invece di usare HTTPClient perché servono insieme tre
// cose: un tempo massimo complessivo, un corpo con un limite controllato
// durante la lettura, anche a blocchi (chunked), e nessun reindirizzamento
// automatico.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_pins.h"

namespace http_reader {

class Reader {
 public:
  // maxBody: corpo massimo in byte, contato su tutta la risposta.
  explicit Reader(size_t maxBody = EVENTS_MAX_BODY_BYTES) : maxBody_(maxBody) {}
  ~Reader();
  Reader(const Reader&) = delete;
  Reader& operator=(const Reader&) = delete;

  // Consuma len byte arrivati dalla rete.
  void feed(const uint8_t* data, size_t len);

  // La connessione si è chiusa. Senza lunghezza dichiarata né blocchi è il
  // modo normale di finire; negli altri casi la risposta è incompleta.
  void finish();

  bool headersDone() const { return state_ >= State::kBody; }
  bool done() const { return state_ == State::kDone; }
  bool failed() const { return state_ == State::kFailed; }

  int status() const { return status_; }
  // Valore dell'intestazione Location, vuoto se manca o è troppo lungo.
  const char* location() const { return location_; }
  // Corpo, sempre terminato da zero.
  const char* body() const { return body_ != nullptr ? body_ : ""; }
  size_t bodyLength() const { return bodyLen_; }
  // Byte di corpo ricevuti in tutto, anche quelli già scartati.
  size_t bodyTotal() const { return bodyTotal_; }
  // Scarta il corpo letto finora: chi interpreta la risposta mentre arriva
  // non la tiene mai tutta in memoria. Il limite vale comunque sul totale.
  void discardBody() { bodyLen_ = 0; }

 private:
  // L'ordine conta: da kBody in poi le intestazioni sono complete.
  enum class State : uint8_t {
    kFailed,
    kStatusLine,
    kHeaders,
    kBody,       // corpo semplice, con o senza lunghezza dichiarata
    kChunkSize,  // riga con la dimensione del blocco, in esadecimale
    kChunkData,
    kChunkEnd,  // a capo dopo i dati del blocco
    kDone,
  };

  void onLine();
  void onHeader();
  void onHeadersEnd();
  bool append(const uint8_t* data, size_t len);

  State state_ = State::kStatusLine;
  int status_ = 0;
  bool chunked_ = false;
  bool hasLength_ = false;
  size_t remaining_ = 0;  // byte mancanti del corpo o del blocco
  char* body_ = nullptr;
  size_t maxBody_;
  size_t bodyLen_ = 0;
  size_t bodyTotal_ = 0;
  size_t bodyCap_ = 0;
  size_t lineLen_ = 0;
  bool lineTooLong_ = false;
  char line_[EVENTS_MAX_HEADER_LINE + 1] = {};
  char location_[EVENTS_MAX_HEADER_LINE + 1] = {};
};

}  // namespace http_reader
