// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

#include "calendar_code.h"

#include <string.h>

namespace calendar_code {

namespace {

// L'host è compreso nel prefisso, con la barra finale: così
// "script.google.com.example.org" o "script.google.com:8443" non passano.
constexpr const char* kUrlPrefix = "https://script.google.com/macros/s/";
constexpr const char* kUrlSuffix = "/exec";
constexpr const char* kTestSuffix = "/dev";

bool endsWith(const char* text, size_t len, const char* suffix) {
  const size_t suffixLen = strlen(suffix);
  return len >= suffixLen && memcmp(text + len - suffixLen, suffix, suffixLen) == 0;
}

bool isSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// Lettere, cifre e pochi segni: bastano per gli indirizzi di Google. Tutto
// il resto è vietato perché il percorso finisce nella riga di richiesta
// HTTP, dove uno spazio o un a capo cambierebbero il senso della richiesta.
bool isPathChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
         c == '_' || c == '.' || c == '/';
}

bool isValidUrl(const char* url, size_t len) {
  const size_t prefixLen = strlen(kUrlPrefix);
  // Tra prefisso e suffisso deve esserci almeno un carattere.
  if (len <= prefixLen + strlen(kUrlSuffix) || memcmp(url, kUrlPrefix, prefixLen) != 0 ||
      !endsWith(url, len, kUrlSuffix)) {
    return false;
  }
  for (size_t i = prefixLen; i < len; ++i) {
    if (!isPathChar(url[i])) {
      return false;
    }
  }
  return true;
}

}  // namespace

bool isValidUrl(const char* url) {
  const size_t len = strlen(url);
  return len <= CALENDAR_CODE_MAX_LEN && isValidUrl(url, len);
}

bool isValidKey(const char* key) {
  size_t len = 0;
  for (; key[len] != '\0'; ++len) {
    const char c = key[len];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
      return false;
    }
  }
  return len == CALENDAR_KEY_LEN;
}

Parsed parse(const char* text) {
  Parsed p;
  while (isSpace(*text)) {
    ++text;
  }
  size_t len = strlen(text);
  while (len > 0 && isSpace(text[len - 1])) {
    --len;
  }
  if (len > CALENDAR_CODE_MAX_LEN) {
    return p;
  }

  const char* hash = static_cast<const char*>(memchr(text, '#', len));
  if (hash == nullptr || hash == text + len - 1) {
    p.error = Error::kMissingKey;
    return p;
  }
  const size_t urlLen = static_cast<size_t>(hash - text);
  const size_t keyLen = len - urlLen - 1;
  if (endsWith(text, urlLen, kTestSuffix)) {
    p.error = Error::kTestUrl;
    return p;
  }
  // Un secondo # finirebbe nella chiave, che accetta solo cifre esadecimali.
  if (keyLen != CALENDAR_KEY_LEN || !isValidUrl(text, urlLen)) {
    return p;
  }
  memcpy(p.key, hash + 1, keyLen);
  if (!isValidKey(p.key)) {
    p.key[0] = '\0';
    return p;
  }
  memcpy(p.url, text, urlLen);
  p.error = Error::kNone;
  return p;
}

}  // namespace calendar_code
