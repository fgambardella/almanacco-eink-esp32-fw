// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "https_client.h"

#include <NetworkClientSecure.h>

#include <algorithm>
#include <new>

#include "connectivity_check.h"

// Con il log "verbose" il core può stampare il contenuto delle connessioni,
// quindi la chiave del calendario e le coordinate di casa.
#if defined(CORE_DEBUG_LEVEL) && CORE_DEBUG_LEVEL >= 5
#error "CORE_DEBUG_LEVEL 5 potrebbe stampare in seriale la chiave del calendario: usa un livello piu' basso"
#endif

namespace https_client {

namespace {
constexpr uint16_t kHttpsPort = 443;
}

Connection::Connection(const char* label, const Deadline& deadline, http_reader::Reader& reader)
    : label_(label), deadline_(deadline), reader_(reader) {}

Connection::~Connection() {
  close();
}

void Connection::close() {
  if (client_) {
    client_->stop();
    client_.reset();  // libera la memoria del TLS
  }
}

Status Connection::fail(Status status) {
  status_ = status;
  close();
  return status_;
}

Status Connection::open(const char* host, const String& request) {
  const uint32_t startedAt = deadline_.elapsed();
  // Risolviamo noi il nome, con il nostro timeout, e passiamo l'indirizzo:
  // connect(nome) userebbe i tempi interni di lwIP. Il nome serve comunque al
  // TLS, che lo confronta con quello scritto nel certificato.
  uint32_t address = 0;
  if (!connectivity_check::resolveName(
          host, std::min<uint32_t>(HTTPS_DNS_TIMEOUT_MS, deadline_.remaining()), false, &address)) {
    Serial.printf("%s: nome non risolto %s\n", label_, host);
    return fail(deadline_.expired() ? Status::kTimeout : Status::kConnection);
  }

  // Sullo heap: con il contesto TLS non è piccolo, e lo stack serve allo
  // scambio delle chiavi.
  client_.reset(new (std::nothrow) NetworkClientSecure());
  if (!client_) {
    return fail(Status::kConnection);
  }
  // Certificato verificato con il bundle del core. Disattivare la verifica è
  // vietato: chiunque sulla rete potrebbe leggere o cambiare i dati.
  client_->useBuiltinCACertBundle();
  const uint32_t left = std::max<uint32_t>(deadline_.remaining(), 1);
  client_->setTimeout(left);
  // In secondi interi, arrotondati per difetto per stare nel tempo totale.
  client_->setHandshakeTimeout(std::max<uint32_t>(left / 1000, 1));
  if (!client_->connect(IPAddress(address), kHttpsPort, host, nullptr, nullptr, nullptr)) {
    if (deadline_.remaining() < 1000) {
      return fail(Status::kTimeout);
    }
    char text[100] = {};
    const int code = client_->lastError(text, sizeof(text));
    Serial.printf("%s: connessione sicura a %s non riuscita (codice %d: %s)\n", label_, host, code,
                  text);
    return fail(Status::kConnection);
  }
  connected_ = true;
  connectMs_ = deadline_.elapsed() - startedAt;

  client_->setTimeout(std::max<uint32_t>(deadline_.remaining(), 1));
  if (client_->write(reinterpret_cast<const uint8_t*>(request.c_str()), request.length()) !=
      request.length()) {
    return fail(deadline_.expired() ? Status::kTimeout : Status::kConnection);
  }
  while (!reader_.headersDone()) {
    if (!pump()) {
      return status_;
    }
  }
  return Status::kOk;
}

bool Connection::pump() {
  if (status_ != Status::kOk || reader_.done() || !client_) {
    return false;
  }
  uint8_t buffer[512];
  for (;;) {
    if (deadline_.expired()) {
      fail(Status::kTimeout);
      return false;
    }
    if (client_->available() > 0) {
      const int n = client_->read(buffer, sizeof(buffer));
      if (n > 0) {
        reader_.feed(buffer, static_cast<size_t>(n));
        break;
      }
    } else if (!client_->connected()) {
      reader_.finish();
      break;
    }
    delay(5);
  }
  if (reader_.failed()) {
    // Senza nemmeno la riga di stato è caduta la connessione; altrimenti la
    // risposta è incompleta, malformata o oltre il corpo massimo.
    fail(reader_.status() == 0 ? Status::kConnection : Status::kInvalidResponse);
    return false;
  }
  return true;
}

Status Connection::readAll() {
  while (reader_.status() == 200 && pump()) {
  }
  close();
  return status_;
}

int Connection::read() {
  while (position_ >= reader_.bodyLength()) {
    reader_.discardBody();
    position_ = 0;
    // pump() può consumare solo la parte finale delle intestazioni o la riga
    // di un blocco, senza corpo: si riprova finché la risposta continua.
    if (!pump()) {
      return -1;
    }
  }
  return static_cast<uint8_t>(reader_.body()[position_++]);
}

size_t Connection::readBytes(char* buffer, size_t length) {
  size_t n = 0;
  while (n < length) {
    const int c = read();
    if (c < 0) {
      break;
    }
    buffer[n++] = static_cast<char>(c);
  }
  return n;
}

}  // namespace https_client
