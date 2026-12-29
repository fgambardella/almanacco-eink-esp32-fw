# Provenienza del codice (registro clean room)

Il firmware di Almanacco è scritto **senza consultare il codice di altri progetti di calendari e-ink**. Ogni versione parte da una specifica di comportamento scritta da Flavio Gambardella. Chi implementa usa solo le fonti ammesse dalla specifica (§0) e le annota qui sotto.

Questo file si aggiorna a ogni versione.

## v0.6.0 "Schermata della giornata" (29 dicembre 2026, in corso)

**Implementazione**: Claude Code (modello Claude Opus 5.6, Anthropic), in una sessione nuova, sotto la supervisione di Flavio Gambardella, a partire dalla specifica [docs/specs/almanacco-spec-fw-v0.6-giornata.md](docs/specs/almanacco-spec-fw-v0.6-giornata.md) e dalle sue immagini di riferimento. Nessun progetto di calendario e-ink è stato cercato, aperto o consultato, comprese icone e font. Nessuna libreria nuova nel firmware.

### Fonti consultate

| Fonte | Cosa è stato usato | Link | Licenza |
| --- | --- | --- | --- |
| Specifica Almanacco v0.6 e immagini delle sette scene | Comportamento, testi, misure; posizioni esatte e arrotondamento degli avanzamenti ricavati dal confronto con le immagini | `docs/specs/` | del progetto |
| Archivo (Google Fonts, commit `56384eb`) | Font variabile, pesi 400 e 700, larghezza 100 | https://github.com/google/fonts/tree/main/ofl/archivo | OFL-1.1 |
| Source Sans 3 (Google Fonts, commit `914ec11`) | Font variabile, pesi 400, 500, 600 e 700 | https://github.com/google/fonts/tree/main/ofl/sourcesans3 | OFL-1.1 |
| Weather Icons (commit `f7f6810`) | Nove icone; autori dalla tabella dei nomi del font, licenza dal README | https://github.com/erikflowers/weather-icons | OFL-1.1 |
| Pillow 13.0.0 (con FreeType) | Disegno dei caratteri a 1 bit sul computer, non nel firmware | https://pillow.readthedocs.io | MIT-CMU |
| Adafruit GFX 1.13.0, `gfxfont.h` e `Adafruit_GFX.cpp` | Formato `GFXfont`; disegno su `GFXcanvas1` nelle prove sul computer | copia installata da PlatformIO | BSD-2-Clause |
| Conoscenza generale del modello | Unicode (blocchi, sequenze UTF-8 valide), Windows-1252 | https://www.unicode.org | n/d |
| `clang++` di macOS | Prove sul computer con intestazioni finte scritte per l'occasione (non nel repository) | n/d | n/d |

## Centramento del display, primo passo della v0.6 (29 dicembre 2026)

Modalità centramento (ambiente PlatformIO `lolin_d32_center`, flag `ALMANACCO_CENTER_SCREEN`), a partire dalla specifica [docs/specs/almanacco-spec-fw-v0.6-centramento.md](docs/specs/almanacco-spec-fw-v0.6-centramento.md) e da un'immagine di esempio di Flavio Gambardella. **Implementazione**: Claude Code (modello Claude Opus 5.6, Anthropic), sotto la supervisione di Flavio Gambardella. **Nessuna nuova fonte e nessuna libreria nuova.** Sono state usate solo API già elencate per la v0.1 (`fillRect()`, `getTextBounds()` e testo di Adafruit GFX 1.13.0) e un altro font della stessa libreria, `FreeSans9pt7b` (GNU FreeFont, GPL-3.0 con eccezione per i font). Nessun progetto di calendario e-ink è stato cercato, aperto o consultato.

## v0.5.0 "Meteo del giorno" (28 dicembre 2026)

**Implementazione**: Claude Code (modello Claude Opus 5.6, Anthropic), in una sessione nuova, sotto la supervisione di Flavio Gambardella, a partire dalla specifica [docs/specs/almanacco-spec-fw-v0.5-meteo.md](docs/specs/almanacco-spec-fw-v0.5-meteo.md). Nessun progetto di calendario e-ink (in particolare `kristiantm/eink-family-calendar-esp32`, il suo Google Script e il suo tutorial) è stato cercato, aperto o consultato. Vale per il firmware e per lo script Google. Nessuna libreria nuova. Parte delle pagine web è stata letta da un agente ausiliario con l'elenco degli indirizzi da aprire.

### Fonti consultate

| Fonte | Cosa è stato usato | Link | Licenza |
| --- | --- | --- | --- |
| Specifica Almanacco v0.5 | Comportamento, testi, costanti, casi delle verifiche, dati reali di Milano (Appendice A), metodo di misura dello script | `docs/specs/almanacco-spec-fw-v0.5-meteo.md` | del progetto |
| Google Calendar API v3, `Events.list` e risorsa `Events` | `calendar.readonly` tra le autorizzazioni accettate; `timeMin`, `timeMax`, `singleEvents`, `maxResults`, `nextPageToken` (pagine anche vuote), `primary`; `iCalUID` uguale per tutte le ripetizioni, `start`, `end` esclusa, `attendees[].self` e `responseStatus` | https://developers.google.com/workspace/calendar/api/v3/reference/events/list , https://developers.google.com/workspace/calendar/api/v3/reference/events | CC-BY 4.0 (documentazione) |
| Google Calendar API v3, `Calendars.get` e concetti su calendari ed eventi | `calendar.readonly` accettata; l'identificativo del calendario principale è di norma l'indirizzo dell'account | https://developers.google.com/workspace/calendar/api/v3/reference/calendars/get , https://developers.google.com/workspace/calendar/api/concepts/events-calendars | CC-BY 4.0 (documentazione) |
| Google Calendar API, prestazioni | Parametro `fields` per ricevere solo i campi necessari | https://developers.google.com/workspace/calendar/api/guides/performance | CC-BY 4.0 (documentazione) |
| Google Apps Script, servizi avanzati, servizio Calendar, manifest e autorizzazioni | `enabledAdvancedServices`; attivazione automatica dell'API nel progetto Cloud predefinito; `oauthScopes` esplicite | https://developers.google.com/apps-script/guides/services/advanced , https://developers.google.com/apps-script/advanced/calendar , https://developers.google.com/apps-script/manifest/dependencies , https://developers.google.com/apps-script/concepts/scopes | CC-BY 4.0 (documentazione) |
| Google Apps Script, `Calendar` e `CalendarEvent` | `getEvents()`; `getId()` restituisce l'`iCalUID`; `getMyStatus()` | https://developers.google.com/apps-script/reference/calendar/calendar , https://developers.google.com/apps-script/reference/calendar/calendar-event | CC-BY 4.0 (documentazione) |
| Open-Meteo, Forecast API | Parametri, unità, istante a cui si riferisce ogni variabile, `unixtime` e `utc_offset_seconds`, formato degli errori, tabella dei codici WMO | https://open-meteo.com/en/docs | CC BY 4.0 (dati) |
| Open-Meteo, Geocoding API | Parametri, confronto sull'inizio del nome, `feature_code`, `admin1`, `admin2` | https://open-meteo.com/en/docs/geocoding-api | CC BY 4.0 (dati; località da GeoNames, CC BY) |
| Open-Meteo, termini d'uso e licenza | Limiti, uso non commerciale, attribuzione | https://open-meteo.com/en/terms , https://open-meteo.com/en/licence | n/d |
| Risposte vere di Open-Meteo (`curl`, 28/12/2026) | Forma del JSON, assenza di `results` quando non si trova nulla, copertura dei CAP, nomi delle province | https://api.open-meteo.com , https://geocoding-api.open-meteo.com | CC BY 4.0 (dati) |
| Conoscenza generale del modello | Sigle delle province italiane, distanza di edit (Levenshtein), UTF-8 e codifica degli URL, API di ArduinoJson 7 (filtro e lettura da una fonte propria), HTML e DOM (MDN) | https://arduinojson.org/v7/ , https://developer.mozilla.org | n/d |
| Comando `date` di macOS | Istanti UTC dei casi delle verifiche | n/d | n/d |
| `clang++` di macOS, Node.js, browser | Prove sul computer di firmware, script e pagina con rete, servizi Google e cornice finti scritti per l'occasione (non nel repository) | n/d | n/d |

## v0.4.0 "Eventi del giorno" (27 dicembre 2026)

**Implementazione**: Claude Code (modello Claude Opus 5.6, Anthropic), in una sessione nuova, sotto la supervisione di Flavio Gambardella, a partire dalla specifica [docs/specs/almanacco-spec-fw-v0.4-eventi.md](docs/specs/almanacco-spec-fw-v0.4-eventi.md). Vale per il firmware e per lo script Google. Nessun progetto di calendario e-ink (in particolare `kristiantm/eink-family-calendar-esp32`, il suo Google Script e il suo tutorial) è stato cercato, aperto o consultato. Unica libreria nuova: ArduinoJson 7.4.3, autorizzata da Flavio. Le pagine web sono state lette da un agente ausiliario con l'elenco degli indirizzi da aprire.

### Fonti consultate

| Fonte | Cosa è stato usato | Link | Licenza |
| --- | --- | --- | --- |
| Specifica Almanacco v0.4 | Comportamento, formato, testi, costanti, casi delle verifiche | `docs/specs/almanacco-spec-fw-v0.4-eventi.md` | del progetto |
| Google Apps Script, `CalendarApp`, `Calendar`, `CalendarEvent` | Autorizzazioni di ogni funzione usata (tutte accettano `calendar.readonly`); `getCalendarById()` restituisce `null`; date degli eventi di tutto il giorno nel fuso dello script; `getId()` uguale per tutte le ripetizioni; `getMyStatus()` | https://developers.google.com/apps-script/reference/calendar/calendar-app (e pagine `calendar`, `calendar-event`) | CC-BY 4.0 (documentazione) |
| Google Apps Script, app web e manifest | `doGet`, `doPost`, `e.postData.contents`; `ANYONE_ANONYMOUS`, `USER_DEPLOYING`, `oauthScopes`, `exceptionLogging` | https://developers.google.com/apps-script/guides/web , https://developers.google.com/apps-script/manifest , https://developers.google.com/apps-script/manifest/web-app-api-executable | CC-BY 4.0 (documentazione) |
| Google Apps Script, Content service | Reindirizzamento a un indirizzo monouso su `script.googleusercontent.com` | https://developers.google.com/apps-script/guides/content | CC-BY 4.0 (documentazione) |
| Google Apps Script, `ScriptApp`, `Service`, `Utilities` | `getUrl()` (`null` o indirizzo di sviluppo); `getUuid()`, `computeDigest()`, `formatDate()`, `parseDate()` | https://developers.google.com/apps-script/reference/script/script-app , https://developers.google.com/apps-script/reference/script/service , https://developers.google.com/apps-script/reference/utilities/utilities | CC-BY 4.0 (documentazione) |
| Google Apps Script, deployment | Nuova versione dello stesso deployment con URL invariato; archiviazione | https://developers.google.com/apps-script/concepts/deployments | CC-BY 4.0 (documentazione) |
| ArduinoJson, notizie e registro PlatformIO (`pio pkg show`) | Ultima versione stabile 7.4.3 e avviso di sicurezza del 2 marzo 2026 | https://arduinojson.org/news/ , https://arduinojson.org/news/2026/03/02/security-update/ | MIT |
| Core Arduino-ESP32 3.3.12, `NetworkClientSecure` (`.h`, `.cpp`, righe di `ssl_client.cpp` su timeout e log), `NetworkManager.cpp`, `STA.cpp`, `WiFiSTA.cpp`, `Arduino.h` | `connect()` con indirizzo e nome host, timeout, `lastError()`; `begin()` si scollega da solo se già collegato; `SET_LOOP_TASK_STACK_SIZE` | https://github.com/espressif/arduino-esp32 (copia installata da PlatformIO) | LGPL-2.1 / Apache-2.0 |
| Conoscenza generale del modello | HTTP/1.1 (RFC 9112: blocchi, lunghezza, fine del corpo), API di ArduinoJson 7, JavaScript e DOM (MDN), nomi delle voci dell'editor di Apps Script in italiano | https://www.rfc-editor.org/rfc/rfc9112 , https://arduinojson.org/v7/ , https://developer.mozilla.org | n/d |
| Comando `date` di macOS | Istanti UTC dei casi "data richiesta" | n/d | n/d |
| `clang++` di macOS, Node.js | Prove sul computer con intestazioni, connessioni e servizi Google finti scritti per l'occasione in `.pio/hosttest/` (non nel repository) | n/d | n/d |

## v0.3.1 "NTP nostro e risveglio dopo l'ora" (20 dicembre 2026)

**Implementazione**: Claude Code (modello Claude Opus 5.5, Anthropic), in una sessione nuova, sotto la supervisione di Flavio Gambardella, a partire dalla specifica [docs/specs/almanacco-spec-fw-v0.3.1-ntp-puntualita.md](docs/specs/almanacco-spec-fw-v0.3.1-ntp-puntualita.md). Nessun progetto di calendario e-ink (in particolare `kristiantm/eink-family-calendar-esp32` e il suo tutorial) è stato cercato, aperto o consultato. Nessuna libreria esterna. Il client NTP è scritto dalle RFC 4330 e 5905: **nessuna implementazione NTP esistente** (librerie NTP per Arduino, client SNTP di lwIP o di ESP-IDF) è stata aperta o presa a riferimento. In questa sessione non sono state aperte pagine web: le RFC vengono dalla conoscenza generale del modello, le API dalle intestazioni e dalla configurazione installate da PlatformIO in `~/.platformio/packages`.

### Fonti consultate

| Fonte | Cosa è stato usato | Link | Licenza |
| --- | --- | --- | --- |
| Specifica Almanacco v0.3.1 | Comportamento, costanti, casi delle verifiche automatiche, criteri | `docs/specs/almanacco-spec-fw-v0.3.1-ntp-puntualita.md` | del progetto |
| RFC 4330, "Simple Network Time Protocol (SNTP) Version 4" | Richiesta client (primo byte 0x23, timestamp di trasmissione), controlli sulla risposta (modalità, versione, indicatore di salto, strato, origine, trasmissione diversa da zero), regola delle ere per il 2036 (§3) | https://www.rfc-editor.org/rfc/rfc4330 | n/d (testo RFC, IETF Trust) |
| RFC 5905, "Network Time Protocol Version 4" | Formato del pacchetto di 48 byte e posizione dei campi (§7.3), formato dei timestamp e differenza 1900-1970 (§6), kiss-o'-death con strato 0 e codice nel Reference ID (§7.4), porta 123 | https://www.rfc-editor.org/rfc/rfc5905 | n/d (testo RFC, IETF Trust) |
| ESP-IDF 5.5.5, intestazione `lwip/sockets.h` (wrapper di ESP-IDF e lwIP) installata da PlatformIO | `lwip_socket()`, `lwip_sendto()`, `lwip_recvfrom()`, `lwip_setsockopt()` con `SO_RCVTIMEO` (timeout come `struct timeval`, `LWIP_SO_SNDRCVTIMEO_NONSTANDARD` a 0 in `lwipopts.h`), `lwip_close()`, `sockaddr_in` | https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/lwip.html | Apache-2.0 (lwIP: BSD-3-Clause) |
| ESP-IDF 5.5.5, `sdkconfig` del core installato | Conferma del ritardo casuale del client SNTP del core (`CONFIG_LWIP_SNTP_STARTUP_DELAY`, `CONFIG_LWIP_SNTP_MAXIMUM_STARTUP_DELAY=5000`) e del core locking di lwIP | come sopra | Apache-2.0 |
| Core Arduino-ESP32 3.3.12, `NetworkUdp.cpp` | Solo le righe di `#include` e di creazione del socket, per confermare che `WiFiUDP` usa i socket di lwIP; il client usa i socket direttamente | https://github.com/espressif/arduino-esp32 (copia installata da PlatformIO) | LGPL-2.1 |
| ESP-IDF 5.5, `esp_timer.h`, `sys/time.h` (newlib) | `esp_timer_get_time()` per l'andata e ritorno e per il tempo dal risveglio; `settimeofday()` | https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/esp_timer.html | Apache-2.0 |
| Registri del collaudo v0.3 (`logs/`, non nel repository) | Osservazione che l'ora interna al risveglio segna sempre l'istante programmato (+2,1 s di avvio): timer e ora interna contano con lo stesso oscillatore | n/d | n/d |
| Comando `date` di macOS | Istanti UTC dei casi nuovi delle verifiche automatiche, calcolati il 20/12/2026 (`date -u -j -f ...`) | n/d | n/d |
| Compilatore `clang++` di macOS | Prova delle verifiche automatiche sul computer, con intestazioni finte scritte per l'occasione in `.pio/hosttest/` (non nel repository) | n/d | n/d |

## v0.3.0 "Ora e risveglio orario" (13 dicembre 2026)

**Implementazione**: Claude Code (modello Claude Opus 5.5, Anthropic), in una sessione nuova, sotto la supervisione di Flavio Gambardella, a partire dalla specifica [docs/specs/almanacco-spec-fw-v0.3-ora-risveglio.md](docs/specs/almanacco-spec-fw-v0.3-ora-risveglio.md). Nessun progetto di calendario e-ink (in particolare `kristiantm/eink-family-calendar-esp32` e il suo tutorial) è stato cercato, aperto o consultato. Nessuna libreria esterna per ora, NTP o sonno. L'unica pagina web aperta è quella della LOLIN D32 con il suo schema elettrico, su autorizzazione di Flavio, per la verifica del quarzo (§2 della specifica). Per il resto le fonti sono le intestazioni, i sorgenti e la configurazione installati da PlatformIO in `~/.platformio/packages`, più la conoscenza generale del modello sulla documentazione ufficiale di ESP-IDF, Arduino-ESP32 e POSIX/newlib. Le API sono state verificate sulle intestazioni installate e con una compilazione riuscita dei tre ambienti.

### Fonti consultate

| Fonte | Cosa è stato usato | Link | Licenza |
| --- | --- | --- | --- |
| Specifica Almanacco v0.3 | Comportamento, costanti, casi delle verifiche automatiche, criteri | `docs/specs/almanacco-spec-fw-v0.3-ora-risveglio.md` | del progetto |
| Pagina della LOLIN D32 e schema elettrico ufficiale REV 1.0.0 (`sch_d32_v1.0.0.pdf`) | Assenza del quarzo da 32,768 kHz; IO32 e IO33 collegati solo al connettore JP1 | https://www.wemos.cc/en/latest/d32/d32.html | n/d (documentazione del produttore) |
| ESP-IDF 5.5.5, intestazione `esp_sntp.h` installata da PlatformIO | `esp_sntp_setoperatingmode()`, `esp_sntp_setservername()`, `esp_sntp_init()`, `esp_sntp_stop()`, `esp_sntp_servermode_dhcp()`, `sntp_set_time_sync_notification_cb()` (avviso dopo l'impostazione dell'ora in modalità immediata) | https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/system_time.html | Apache-2.0 (lwIP: BSD-3-Clause) |
| ESP-IDF 5.5.5, `sdkconfig` e `lwipopts.h` del core installato | Orologio RTC dall'oscillatore interno (`CONFIG_RTC_CLK_SRC_INT_RC`); ritardo casuale di partenza del client SNTP (`CONFIG_LWIP_SNTP_STARTUP_DELAY`, massimo 5000 ms); server NTP dal DHCP (`CONFIG_LWIP_DHCP_GET_NTP_SRV`) | come sopra | Apache-2.0 |
| ESP-IDF 5.5, intestazioni `esp_sleep.h`, `esp_attr.h`, `esp_timer.h` | `esp_sleep_enable_timer_wakeup()`, `esp_sleep_get_wakeup_cause()`, `ESP_SLEEP_WAKEUP_TIMER`, `RTC_DATA_ATTR` (memoria RTC conservata nel deep sleep e reinizializzata agli altri avvii), `esp_timer_get_time()` | https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/sleep_modes.html | Apache-2.0 |
| Core Arduino-ESP32 3.3.12, `esp32-hal-time.c` | Come il core configura SNTP e fuso in `configTzTime()`: usato come riferimento, poi sostituito dalle chiamate `esp_sntp_*` per poter ignorare i server del DHCP e fermare il client a fine veglia | https://github.com/espressif/arduino-esp32 (copia installata da PlatformIO) | LGPL-2.1 / Apache-2.0 |
| POSIX/newlib: variabile `TZ`, `setenv()`, `tzset()`, `gettimeofday()`, `localtime_r()`, `strftime()` | Fuso in formato POSIX con le regole `Mm.w.d/ora`, conversione in ora locale, `%Z` per CET/CEST | https://pubs.opengroup.org/onlinepubs/9699919799/basedefs/V1_chap08.html | n/d (documentazione) |
| PlatformIO, filtri del monitor seriale | `pio device monitor --filter time --filter log2file` | https://docs.platformio.org/en/latest/core/userguide/device/cmd_monitor.html | Apache-2.0 (documentazione) |
| Comando `date` di macOS | Istanti UTC dei casi delle verifiche automatiche, calcolati il 13/12/2026 (`date -u -j -f ...`) e ricontrollati convertendo con lo stesso fuso | n/d | n/d |

## v0.2.0 "WiFi e pagina di configurazione" (21 novembre 2026)

**Implementazione**: Claude Code (modello Claude Opus 5.5, Anthropic), in una sessione nuova, sotto la supervisione di Flavio Gambardella, a partire dalla specifica [docs/specs/almanacco-spec-fw-v0.2-wifi.md](docs/specs/almanacco-spec-fw-v0.2-wifi.md). Nessun progetto di calendario e-ink (in particolare `kristiantm/eink-family-calendar-esp32`, il suo tutorial e il suo portale) è stato cercato, aperto o consultato. Nessuna libreria esterna per WiFi o portale (niente WiFiManager o simili). In questa sessione non sono state aperte pagine web di documentazione: le fonti sono le intestazioni, i sorgenti e gli esempi ufficiali installati da PlatformIO in `~/.platformio/packages`, più la conoscenza generale del modello sulla documentazione ufficiale di Arduino-ESP32, ESP-IDF e MDN. Le API sono state verificate sulle intestazioni installate e con una compilazione riuscita.

### Fonti consultate

| Fonte | Cosa è stato usato | Link | Licenza |
| --- | --- | --- | --- |
| Specifica Almanacco v0.2 | Comportamento, testi, costanti, criteri | `docs/specs/almanacco-spec-fw-v0.2-wifi.md` | del progetto |
| Core Arduino-ESP32 3.3.12, libreria `WiFi` (`WiFiAP.h`, `AP.cpp`, `WiFiSTA.h`, `STA.cpp`, `WiFiScan.h`, `WiFiGeneric.h`) | `softAP()`, `softAPConfig()`, `AP.enableDhcpCaptivePortal()`, `scanNetworks(true)`/`scanComplete()`, `persistent()`, `setAutoReconnect()`, gestione dei tentativi interni dopo il primo fallimento | https://github.com/espressif/arduino-esp32 (copia installata da PlatformIO) | LGPL-2.1 |
| Core Arduino-ESP32 3.3.12, libreria `Network` (`NetworkEvents.h`, `NetworkManager.cpp`) | Eventi `ARDUINO_EVENT_WIFI_STA_*` e `ARDUINO_EVENT_WIFI_AP_*`, motivo di disconnessione; comportamento di `hostByName()` (motivo per cui il passo DNS usa direttamente lwIP) | come sopra | LGPL-2.1 |
| Core Arduino-ESP32 3.3.12, librerie `DNSServer` (con l'esempio `CaptivePortal`) e `WebServer` (`WebServer.h`, `Parsing.cpp`) | DNS "pigliatutto", reindirizzamento 302 delle richieste sconosciute, `on()`, `onNotFound()`, `arg()`, `hostHeader()`, `send_P()`; verifica che con il log "verbose" `Parsing.cpp` stampa il corpo delle richieste | come sopra | LGPL-2.1 |
| Core Arduino-ESP32 3.3.12, libreria `NetworkClientSecure` (con l'esempio `WiFiClientSecureBuiltinCACertBundle`) | `useBuiltinCACertBundle()`, `setHandshakeTimeout()`, `connect(host, port, timeout)`, `lastError()` | come sopra | LGPL-2.1 / Apache-2.0 |
| Core Arduino-ESP32 3.3.12, libreria `Preferences` | `begin()`, `isKey()`, `getString()`/`putString()`, `getUShort()`/`putUShort()` | come sopra | LGPL-2.1 |
| ESP-IDF 5.5.5 (intestazioni e `sdkconfig` installati da PlatformIO: `esp_wifi_types_generic.h`, `esp_random.h`, `lwip/dns.h`, `lwip/tcpip.h`, `esp_crt_bundle.h`) | Codici `WIFI_REASON_*`; `esp_random()` (casuale vero con la radio accesa); `dns_gethostbyname_addrtype()`, `dns_clear_cache()`, `LOCK_TCPIP_CORE()`; presenza del bundle completo dei certificati (`CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_FULL`) | https://docs.espressif.com/projects/esp-idf/en/stable/esp32/ | Apache-2.0 (lwIP: BSD-3-Clause) |
| GxEPD2 1.6.9 (`GxEPD2_EPD.cpp`), già elencata per la v0.1 | Verifica che `end()` chiude il bus SPI, quindi `SPI.begin()` con i nostri pin va ripetuto a ogni schermata | https://github.com/ZinggJM/GxEPD2 | GPL-3.0 |
| Adafruit GFX Library 1.13.0, già elencata per la v0.1 | Font `FreeMonoBold18pt7b`, `FreeSansBold18pt7b`, `FreeSans12pt7b` | https://github.com/adafruit/Adafruit-GFX-Library | BSD-2-Clause (font: GNU FreeFont, GPL-3.0 con eccezione per i font) |
| HTML, CSS e JavaScript della pagina | Conoscenza generale del modello su MDN: `fetch`, `URLSearchParams`, `TextEncoder`, `textContent`, `prefers-color-scheme`, `aria-live` | https://developer.mozilla.org | CC-BY-SA 2.5 (documentazione) |
| `https://www.google.com/generate_204` | Verifica che risponde 204: richiesta di prova fatta il 21/11/2026 con `curl` | n/d | n/d |

## v0.1.3 (18 novembre 2026)

Esito "troppo breve" del refresh completo, per evitare falsi "Refresh completo" con il pin BUSY scollegato (costante `EPD_FULL_REFRESH_MIN_MS`), richiesto da Flavio Gambardella dopo misure al banco. **Nessuna nuova fonte.** La soglia di 1000 ms viene dai tempi misurati da Flavio con la diagnostica seriale di GxEPD2 1.6.9, già elencata per la v0.1. Nessun progetto di calendario e-ink è stato consultato.

## v0.1.2 (16 novembre 2026)

Modalità pulizia schermo (ambiente PlatformIO `lolin_d32_clear`, flag `ALMANACCO_CLEAR_SCREEN`), richiesta da Flavio Gambardella. **Nessuna nuova fonte.** Sono state usate solo API già elencate per la v0.1 (`setFullWindow()`, `fillScreen()`, `display()` di GxEPD2 1.6.9) e opzioni di `platformio.ini` (`default_envs`, `extends`, `build_flags`) dalla conoscenza generale del modello sulla documentazione di PlatformIO, verificate con una compilazione riuscita di entrambi gli ambienti. Nessun progetto di calendario e-ink è stato consultato.

## v0.1.1 (13 novembre 2026)

Correzione della diagnostica seriale in caso di timeout del pin BUSY, richiesta da Flavio Gambardella dopo la prova al banco. **Nessuna nuova fonte.** Sono stati riletti solo file di GxEPD2 1.6.9 già elencati per la v0.1: `GxEPD2_BW.h` (`display()`, che termina con `powerOff()`) e `epd/GxEPD2_750_T7.cpp` (`refresh()`, `_PowerOn()`, `_PowerOff()`, `_Update_Full()`).

## v0.1 "Hello world" (12 novembre 2026)

**Implementazione**: Claude Code (modello Claude Opus 5.5, Anthropic), in una sessione nuova, sotto la supervisione di Flavio Gambardella. Il punto di partenza è la specifica [docs/specs/almanacco-spec-fw-v0.1-hello-world.md](docs/specs/almanacco-spec-fw-v0.1-hello-world.md). Nessun progetto di calendario e-ink è stato cercato, aperto o consultato. Le domande sui dettagli mancanti sono state poste a Flavio.

### Fonti consultate

| Fonte | Cosa è stato usato | Link | Licenza |
| --- | --- | --- | --- |
| Specifica Almanacco v0.1 | Comportamento, pin, struttura, criteri | `docs/specs/almanacco-spec-fw-v0.1-hello-world.md` | del progetto |
| GxEPD2 1.6.9: intestazioni e sorgenti della libreria (`GxEPD2_BW.h`, `GxEPD2_EPD.h/.cpp`, `epd/GxEPD2_750_T7.h/.cpp`) | Firma di `init()` (diagnostica, durata del reset, selezione SPI), `hibernate()`, `end()`, livello attivo e timeout del pin BUSY del driver GDEW075T7 | https://github.com/ZinggJM/GxEPD2 (copia installata da PlatformIO in `.pio/libdeps`) | GPL-3.0 |
| GxEPD2 1.6.9: esempio `GxEPD2_Example.ino` | Impulso di reset di 2 ms per le driver board Waveshare con circuito di reset "intelligente"; uso di `SPI.begin()` con pin rimappati sull'ESP32; impostazioni SPI a 4 MHz | https://github.com/ZinggJM/GxEPD2/tree/master/examples/GxEPD2_Example | GPL-3.0 |
| Adafruit GFX Library 1.13.0 | `getTextBounds()`, `drawRect()`, font FreeSans inclusi nella libreria | https://github.com/adafruit/Adafruit-GFX-Library | BSD-2-Clause (font: GNU FreeFont, GPL-3.0 con eccezione per i font) |
| Core Arduino-ESP32 3.3.12: `SPIClass::begin()` | Verifica che una seconda chiamata a `begin()` (fatta da GxEPD2) non reimposti i pin già scelti | https://github.com/espressif/arduino-esp32 (copia installata da PlatformIO) | LGPL-2.1 |
| API ESP-IDF 5.5 (intestazioni installate da PlatformIO: `driver/rtc_io.h`, `esp_sleep.h`, `esp_system.h`, `esp_mac.h`) | `esp_deep_sleep_start()`, `esp_sleep_disable_wakeup_source()`, `rtc_gpio_hold_en/dis()`, `esp_reset_reason()`, `esp_efuse_mac_get_default()` | https://docs.espressif.com/projects/esp-idf/en/stable/esp32/ | Apache-2.0 |
| Registro PlatformIO | Versioni disponibili di `platformio/espressif32`, `zinggjm/GxEPD2`, `adafruit/Adafruit GFX Library` (`pio pkg show`) | https://registry.platformio.org | n/d |
| Note di rilascio di platform-espressif32 | Versioni del core Arduino e di ESP-IDF incluse in 8.0.0, 7.x e 6.13.0, per scegliere la piattaforma | https://github.com/platformio/platform-espressif32/releases | Apache-2.0 |

Per le API di Espressif, Arduino-ESP32 e PlatformIO (opzioni di `platformio.ini` come `build_src_flags`) è servita anche la conoscenza generale del modello, che deriva dalla documentazione ufficiale di questi progetti. In questa sessione le pagine web di quella documentazione non sono state aperte. Le API sono state verificate sulle intestazioni installate e con una compilazione riuscita.

Il testo di `LICENSE` è la GNU GPL v3 integrale e invariata (https://www.gnu.org/licenses/gpl-3.0.txt). Era già presente nel commit iniziale del repository.
