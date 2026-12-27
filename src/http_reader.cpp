// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "http_reader.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace http_reader {

namespace {

// Numero in base 10 o 16, fermo al primo carattere estraneo. false se non
// c'è nemmeno una cifra o se supera di molto il corpo massimo: così la somma
// non può traboccare.
bool parseNumber(const char* text, unsigned base, size_t* out) {
  size_t value = 0;
  bool any = false;
  for (;; ++text) {
    unsigned digit;
    if (*text >= '0' && *text <= '9') {
      digit = static_cast<unsigned>(*text - '0');
    } else if (base == 16 && *text >= 'a' && *text <= 'f') {
      digit = static_cast<unsigned>(*text - 'a') + 10;
    } else if (base == 16 && *text >= 'A' && *text <= 'F') {
      digit = static_cast<unsigned>(*text - 'A') + 10;
    } else {
      break;
    }
    any = true;
    value = value * base + digit;
    if (value > 16 * EVENTS_MAX_BODY_BYTES) {
      return false;
    }
  }
  *out = value;
  return any;
}

}  // namespace

Reader::~Reader() {
  free(body_);
}

void Reader::feed(const uint8_t* data, size_t len) {
  size_t i = 0;
  while (i < len && state_ != State::kDone && state_ != State::kFailed) {
    if (state_ == State::kBody || state_ == State::kChunkData) {
      size_t n = len - i;
      const bool limited = state_ == State::kChunkData || hasLength_;
      if (limited && n > remaining_) {
        n = remaining_;
      }
      if (!append(data + i, n)) {
        state_ = State::kFailed;
        return;
      }
      i += n;
      if (limited) {
        remaining_ -= n;
        if (remaining_ == 0) {
          state_ = state_ == State::kChunkData ? State::kChunkEnd : State::kDone;
        }
      }
      continue;
    }
    // Tutto il resto è fatto di righe.
    const char c = static_cast<char>(data[i++]);
    if (c == '\n') {
      if (lineLen_ > 0 && line_[lineLen_ - 1] == '\r') {
        --lineLen_;
      }
      line_[lineLen_] = '\0';
      onLine();
      lineLen_ = 0;
      lineTooLong_ = false;
    } else if (lineLen_ < EVENTS_MAX_HEADER_LINE) {
      line_[lineLen_++] = c;
    } else {
      // Intestazioni lunghissime (criteri di sicurezza di Google): non ci
      // interessano, si scarta l'eccesso.
      lineTooLong_ = true;
    }
  }
}

void Reader::finish() {
  if (state_ == State::kBody && !hasLength_) {
    state_ = State::kDone;
  } else if (state_ != State::kDone) {
    state_ = State::kFailed;
  }
}

void Reader::onLine() {
  switch (state_) {
    case State::kStatusLine: {
      const char* space = strchr(line_, ' ');
      size_t status = 0;
      if (strncmp(line_, "HTTP/1.", 7) != 0 || space == nullptr ||
          !parseNumber(space + 1, 10, &status) || status < 100 || status > 599) {
        state_ = State::kFailed;
        return;
      }
      status_ = static_cast<int>(status);
      state_ = State::kHeaders;
      break;
    }
    case State::kHeaders:
      if (lineLen_ == 0) {
        onHeadersEnd();
      } else {
        onHeader();
      }
      break;
    case State::kChunkSize:
      // Dopo la dimensione può esserci un'estensione (";nome=valore"):
      // parseNumber() si ferma prima.
      if (!parseNumber(line_, 16, &remaining_)) {
        state_ = State::kFailed;
      } else {
        // Il blocco vuoto chiude il corpo; eventuali intestazioni finali
        // non servono.
        state_ = remaining_ == 0 ? State::kDone : State::kChunkData;
      }
      break;
    case State::kChunkEnd:
      state_ = lineLen_ == 0 ? State::kChunkSize : State::kFailed;
      break;
    default:
      break;
  }
}

void Reader::onHeader() {
  char* colon = strchr(line_, ':');
  if (colon == nullptr) {
    return;
  }
  *colon = '\0';
  const char* value = colon + 1;
  while (*value == ' ' || *value == '\t') {
    ++value;
  }
  if (strcasecmp(line_, "Location") == 0) {
    // Un indirizzo tagliato non è l'indirizzo giusto: resta vuoto.
    strcpy(location_, lineTooLong_ ? "" : value);
  } else if (strcasecmp(line_, "Transfer-Encoding") == 0) {
    chunked_ = strcasecmp(value, "chunked") == 0;
  } else if (strcasecmp(line_, "Content-Length") == 0) {
    hasLength_ = true;
    // Oltre il massimo non serve leggere: il limite scatterà subito.
    if (!parseNumber(value, 10, &remaining_)) {
      remaining_ = EVENTS_MAX_BODY_BYTES + 1;
    }
  }
}

void Reader::onHeadersEnd() {
  if (status_ < 200) {
    // Risposta provvisoria (1xx): quella vera viene dopo.
    state_ = State::kStatusLine;
    hasLength_ = false;
    chunked_ = false;
    return;
  }
  if (chunked_) {
    // Con i blocchi una lunghezza dichiarata va ignorata (RFC 9112, §6.3).
    hasLength_ = false;
    state_ = State::kChunkSize;
  } else if (hasLength_ && remaining_ == 0) {
    state_ = State::kDone;
  } else {
    state_ = State::kBody;
  }
}

bool Reader::append(const uint8_t* data, size_t len) {
  if (len > EVENTS_MAX_BODY_BYTES - bodyLen_) {
    return false;
  }
  // La memoria cresce solo quanto serve: durante il TLS è scarsa, e una
  // giornata normale sta in 1 KB.
  if (bodyLen_ + len + 1 > bodyCap_) {
    size_t cap = bodyCap_ == 0 ? 1024 : bodyCap_;
    while (cap < bodyLen_ + len + 1) {
      cap *= 2;
    }
    if (cap > EVENTS_MAX_BODY_BYTES + 1) {
      cap = EVENTS_MAX_BODY_BYTES + 1;
    }
    char* grown = static_cast<char*>(realloc(body_, cap));
    if (grown == nullptr) {
      return false;
    }
    body_ = grown;
    bodyCap_ = cap;
  }
  memcpy(body_ + bodyLen_, data, len);
  bodyLen_ += len;
  body_[bodyLen_] = '\0';
  return true;
}

}  // namespace http_reader
