# Almanacco firmware

**Almanacco** è un calendario da parete su carta elettronica (e-ink) per la famiglia, basato su ESP32.

Questa è la versione **v0.2.0 "WiFi e pagina di configurazione"**. A ogni accensione o reset la cornice:

1. apre un **hotspot WiFi protetto** (`Almanacco-XXXX`) e mostra sul display come collegarsi;
2. serve una **pagina di configurazione in italiano** (`http://192.168.4.1`), che di solito il telefono apre da solo;
3. riceve nome e password della rete di casa, li **prova** e li salva solo se sono giusti;
4. verifica la **connettività internet** in quattro passi misurati (associazione, indirizzo IP, DNS, HTTPS);
5. mostra l'esito sul display, spegne la driver board e va in **deep sleep** fino al prossimo RESET.

Ora, calendario, meteo, lettere accentate sul display e batteria arriveranno nelle versioni successive. La specifica di questa versione è in [docs/specs/almanacco-spec-fw-v0.2-wifi.md](docs/specs/almanacco-spec-fw-v0.2-wifi.md); quella della v0.1 in [docs/specs/almanacco-spec-fw-v0.1-hello-world.md](docs/specs/almanacco-spec-fw-v0.1-hello-world.md).

## Hardware

Invariato rispetto alla v0.1.

- **Scheda**: WEMOS LOLIN D32 (ESP32-WROOM-32, 4 MB di flash), alimentata **solo da USB**.
- **Batteria LiPo: NON collegata** in questa fase.
- **Display**: Waveshare 7.5" e-Paper V2, 800×480, bianco/nero (controller GDEW075T7), con **e-Paper Driver HAT** (pin PWR, cavo a 9 poli).

### Collegamenti

| Segnale driver board | Funzione | Pin LOLIN D32 |
| --- | --- | --- |
| VCC | Alimentazione 3,3 V | 3V |
| GND | Massa | GND |
| DIN | SPI MOSI | GPIO 14 |
| CLK | SPI SCK | GPIO 13 |
| CS | Chip select (attivo basso) | GPIO 15 |
| DC | Dati/comando | GPIO 27 |
| RST | Reset (attivo basso) | GPIO 26 |
| BUSY | Display occupato | GPIO 25 |
| PWR | Accensione della driver board (attivo alto) | GPIO 33 |

- VCC va sul pin **3V**, mai su 5V/USB.
- MISO non si usa. GPIO 12 resta libero: è un pin di strapping e influisce sull'avvio.
- Tutti i pin e tutte le costanti (durate, timeout, indirizzo di prova, nome dell'hotspot) sono in [include/board_pins.h](include/board_pins.h).

La driver board resta accesa **solo durante un refresh**: anche mentre l'hotspot aspetta per minuti, il pannello non è alimentato.

## Toolchain

Per compilare serve [PlatformIO](https://platformio.org/): l'estensione per VS Code oppure la riga di comando (`brew install platformio` su macOS).

Versioni fissate in [platformio.ini](platformio.ini), invariate rispetto alla v0.1:

| Componente | Versione | Motivo |
| --- | --- | --- |
| Piattaforma `platformio/espressif32` | 8.0.0 | È l'ultima versione stabile (non pre-release). È la prima versione ufficiale PlatformIO con il core Arduino-ESP32 3.x (3.3.12, basato su ESP-IDF 5.5). Le serie 6.x e 7.x restano sul core 2.0.17, che non riceve più aggiornamenti. |
| GxEPD2 | 1.6.9 | Contiene il driver `GxEPD2_750_T7` per il pannello V2. |
| Adafruit GFX Library | 1.13.0 | Fornisce testo e font usati da GxEPD2. |

WiFi, hotspot, DNS, server web, impostazioni e HTTPS usano **solo le librerie incluse nel core** Arduino-ESP32 (`WiFi`, `DNSServer`, `WebServer`, `Preferences`, `NetworkClientSecure`), senza librerie esterne. La v0.2 compila solo con la piattaforma 8.0.0: il ripiego 7.1.3 della v0.1 non è più utilizzabile, perché il core 2.0.17 non ha `NetworkClientSecure` né l'opzione DHCP del captive portal.

### Certificati per la prova HTTPS

La prova HTTPS verifica il certificato di `www.google.com` con il **bundle di certificati radice incluso nel core** (ESP-IDF `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE`, elenco completo di Mozilla, attivato da `useBuiltinCACertBundle()`). Non c'è nessun certificato scritto nel codice, quindi nessuna scadenza da seguire qui: il bundle si aggiorna insieme alla piattaforma. La verifica del certificato non viene mai disattivata.

### Spazio in flash e tabella delle partizioni

La flash da 4 MB è divisa in zone dalla **tabella delle partizioni**. Dalla v0.2 il progetto usa `min_spiffs.csv`, inclusa nel core (riga `board_build.partitions` in `platformio.ini`):

| Zona | Dimensione | A cosa serve |
| --- | --- | --- |
| `nvs` | 20 KB | Impostazioni (rete, password dell'hotspot) |
| `otadata` | 8 KB | Quale delle due zone firmware avviare |
| `app0`, `app1` | 1,875 MB ciascuna | Firmware: una zona in uso, l'altra per un futuro aggiornamento via WiFi (OTA) |
| `spiffs` | 128 KB | File system, oggi non usato |
| `coredump` | 64 KB | Diagnostica dopo un crash |

La tabella predefinita della LOLIN D32 aveva zone firmware da 1,25 MB, che il firmware v0.2 riempiva al 99,9%. Con `min_spiffs.csv` occupa **1 309 392 byte su 1 966 080 (66,6%)**: restano circa 640 KB. Si è scelta questa invece di `huge_app.csv` (3 MB, ma una zona sola e niente OTA) per tenere aperto l'aggiornamento della cornice senza cavo: Almanacco non avrà un server proprio, quindi gli aggiornamenti arriveranno dalle release su GitHub, via USB e in futuro scaricati dalla cornice stessa.

**Cambiando tabella delle partizioni bisogna cancellare la flash** prima di caricare il firmware (`pio run -t erase`, poi `pio run -t upload`): le impostazioni salvate si perdono e la password dell'hotspot viene rigenerata.

**Porta seriale non visibile?** La D32 comunica con il computer tramite un convertitore USB-seriale. Leggi la sigla sul chip vicino al connettore USB: se è un CH340, installa il driver WCH. Le versioni recenti di macOS di solito lo includono già. Prova anche un altro cavo, perché alcuni cavi trasportano solo la ricarica e non i dati.

## Compilare, caricare, monitor seriale

```bash
pio run                  # compila
pio run -t upload        # compila e carica sulla scheda
pio device monitor       # apre il monitor seriale a 115200 baud (Ctrl+C per uscire)
pio run -t erase         # cancella TUTTA la flash, impostazioni comprese (rete e password dell'hotspot)
```

Non alzare il livello di log del core a 5 (`CORE_DEBUG_LEVEL=5`, "verbose"): la libreria WebServer stamperebbe in seriale il corpo delle richieste, cioè anche la password della rete di casa. Il codice rifiuta di compilare in quel caso.

## Come funziona

### Hotspot e pagina

- **Nome**: `Almanacco-XXXX`, dove `XXXX` sono le ultime quattro cifre esadecimali del MAC stampato in seriale all'avvio.
- **Password**: 8 caratteri casuali (minuscole e cifre, senza `0 o 1 l i`), generati al primo avvio con il generatore hardware dell'ESP32 e salvati. Restano uguali ai riavvii; cambiano solo dopo `pio run -t erase`. Sono scritti sul display e stampati in seriale.
- **Indirizzo**: `http://192.168.4.1`. Un server DNS risponde a ogni nome con questo indirizzo, e l'opzione DHCP 114 lo comunica ai telefoni recenti: di solito la pagina si apre da sola.
- La pagina mostra la rete salvata (con "Mantieni questa rete"), le reti trovate ordinate per segnale ("ottimo / buono / debole" e il valore in dBm), il campo per il nome scritto a mano, il campo password con "Mostra la password", il pulsante "Salva e collega" e il conto alla rovescia dell'hotspot.
- La password salvata **non arriva mai alla pagina**: "Mantieni questa rete" chiede alla cornice di usare quella che ha già.

### Spegnimento dell'hotspot

- Conta come attività: un dispositivo che si collega all'hotspot, ogni richiesta alla pagina, il segnale di presenza che la pagina aperta invia ogni 20 s. Le richieste automatiche con cui il telefono controlla la connessione **non** contano, altrimenti un telefono collegato con la pagina chiusa terrebbe acceso l'hotspot.
- Senza attività per **5 minuti** l'hotspot si spegne; comunque dopo **15 minuti** dall'apertura.
- Allo spegnimento: con una rete salvata la cornice fa la prova di connettività e mostra l'esito; senza rete salvata mostra "Configurazione non completata".

### Prova di connettività

| Passo | Cosa verifica | Timeout |
| --- | --- | --- |
| 1. Associazione | Collegamento alla rete WiFi | 20 s (insieme al passo 2) |
| 2. Indirizzo IP | Indirizzo dal router (DHCP) | |
| 3. DNS | Risoluzione di `www.google.com` | 5 s |
| 4. HTTPS | `GET https://www.google.com/generate_204`, con verifica del certificato, risposta attesa 204 | 10 s |

Le credenziali si salvano solo se riescono i passi 1 e 2. Se fallisce il passo 3 o 4 vengono salvate comunque (nome e password erano giusti) e la pagina spiega che il problema è del router o della linea. Dopo un esito riuscito la pagina lo mostra per 10 s, poi l'hotspot si spegne.

## Procedura di prova al banco

1. Cablaggio invariato rispetto al collaudo della v0.1; batteria **scollegata**; D32 collegata via USB dati.
2. Per partire da zero (obbligatorio la prima volta, perché la v0.2 cambia la tabella delle partizioni): `pio run -t erase`, poi `pio run -t upload` e `pio device monitor`.
3. Annota dal display nome e password dell'hotspot. Collega il telefono all'hotspot.
4. Esegui i casi del §8 della specifica **in quest'ordine**: 3 (password errata), 4 (rete inesistente), 6 (internet assente), 5 (dati giusti), 7, 9, 8 (dopo un nuovo erase). Dopo ogni caso che finisce in deep sleep, premi RESET per ripartire.
5. Per ogni caso copia dalla seriale la riga `Connettivita': ...` e annotala nel registro del collaudo (§11 della specifica).
6. A fine sessione, se il display resta inutilizzato a lungo: `pio run -e lolin_d32_clear -t upload`.

Seriale attesa dopo un erase (esempio):

```
Almanacco firmware v0.2.0 wifi-config
Chip: ESP32-D0WD..., revisione ...
Flash: 4 MB
MAC: xx:xx:xx:xx:AB:CD
Causa dell'avvio: accensione o tasto RESET (codice 1)
Nessuna rete salvata
Password dell'hotspot generata e salvata
Hotspot aperto: Almanacco-ABCD, password xxxxxxxx, pagina http://192.168.4.1
Display: schermata "Istruzioni"
PWR: driver board accesa
...                      (diagnostica di GxEPD2)
Refresh completo: ~3300 ms
PWR: driver board spenta
Scansione: N reti trovate
Hotspot: dispositivo collegato (1 collegati)
Hotspot: si spegne tra 298 s senza attivita'
```

Con i dati giusti, dopo "Salva e collega":

```
Prova di connettivita' sulla rete: <nome>
Passo 1 (associazione): OK, 2140 ms, canale 6, segnale -58 dBm
Passo 2 (indirizzo IP): OK, 310 ms, indirizzo 192.168.1.23
Passo 3 (DNS): OK, 45 ms, www.google.com -> ...
Passo 4 (HTTPS): OK, 980 ms, codice HTTP 204
Connettivita': OK (assoc 2140 ms, IP 310 ms, DNS 45 ms, HTTPS 980 ms, totale 3475 ms)
Rete salvata: <nome>
Hotspot spento: configurazione completata
Display: schermata "Esito"
...
WiFi spento
Deep sleep: premi RESET per ripetere
```

La password della rete di casa non compare mai in seriale.

### Se qualcosa non va

| Sintomo | Cause probabili |
| --- | --- |
| Hotspot non visibile | Firmware non in modalità portale (controlla la seriale); telefono che filtra le reti a 2,4 GHz |
| La pagina non si apre da sola | Comportamento del telefono: apri `http://192.168.4.1` nel browser |
| Il telefono si stacca dall'hotspot "perché non ha internet" | Alcuni Android lo fanno: scegli "Rimani connesso" o simile, poi apri `http://192.168.4.1` |
| Il telefono si stacca dopo "Salva e collega" | Cambio di canale radio (§5.4.7 della specifica): ricollegati, la pagina riprende da sola; oppure leggi l'esito sul display |
| "Rete non trovata" con la rete giusta | Rete solo a 5 GHz (l'ESP32 usa solo i 2,4 GHz); segnale troppo debole; maiuscole nel nome |
| "Password errata" con la password giusta | Router in modalità solo WPA3 o con sicurezza non supportata; prova con la rete in WPA2 |
| Errore HTTPS con DNS riuscito | Filtro del router o rete con pagina di accesso (hotel, ospiti); bundle dei certificati del core |
| Il display mostra ancora le istruzioni dopo lo spegnimento | Bug (§6 della specifica): da segnalare con la seriale |
| Errori del display (timeout BUSY, refresh troppo breve) | Come nella v0.1: segui la lista di controllo stampata in seriale. Il portale e la prova continuano comunque |

## Modalità pulizia schermo

Un display e-ink conserva l'ultima immagine anche senza alimentazione. Se il pannello deve restare inutilizzato a lungo (in un cassetto, tra una prova e l'altra), è meglio lasciarlo **tutto bianco**: un'immagine tenuta ferma per mesi può lasciare una traccia leggera.

La modalità pulizia è un ambiente PlatformIO a parte, `lolin_d32_clear`. Accende la driver board, fa un refresh completo tutto bianco, la spegne e va in deep sleep. **Non accende il WiFi e non apre il portale.**

```bash
pio run -e lolin_d32_clear -t upload   # compila e carica la modalità pulizia
pio device monitor                     # facoltativo: per leggere la seriale
```

La seriale mostra, dopo le righe sulla scheda:

```
Modalita' pulizia schermo: il display verra' riportato a bianco
Display: schermata "Pulizia"
PWR: driver board accesa
...
Refresh completo: ~3300 ms
PWR: driver board spenta
Deep sleep: premi RESET per ripetere
```

Se il display non risponde compare invece "Refresh NON riuscito: timeout BUSY (durata N ms)"; se il refresh è troppo breve, "Refresh NON verificato: durata N ms, troppo breve (minimo atteso 1000 ms)". In entrambi i casi segue la lista di controlli.

Quando il display è bianco, **stacca l'USB e riponi il pannello**.

> **Attenzione: non ricaricare subito il firmware normale.** Dopo il caricamento la scheda si riavvia da sola e il firmware normale ridisegnerebbe le istruzioni del portale, annullando la pulizia. Ricarica `pio run -t upload` (ambiente `lolin_d32`, il predefinito) solo quando riprendi a usare il display. Le impostazioni salvate (rete e password dell'hotspot) restano: la modalità pulizia non le tocca.

`pio run` senza `-e` compila solo l'ambiente predefinito `lolin_d32`. Per compilarli entrambi: `pio run -e lolin_d32 -e lolin_d32_clear`.

## Limiti noti

- **Password della rete in chiaro nella flash** (limite accettato nel prototipo, §10 della specifica). Chi ha la scheda in mano può leggerla.
- Il collegamento alla rete di casa sposta l'hotspot sul canale del router: il telefono può staccarsi per un momento.

## Licenza

Copyright (C) 2026 Flavio Gambardella.

Questo firmware è software libero, distribuito sotto la **GNU General Public License, versione 3 o (a tua scelta) qualsiasi versione successiva** (GPL-3.0-or-later). Il testo integrale della GPL v3 è nel file [LICENSE](LICENSE).

Il motivo è che il firmware usa GxEPD2, distribuita sotto GPL-3.0. Adafruit GFX (BSD) e il core Arduino-ESP32 (LGPL-2.1 e Apache-2.0) sono compatibili.

La licenza copre il codice, **non** i nomi "Almanacco" e "La Bottega Gambardella" né il logo.

Le fonti consultate per scrivere il codice sono elencate in [PROVENANCE.md](PROVENANCE.md).
