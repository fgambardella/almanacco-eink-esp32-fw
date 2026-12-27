// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Codice unico di collegamento al calendario (§4 della specifica v0.4):
// "<URL che finisce con /exec>#<chiave>". Solo funzioni pure, provate dalle
// verifiche automatiche.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_pins.h"

namespace calendar_code {

enum class Error : uint8_t {
  kNone,
  kMissingKey,  // manca il # oppure la chiave dopo il #
  kTestUrl,     // indirizzo di prova, finisce con /dev
  kInvalid,     // tutto il resto
};

struct Parsed {
  Error error = Error::kInvalid;
  // Validi solo se error è kNone.
  char url[CALENDAR_CODE_MAX_LEN + 1] = {};
  char key[CALENDAR_KEY_LEN + 1] = {};
};

// Separa e controlla il codice unico. Spazi e a capo ai bordi si ignorano.
Parsed parse(const char* text);

// Controlli sulle due parti, usati anche rileggendo la flash.
bool isValidUrl(const char* url);
bool isValidKey(const char* key);

}  // namespace calendar_code
