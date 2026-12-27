// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Pin, rotazione e tutte le costanti di Almanacco.
//
// Tutto ciò che dipende dal cablaggio o dal pannello sta qui: se cambi un
// collegamento sulla breadboard, cambi una riga sola in questo file. Dalla
// v0.2 qui stanno anche le costanti del WiFi, del portale di configurazione
// e della prova di connettività, dalla v0.3 quelle dell'ora e del ciclo di
// aggiornamento, dalla v0.3.1 quelle del client NTP e della deriva, dalla
// v0.4 quelle della richiesta degli eventi: ogni durata e ogni timeout si
// cambia in un posto solo.

#pragma once

#include <stddef.h>
#include <stdint.h>

// --- Collegamenti tra LOLIN D32 e Waveshare e-Paper Driver HAT -------------
//
// Il display riceve soltanto, quindi MISO non è collegato. Evitiamo GPIO 12:
// è un pin di "strapping" che l'ESP32 legge all'accensione per decidere la
// tensione della flash, e un carico esterno lì può impedire l'avvio.

constexpr int8_t PIN_EPD_SCK = 13;   // CLK della driver board (clock SPI)
constexpr int8_t PIN_EPD_MOSI = 14;  // DIN della driver board (dati SPI)
constexpr int8_t PIN_EPD_MISO = -1;  // non usato: -1 dice alla libreria SPI di non riservare alcun pin
constexpr int8_t PIN_EPD_CS = 15;    // chip select, attivo basso
constexpr int8_t PIN_EPD_DC = 27;    // basso = comando, alto = dati
constexpr int8_t PIN_EPD_RST = 26;   // reset del controller, attivo basso
constexpr int8_t PIN_EPD_BUSY = 25;  // il controller lo tiene basso mentre lavora
constexpr int8_t PIN_EPD_PWR = 33;   // accensione della driver board, attivo alto

// --- Alimentazione della driver board --------------------------------------

// Dopo aver portato PWR alto, il regolatore della driver board impiega un
// attimo a portare stabile la tensione del pannello. Se parlassimo subito al
// controller, potrebbe essere ancora spento e non rispondere al reset.
// 50 ms è un margine ampio rispetto ai tempi tipici di un regolatore: se il
// display non risponde, prova ad aumentarlo (per esempio a 200).
constexpr uint32_t EPD_PWR_SETTLE_MS = 50;

// --- Inizializzazione del controller ---------------------------------------

// Durata dell'impulso di reset (pin RST basso), in millisecondi.
// 2 ms è il valore che GxEPD2 consiglia per le driver board Waveshare più
// recenti, che hanno un circuito di reset "intelligente": con un impulso
// lungo quel circuito può spegnere il pannello invece di resettarlo.
// Se il display non risponde (timeout di BUSY), prova 10 ms, cioè il valore
// predefinito di GxEPD2 per i pannelli senza quel circuito.
constexpr uint16_t EPD_RESET_PULSE_MS = 2;

// Velocità del bus SPI verso il display. 4 MHz è il valore usato negli esempi
// di GxEPD2 e tollera bene i cavetti Dupont lunghi della breadboard.
constexpr uint32_t EPD_SPI_HZ = 4000000;

// Durata minima plausibile di un refresh completo, in millisecondi.
// Se BUSY non è collegato, il pin GPIO 25 resta "flottante" (né alto né
// basso): a volte sembra sempre occupato e GxEPD2 va in timeout, altre volte
// sembra subito libero e le attese finiscono in pochi microsecondi. In questo
// secondo caso il refresh sembrerebbe riuscito, ma è durato troppo poco
// perché il pannello abbia davvero ridisegnato l'immagine.
// Valori misurati al banco: con il display collegato un refresh completo
// reale dura circa 3341 ms in totale (_PowerOn ~127 ms, _Update_Full
// ~2633 ms, _PowerOff ~29 ms); con BUSY scollegato è stato stampato
// "Refresh completo: 552 ms", un falso positivo. 1000 ms sta ben sotto il
// valore reale e ben sopra quello falso.
constexpr uint32_t EPD_FULL_REFRESH_MIN_MS = 1000;

// --- Orientamento ----------------------------------------------------------

// Il pannello è nativamente orizzontale (800x480). Le rotazioni 1 e 3 lo
// rendono verticale (480x800), una capovolta rispetto all'altra.
// Al banco: se il testo appare capovolto, cambia 1 in 3 (o viceversa).
constexpr uint8_t EPD_ROTATION = 1;

// --- Seriale ---------------------------------------------------------------

constexpr uint32_t SERIAL_BAUD = 115200;

// Attesa massima del monitor seriale all'avvio. Il convertitore USB-seriale
// della D32 non dice all'ESP32 se dall'altra parte c'è un monitor aperto,
// quindi aspettiamo comunque questo tempo per dare al monitor modo di
// collegarsi dopo un reset.
constexpr uint32_t SERIAL_WAIT_MS = 2000;

// --- Hotspot della cornice -------------------------------------------------

// Nome dell'hotspot: prefisso + ultime quattro cifre esadecimali del MAC
// (quello stampato in seriale all'avvio), per distinguere due cornici vicine.
constexpr const char* AP_SSID_PREFIX = "Almanacco-";

// Indirizzo della cornice sulla rete dell'hotspot. 192.168.4.1 è anche il
// valore predefinito del core Arduino-ESP32: lo fissiamo comunque perché è
// scritto sul display e deve funzionare sempre.
constexpr uint8_t AP_IP[4] = {192, 168, 4, 1};

// Lunghezza della password dell'hotspot. WPA2 richiede almeno 8 caratteri.
constexpr size_t AP_PASS_LEN = 8;

// Alfabeto della password dell'hotspot: minuscole e cifre senza i caratteri
// che si confondono leggendo il display (0/o, 1/l/i). 31 simboli su 8
// posizioni sono circa 39 bit: basta per un hotspot acceso pochi minuti.
constexpr const char* AP_PASS_ALPHABET = "abcdefghjkmnpqrstuvwxyz23456789";

// Canale radio di partenza dell'hotspot. Quando la cornice si collega alla
// rete di casa (AP+STA) la radio è una sola, quindi l'hotspot si sposta sul
// canale del router (§5.4.7 della specifica).
constexpr int AP_CHANNEL = 1;

// Numero massimo di dispositivi collegati all'hotspot nello stesso momento.
constexpr int AP_MAX_CLIENTS = 4;

// --- Spegnimento dell'hotspot (§5.3) ---------------------------------------

// Senza attività per questo tempo l'hotspot si spegne. Stampato anche sul
// display (in minuti interi), quindi conviene un multiplo di 60 000.
// Era 2 minuti nella prima stesura: alla prova al banco del 21/11/2026
// Flavio li ha trovati troppo pochi ("mettono ansia"), quindi 5.
constexpr uint32_t AP_IDLE_TIMEOUT_MS = 5UL * 60UL * 1000UL;

// Tetto massimo dall'apertura dell'hotspot, attività o no: evita che un
// telefono dimenticato con la pagina aperta tenga la radio accesa per ore.
constexpr uint32_t AP_MAX_ON_MS = 15UL * 60UL * 1000UL;

// Ogni quanto la seriale ricorda tra quanto si spegne l'hotspot.
constexpr uint32_t AP_STATUS_LOG_INTERVAL_MS = 30UL * 1000UL;

// --- Pagina di configurazione ----------------------------------------------

// Ogni quanto la pagina aperta invia il segnale di presenza: ben sotto
// AP_IDLE_TIMEOUT_MS, così chi sta scrivendo la password non viene interrotto.
constexpr uint32_t PORTAL_HEARTBEAT_MS = 20UL * 1000UL;

// Ogni quanto la pagina chiede lo stato durante il collegamento e la scansione.
constexpr uint32_t PORTAL_POLL_MS = 2UL * 1000UL;

// Per quanto la pagina mostra l'esito riuscito prima che l'hotspot si spenga.
constexpr uint32_t PORTAL_RESULT_SHOW_MS = 10UL * 1000UL;

// Soglie (in dBm) per descrivere a parole il segnale delle reti trovate.
// -60 dBm o più: ottimo; fino a -72 dBm: buono; sotto: debole. Sotto i
// -80 dBm circa il collegamento dell'ESP32 diventa spesso instabile.
constexpr int8_t RSSI_EXCELLENT_DBM = -60;
constexpr int8_t RSSI_GOOD_DBM = -72;

// --- Prova di connettività (§5.5) ------------------------------------------

// Passi 1 e 2 insieme: associazione al router e indirizzo IP dal DHCP.
// Un router domestico di solito risponde in 2-5 s; 20 s coprono anche un
// router lento o un segnale debole.
constexpr uint32_t CHECK_WIFI_TIMEOUT_MS = 20UL * 1000UL;

// Passo 3: risoluzione del nome. lwIP da solo riproverebbe per più tempo:
// fissiamo noi il limite per avere una misura confrontabile tra le prove.
constexpr uint32_t CHECK_DNS_TIMEOUT_MS = 5UL * 1000UL;

// Passo 4: connessione TCP, scambio TLS con verifica del certificato e
// risposta HTTP. Il TLS sull'ESP32 classico richiede da solo circa 1 s.
constexpr uint32_t CHECK_HTTPS_TIMEOUT_MS = 10UL * 1000UL;

// Indirizzo della prova HTTPS. Risponde 204 (nessun contenuto) quando c'è
// internet: verificato il 21/11/2026. Risposta piccola, quindi poco tempo
// di radio accesa.
constexpr const char* CHECK_HOST = "www.google.com";
constexpr uint16_t CHECK_HTTPS_PORT = 443;
constexpr const char* CHECK_PATH = "/generate_204";
constexpr int CHECK_EXPECTED_STATUS = 204;

// --- Ora e NTP (§5.4 della specifica v0.3, §3 della v0.3.1) ---------------
//
// Fuso e server sono costanti, non impostazioni: il mercato è solo l'Italia.

// Fuso italiano in formato POSIX: ora solare UTC+1 ("CET-1": in POSIX il
// segno è invertito), ora legale UTC+2 ("CEST") dall'ultima domenica di
// marzo alle 02:00 (M3.5.0) all'ultima domenica di ottobre alle 03:00
// (M10.5.0/3). La libreria C ne ricava da sola i cambi d'ora di ogni anno.
constexpr const char* TIME_ZONE_POSIX = "CET-1CEST,M3.5.0,M10.5.0/3";

// Server NTP: il pool italiano come principale, Google come riserva. Il
// client NTP del progetto (ntp_client) interroga il secondo solo se il primo
// non si risolve, non risponde o risponde in modo non valido (§3 della
// specifica v0.3.1).
constexpr const char* NTP_SERVER_PRIMARY = "it.pool.ntp.org";
constexpr const char* NTP_SERVER_BACKUP = "time.google.com";

// Porta UDP dei server NTP (RFC 5905).
constexpr uint16_t NTP_PORT = 123;

// Attesa massima per ciascun server: vale sia per la risoluzione del nome
// sia per la risposta NTP. Un server raggiungibile risponde in poche decine
// di millisecondi; 2 s coprono anche una linea 4G lenta.
constexpr uint32_t NTP_SERVER_TIMEOUT_MS = 2UL * 1000UL;

// Tetto complessivo della sincronizzazione, server di riserva compreso
// (era 10 s nella v0.3, quando comprendeva il ritardo casuale di partenza
// del client SNTP del core, che non usiamo più).
constexpr uint32_t NTP_SYNC_MAX_MS = 5UL * 1000UL;

// --- Deriva del timer del deep sleep (§5.3 della specifica v0.3.1) --------

// Peso della media mobile esponenziale che aggiorna la deriva stimata a ogni
// misura: 0,3 segue in poche ore un cambio lento (temperatura) senza farsi
// trascinare da una misura isolata.
constexpr float DRIFT_EMA_WEIGHT = 0.3f;

// Una misura oltre questo valore, in valore assoluto, è anomala: non
// aggiorna la stima. Al collaudo della v0.3 la deriva è stata tra +0,84 % e
// +1,97 %.
constexpr float DRIFT_MAX_PLAUSIBLE_PCT = 5.0f;

// Brevi sonni senza radio consecutivi al massimo per la stessa ora piena di
// riferimento (§5.4): dopo si prosegue comunque, così una stima sbagliata
// non può tenere la cornice in un ciclo di risvegli.
constexpr uint8_t MAX_SHORT_SLEEPS = 2;

// --- Ciclo di aggiornamento (§5.4) -----------------------------------------
//
// Le costanti di un ciclo stanno in una struttura, così la funzione che
// calcola il prossimo risveglio le riceve come parametro: le verifiche
// automatiche dell'ambiente rapido (§5.4.1) la provano con quelle orarie.

struct CycleTiming {
  // Periodo degli aggiornamenti: la cornice si sveglia ai suoi multipli
  // (ore piene, oppure minuti pari nella prova rapida).
  uint32_t intervalS;
  // Una veglia fino a questo tempo PRIMA di un multiplo vale come
  // aggiornamento di quel multiplo: il timer del deep sleep può svegliare
  // in anticipo, e un secondo sonno di pochi istanti sprecherebbe un ciclo.
  uint32_t toleranceS;
  // Sotto questo sonno si salta al multiplo successivo.
  uint32_t minSleepS;
  // Sonno fisso, senza allineamento, quando l'ora non è mai stata
  // sincronizzata (non si sa che ore sono).
  uint32_t fallbackSleepS;
  // Il risveglio si programma questo tempo DOPO il multiplo (§5.2 della
  // v0.3.1): così una stima imperfetta della deriva fa svegliare un po' più
  // tardi o un po' più presto, ma comunque dopo l'ora piena.
  uint32_t marginS;
};

// Ciclo reale: ogni ora piena, tolleranza 5 minuti, sonno minimo 60 s,
// margine 30 s. La deriva misurata varia di circa ±0,6 % intorno alla media,
// cioè circa ±20 s su un'ora: 30 s la coprono anche con una stima imperfetta.
constexpr CycleTiming HOURLY_TIMING = {60UL * 60UL, 5UL * 60UL, 60UL, 60UL * 60UL, 30UL};

// Prova rapida al banco (ambiente lolin_d32_fast): ogni 2 minuti, allineato
// ai minuti pari, tolleranza 10 s, sonno minimo 20 s, margine 2 s. Il sonno
// minimo resta ben sopra la durata di una veglia (radio + refresh, circa
// 10 s).
constexpr CycleTiming FAST_TIMING = {2UL * 60UL, 10UL, 20UL, 2UL * 60UL, 2UL};

// Le costanti in uso: le sceglie il flag ALMANACCO_FAST_CYCLE dell'ambiente.
#ifdef ALMANACCO_FAST_CYCLE
constexpr CycleTiming CYCLE_TIMING = FAST_TIMING;
#else
constexpr CycleTiming CYCLE_TIMING = HOURLY_TIMING;
#endif

// Ogni quanti risvegli la seriale stampa il blocco completo delle statistiche.
constexpr uint32_t STATS_BLOCK_EVERY_WAKES = 6;

// --- Eventi del calendario (specifica v0.4) --------------------------------

// Tempo massimo di tutta la richiesta degli eventi, reindirizzamento
// compreso (§5.4.7). Lo script di Google impiega di solito qualche secondo;
// oltre 20 s la radio accesa costa più di un aggiornamento saltato.
constexpr uint32_t EVENTS_TOTAL_TIMEOUT_MS = 20UL * 1000UL;

// Attesa massima per risolvere ciascuno dei due nomi di Google, sempre
// dentro il tempo complessivo: come il passo DNS della prova di connettività.
constexpr uint32_t EVENTS_DNS_TIMEOUT_MS = 5UL * 1000UL;

// Corpo massimo della risposta (§5.4.4): 20 eventi da 80 caratteri stanno
// in circa 8 KB; il limite protegge la memoria da risposte anomale.
constexpr size_t EVENTS_MAX_BODY_BYTES = 16UL * 1024UL;

// Lunghezza massima di una riga di intestazione HTTP che ci interessa, cioè
// l'indirizzo monouso di Google (alcune centinaia di caratteri).
constexpr size_t EVENTS_MAX_HEADER_LINE = 2048;

// Eventi al massimo nella risposta e caratteri Unicode al massimo in un
// titolo: sono i limiti dello script (§3.5), qui ricontrollati. In UTF-8 un
// carattere occupa fino a 4 byte.
constexpr size_t EVENTS_MAX_COUNT = 20;
constexpr size_t EVENT_TITLE_MAX_CHARS = 80;
constexpr size_t EVENT_TITLE_MAX_BYTES = EVENT_TITLE_MAX_CHARS * 4;

// Eventi al massimo sulla schermata 4 (§6): con le altre righe sono quelli
// che ci stanno in 800 pixel di altezza.
constexpr size_t EVENTS_SHOWN_MAX = 8;

// Lunghezza massima del codice unico incollato nella pagina (§4). Un codice
// vero è lungo circa 150 caratteri.
constexpr size_t CALENDAR_CODE_MAX_LEN = 300;

// Cifre esadecimali della chiave dello script (§3.2).
constexpr size_t CALENDAR_KEY_LEN = 32;

// Guida per preparare lo script, mostrata nella pagina come testo da
// ricopiare: il telefono collegato all'hotspot può non avere internet.
constexpr const char* CALENDAR_GUIDE_URL =
    "github.com/fgambardella/almanacco-eink-esp32-fw/tree/main/google-script";
