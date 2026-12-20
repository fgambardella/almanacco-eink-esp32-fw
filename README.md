# Almanacco firmware

**Almanacco** è un calendario da parete su carta elettronica (e-ink) per la famiglia, basato su ESP32.

Questa è la versione **v0.3.1 "NTP nostro e risveglio dopo l'ora"**. A ogni accensione o reset la cornice:

1. apre un **hotspot WiFi protetto** (`Almanacco-XXXX`) e mostra sul display come collegarsi;
2. serve una **pagina di configurazione in italiano** (`http://192.168.4.1`), che di solito il telefono apre da solo;
3. riceve nome e password della rete di casa, li **prova** e li salva solo se sono giusti;
4. verifica la **connettività internet** in quattro passi misurati (associazione, indirizzo IP, DNS, HTTPS);
5. **sincronizza l'ora** con NTP (fuso italiano, ora legale compresa) e mostra l'esito con l'ora del prossimo aggiornamento;
6. entra nel **ciclo orario**: deep sleep, risveglio **poco dopo ogni ora piena** (30 s), prova di connettività, sincronizzazione dell'ora, schermata di prova, di nuovo deep sleep. Ai risvegli il portale **non** si apre: per riconfigurare la cornice si preme RESET.

Rispetto alla v0.3.0, la v0.3.1 usa un **client NTP scritto nel progetto** (richiesta subito, niente ritardo casuale), tenta l'NTP **solo se il DNS è riuscito**, e **corregge il sonno con la deriva stimata** del timer, così la cornice si sveglia dopo l'ora piena e non un minuto prima. A ogni risveglio la seriale riporta i tempi della connessione, il **ritardo sull'ora piena** e la **deriva del timer del deep sleep**, base per la stima dei consumi. Calendario, meteo, lettere accentate sul display e batteria arriveranno nelle versioni successive.

Specifiche: [v0.3.1](docs/specs/almanacco-spec-fw-v0.3.1-ntp-puntualita.md) (questa versione), [v0.3](docs/specs/almanacco-spec-fw-v0.3-ora-risveglio.md), [v0.2](docs/specs/almanacco-spec-fw-v0.2-wifi.md), [v0.1](docs/specs/almanacco-spec-fw-v0.1-hello-world.md).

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
- Tutti i pin e tutte le costanti (durate, timeout, indirizzo di prova, nome dell'hotspot, fuso, server NTP, costanti del ciclo) sono in [include/board_pins.h](include/board_pins.h).

### Orologio RTC: niente quarzo da 32,768 kHz

Verificato il 13/12/2026 sullo **schema elettrico ufficiale della LOLIN D32** (REV 1.0.0, 8/4/2018, `sch_d32_v1.0.0.pdf` dalla pagina del prodotto su wemos.cc): **la scheda non monta il quarzo da 32,768 kHz**. I pin IO32 e IO33, dove andrebbe collegato, arrivano direttamente al connettore JP1 (pin 6 e 7); infatti IO33 è il nostro pin PWR. Il core usa l'oscillatore RC interno da circa 150 kHz (`CONFIG_RTC_CLK_SRC_INT_RC`): durante il deep sleep il timer e l'ora interna contano con quell'oscillatore, calibrato all'avvio ma soggetto a una deriva che può arrivare a qualche percento. La v0.3 non cambia la sorgente dell'orologio: misura la deriva a ogni risveglio; dalla v0.3.1 il sonno si corregge con la deriva stimata (vedi "Ora e ciclo").

La driver board resta accesa **solo durante un refresh**: anche mentre l'hotspot aspetta per minuti, il pannello non è alimentato.

## Toolchain

Per compilare serve [PlatformIO](https://platformio.org/): l'estensione per VS Code oppure la riga di comando (`brew install platformio` su macOS).

Versioni fissate in [platformio.ini](platformio.ini), invariate rispetto alla v0.1:

| Componente | Versione | Motivo |
| --- | --- | --- |
| Piattaforma `platformio/espressif32` | 8.0.0 | È l'ultima versione stabile (non pre-release). È la prima versione ufficiale PlatformIO con il core Arduino-ESP32 3.x (3.3.12, basato su ESP-IDF 5.5). Le serie 6.x e 7.x restano sul core 2.0.17, che non riceve più aggiornamenti. |
| GxEPD2 | 1.6.9 | Contiene il driver `GxEPD2_750_T7` per il pannello V2. |
| Adafruit GFX Library | 1.13.0 | Fornisce testo e font usati da GxEPD2. |

WiFi, hotspot, DNS, server web, impostazioni, HTTPS e NTP usano **solo le librerie incluse nel core** Arduino-ESP32 (`WiFi`, `DNSServer`, `WebServer`, `Preferences`, `NetworkClientSecure`), senza librerie esterne. La v0.2 compila solo con la piattaforma 8.0.0: il ripiego 7.1.3 della v0.1 non è più utilizzabile, perché il core 2.0.17 non ha `NetworkClientSecure` né l'opzione DHCP del captive portal.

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

La tabella predefinita della LOLIN D32 aveva zone firmware da 1,25 MB, che il firmware v0.2 riempiva al 99,9%. Con `min_spiffs.csv` la v0.2 occupava 1 309 392 byte su 1 966 080 (66,6%); la v0.3 1 353 969 byte (68,9%); la v0.3.1 occupa **1 362 129 byte (69,3%)**: restano circa 590 KB. Gli 8 KB in più sono il client NTP del progetto (circa 5 KB) e le funzioni socket UDP di lwIP che usa (circa 3 KB); il client SNTP del core non viene più collegato. Si è scelta questa invece di `huge_app.csv` (3 MB, ma una zona sola e niente OTA) per tenere aperto l'aggiornamento della cornice senza cavo: Almanacco non avrà un server proprio, quindi gli aggiornamenti arriveranno dalle release su GitHub, via USB e in futuro scaricati dalla cornice stessa.

**Cambiando tabella delle partizioni bisogna cancellare la flash** prima di caricare il firmware (`pio run -t erase`, poi `pio run -t upload`): le impostazioni salvate si perdono e la password dell'hotspot viene rigenerata.

**Porta seriale non visibile?** La D32 comunica con il computer tramite un convertitore USB-seriale. Leggi la sigla sul chip vicino al connettore USB: se è un CH340, installa il driver WCH. Le versioni recenti di macOS di solito lo includono già. Prova anche un altro cavo, perché alcuni cavi trasportano solo la ricarica e non i dati.

## Compilare, caricare, monitor seriale

Tre ambienti PlatformIO, stesso codice:

| Ambiente | Uso |
| --- | --- |
| `lolin_d32` (predefinito) | Firmware normale, ciclo di 60 minuti |
| `lolin_d32_fast` | Prova rapida al banco: ciclo di 2 minuti, risveglio 2 s dopo i minuti pari, verifiche automatiche all'avvio dal portale |
| `lolin_d32_clear` | Modalità pulizia schermo |

```bash
pio run                                              # compila solo lolin_d32
pio run -e lolin_d32 -e lolin_d32_fast -e lolin_d32_clear   # compila tutti e tre
pio run -e lolin_d32_fast -t upload                  # carica la prova rapida
pio device monitor --filter time --filter log2file   # monitor con orario e registro su file (Ctrl+C per uscire)
pio run -e lolin_d32_fast -t erase                   # cancella TUTTA la flash, impostazioni comprese
```

Il filtro `time` mette l'orario del computer davanti a ogni riga, `log2file` salva tutto in un file `logs/device-monitor-AAMMGG-HHMMSS.log` nella cartella del progetto (escluso da git): serve per copiare le righe nel registro del collaudo.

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
- Allo spegnimento: con una rete salvata la cornice fa la prova di connettività, sincronizza l'ora ed entra nel ciclo; senza rete salvata mostra "Configurazione non completata" e dorme senza risvegli.
- La seriale ricorda ogni 30 s tra quanto si spegne l'hotspot e perché: `(senza attivita')` oppure, negli ultimi minuti prima dei 15, `(tetto massimo)`.

### Prova di connettività

| Passo | Cosa verifica | Timeout |
| --- | --- | --- |
| 1. Associazione | Collegamento alla rete WiFi | 20 s (insieme al passo 2) |
| 2. Indirizzo IP | Indirizzo dal router (DHCP) | |
| 3. DNS | Risoluzione di `www.google.com` | 5 s |
| 4. HTTPS | `GET https://www.google.com/generate_204`, con verifica del certificato, risposta attesa 204 | 10 s |

Le credenziali si salvano solo se riescono i passi 1 e 2. Se fallisce il passo 3 o 4 vengono salvate comunque (nome e password erano giusti) e la pagina spiega che il problema è del router o della linea. Dopo un esito riuscito la pagina lo mostra per 10 s, poi l'hotspot si spegne.

## Ora e ciclo

### Scelta del percorso all'avvio

| Avvio | Percorso |
| --- | --- |
| Risveglio dal **timer** del deep sleep, memoria RTC valida | Ciclo: niente portale |
| Accensione, tasto RESET, caricamento del firmware, oppure timer con memoria RTC non valida | Portale |

La seriale stampa all'avvio `Causa dell'avvio`, `Causa del risveglio` e `Memoria RTC: valida / non valida`.

### Ora e NTP

- **Fuso**: `CET-1CEST,M3.5.0,M10.5.0/3` (UTC+1, ora legale UTC+2 dall'ultima domenica di marzo all'ultima di ottobre). Il primo cambio reale sarà il 28 marzo 2027: fino ad allora è verificato con istanti fissi (verifiche automatiche).
- **Client NTP del progetto** (`src/ntp_client.cpp`), scritto dalle RFC 4330 e 5905 con i socket UDP di lwIP inclusi nel core: nessuna libreria esterna e nessun uso del client SNTP del core, che prima della prima richiesta aspettava un ritardo casuale fino a 5 s.
- **Server**: `it.pool.ntp.org`, riserva `time.google.com`. Una sola richiesta per server, inviata subito: nome, richiesta SNTPv4 di 48 byte alla porta 123, attesa della risposta per al massimo **2 s**. Il server di riserva si interroga una volta sola, se il nome del principale non si risolve o la risposta non arriva o non è valida. **Tetto complessivo 5 s.** I server NTP proposti dal router (DHCP) non si usano.
- **Risposta valida** solo se: arriva dal server interrogato e dalla porta 123, è lunga almeno 48 byte, è in modalità server con versione 3 o 4, non dice "orologio non sincronizzato", ha strato tra 1 e 15, il timestamp di origine coincide con quello inviato e il timestamp di trasmissione non è zero. Lo strato 0 è un "kiss-o'-death": la seriale ne stampa il codice (`RATE`, `DENY`...).
- **Ora**: timestamp di trasmissione del server più metà dell'andata e ritorno misurata con il timer monotono `esp_timer`, impostata con `settimeofday()`. Precisione di qualche centesimo di secondo. La conversione segue la regola delle ere della RFC: resta giusta anche dopo il 7 febbraio 2036.
- **NTP solo se il DNS è riuscito** (passo 3 della prova di connettività), anche se poi è fallito l'HTTPS. Se il DNS è fallito la seriale stampa `NTP non tentato (DNS fallito)` e la cornice tiene l'ora interna.
- **Sincronizzazione riuscita** solo se in quella veglia arriva una risposta NTP valida.

### Calcolo del prossimo risveglio

| Costante | Ciclo normale | Prova rapida (`lolin_d32_fast`) |
| --- | --- | --- |
| Intervallo, allineato ai multipli | 60 min (ore piene) | 2 min (minuti pari) |
| Tolleranza prima di un multiplo | 5 min | 10 s |
| Sonno minimo | 60 s | 20 s |
| Sonno se l'ora non è mai stata sincronizzata | 60 min | 2 min |
| **Margine dopo il multiplo** | **30 s** | **2 s** |

- Ogni veglia ha un'**ora piena di riferimento**: quella per cui era programmato il risveglio. Si salva in memoria RTC; dalla v0.4 darà la data per cui chiedere gli eventi.
- L'ora piena si calcola con le regole della v0.3: una veglia fino alla tolleranza **prima** di un multiplo vale come aggiornamento di quel multiplo (alle 06:57:30 il prossimo riferimento sono le 08:00); sotto il sonno minimo si salta al multiplo successivo.
- Il risveglio si programma all'ora piena **più il margine**: dopo l'aggiornamento delle 07:00 il prossimo risveglio è alle 08:00:30.
- L'allineamento usa le ore piene UTC, che per il fuso italiano coincidono con quelle locali: nei giorni del cambio d'ora il sonno dura quanto serve ad arrivare alla prossima ora piena reale (01:30 CET → 03:00:30 CEST).
- Se la sincronizzazione fallisce ma l'ora è già stata sincronizzata, l'allineamento usa l'**ora reale stimata**: l'ora interna meno l'anticipo accumulato secondo la deriva stimata.

### Deriva stimata e correzione del sonno

- Il timer del deep sleep e l'ora interna contano con lo stesso oscillatore interno, che corre avanti di circa l'1,3 %: senza correzione la cornice si sveglierebbe da 30 a 70 s prima dell'ora piena.
- **Deriva stimata** in memoria RTC, all'inizio 0 (nessuna correzione). A ogni sincronizzazione riuscita la deriva misurata la aggiorna con una media mobile: `stima = stima + 0,3 × (misura − stima)`; la prima misura sostituisce lo 0. Una misura oltre ±5 % è anomala: non aggiorna la stima.
- **Durata programmata** = durata reale voluta × (1 + deriva stimata): per 3599 s reali con +1,3 % si programmano 3645,8 s.
- **Ora reale stimata**: a ogni risveglio la cornice stima l'ora reale (inizio del sonno + durata misurata dall'ora interna divisa per 1 + deriva stimata). Serve a pianificare il sonno successivo se l'NTP fallisce. Non può accorgersi di un risveglio in anticipo: timer e ora interna contano con lo stesso oscillatore, quindi la stima coincide sempre con l'istante pianificato.
- **Controllo dopo l'NTP**: se con l'ora vera la cornice è ancora prima dell'ora piena di riferimento, non aggiorna (`Ora vera ...: in anticipo di N s sull'ora piena delle HH:MM, breve sonno senza aggiornamento`), dorme fino all'ora piena più il margine con la deriva appena aggiornata e al risveglio ripete il ciclo completo; al massimo due volte di seguito, poi `anticipo non corretto` e si prosegue. Succede quasi solo al primo risveglio dopo il portale o un RESET nel ciclo orario; nella prova rapida non si presenta.
- La deriva stimata si azzera con la memoria RTC (RESET, accensione, caricamento del firmware).

### A ogni risveglio

1. Ora reale stimata.
2. Prova di connettività completa (i quattro passi della v0.2, HTTPS compreso).
3. NTP se il DNS è riuscito, anche se l'HTTPS è fallito.
4. WiFi spento **prima** del refresh del display.
5. Ritardo sull'ora piena, deriva misurata e deriva stimata, se l'ora è arrivata.
6. Controllo dopo l'NTP: se è ancora prima dell'ora piena, breve sonno senza aggiornamento (fine della veglia).
7. Schermata "Prova del ciclo orario": ora e data dell'ultimo aggiornamento **riuscito** (l'ora vera della sincronizzazione, senza arrotondamenti), risvegli e falliti, esito e durata dell'ultima connessione, eventuale `Ultimo tentativo HH:MM: errore (<passo>)`, `Deriva stimata`, `Risvegli anticipati` (corretti con un breve sonno), prossimo aggiornamento.
8. Deep sleep fino all'ora piena successiva più il margine, con la durata corretta; PWR bloccato basso.

In caso di errore non si riprova nella stessa veglia: la cornice tiene l'ora interna e dorme fino al prossimo aggiornamento.

### Misure in seriale

- **NTP**: una riga per tentativo e una finale, per esempio `NTP: it.pool.ntp.org -> 193.204.114.233, strato 2, andata e ritorno 48 ms` e `NTP: OK, 112 ms, ora locale 14/12/2026 10:24:30 CET`. In caso di errore il motivo: `nome non risolto`, `nessuna risposta entro 2000 ms`, `risposta scartata (<motivo>)`, `kiss-o'-death <codice>`.
- **Deriva**: scarto tra ora interna e ora NTP (positivo se l'ora interna era avanti), diviso per i secondi di sonno programmati dall'ultima sincronizzazione riuscita, come nella v0.3. Esempio: `Deriva: ora interna avanti di 1,4 s su 112 s di sonno (+1,25 %)`, seguito da `Deriva stimata: +1,27 % (era +1,28 %, misura +1,25 %)`.
- **Puntualità e ritardo sull'ora**: istante reale del risveglio (ora NTP meno il tempo dall'avvio del chip) confrontato con quello previsto e con l'ora piena di riferimento: `Ritardo sull'ora piena delle 10:24: +1,8 s`. Può essere negativo senza danni: conta che la cornice cominci a lavorare dopo l'ora piena, cosa che verifica il controllo dopo l'NTP.
- **Riga riassuntiva**: `Risveglio 12 (falliti 1, anticipati 2): NTP OK 112 ms, radio accesa 4,6 s, ritardo sull'ora +1,8 s, deriva stimata +1,27 %; prossimo alle 10:26:02 (sonno 119,5 s programmati)`; in caso di errore inizia con `esito errore (<passo>)`. Il sonno indicato è calcolato prima del refresh; la riga `Deep sleep per ... s reali, ... s programmati` riporta quello effettivo.
- **Statistiche** (numero di misure, minimo, media, massimo) per i quattro passi, NTP, radio accesa, deriva e ritardo sull'ora, più anticipi corretti con un breve sonno, anticipi non corretti e deriva stimata, tenute in memoria RTC: blocco completo ogni 6 risvegli. Si azzerano con RESET.

## Procedura di prova al banco

La procedura della v0.3.1 è nel §10 della [specifica](docs/specs/almanacco-spec-fw-v0.3.1-ntp-puntualita.md), solo con l'ambiente `lolin_d32_fast`. In breve:

1. Cablaggio invariato; batteria scollegata; D32 via USB.
2. Caricamento **senza erase** (la rete salvata resta): `pio run -e lolin_d32_fast -t upload`.
3. `pio device monitor --filter time --filter log2file`.
4. Premi RESET con il monitor aperto (verifiche automatiche nel registro), lascia scadere il portale, poi esegui i casi del §9 della specifica nell'ordine 1, 4, 2, 3, 5, 6, 7, 8, 9. Il caso 4 ora controlla che **non** compaia nessun breve sonno (specifica rivista il 20/12/2026, §5.4).

Il 20/12/2026 è stato eseguito un **collaudo minimo**, con le sole funzioni nuove della v0.3.1: casi 1, 2, 3, 4, 8 e 9 OK, caso 7 OK in forma ridotta. I casi 5, 6 e 7 completo sono rinviati al collaudo finale prima della 1.0. Esiti e misure sono nel §12 della specifica.

Seriale attesa all'avvio dal portale con `lolin_d32_fast` (estratto):

```
Almanacco firmware v0.3.1 ora-risveglio
...
Causa dell'avvio: accensione o tasto RESET (codice 1)
Causa del risveglio: nessuna (non da deep sleep) (codice 0)
Memoria RTC: non valida (stato azzerato)
Verifiche automatiche (par. 7 della specifica v0.3.1)
Verifica ora legale: UTC 1806195599 -> 28/03/2027 01:59:59 CET, atteso 28/03/2027 01:59:59 CET: OK
...
Verifiche: 44 OK, 0 ERRORE
...
NTP: it.pool.ntp.org -> 193.204.114.233, strato 2, andata e ritorno 48 ms
NTP: OK, 61 ms, ora locale 14/12/2026 10:01:17 CET
WiFi spento
Ingresso nel ciclo: Prossimo aggiornamento: 10:04
Display: schermata "Esito"
...
Deep sleep per 161,4 s reali, 161,4 s programmati: risveglio dal timer alle 10:04:02
```

A ogni risveglio:

```
Causa del risveglio: timer del deep sleep (codice 4)
Memoria RTC: valida
Risveglio 1 dal timer: ora interna 10:04:04,4; risveglio alle 10:04:02,1 (ora reale stimata), previsto alle 10:04:02,0 per le 10:04 (addormentata alle 10:01:20,6)
Prova di connettivita' sulla rete: <nome>
...
NTP: it.pool.ntp.org -> 193.204.114.233, strato 2, andata e ritorno 45 ms
NTP: OK, 58 ms, ora locale 14/12/2026 10:04:09 CET
WiFi spento
Puntualita': risveglio alle 10:04:00,2 (ora NTP, circa), previsto alle 10:04:02,0: 1,8 s in anticipo
Ritardo sull'ora piena delle 10:04: +0,2 s
Deriva: ora interna avanti di 1,9 s su 161 s di sonno (+1,19 %)
Deriva stimata: +1,19 % (prima misura)
Risveglio 1 (falliti 0, anticipati 0): NTP OK 58 ms, radio accesa 4,6 s, ritardo sull'ora +0,2 s, deriva stimata +1,19 %; prossimo alle 10:06:02 (sonno 114,7 s programmati)
Display: schermata "Prova del ciclo orario"
...
Deep sleep per 111,4 s reali, 112,7 s programmati: risveglio dal timer alle 10:06:02
```

I numeri sono di esempio.

## Procedura di prova al banco della v0.2

1. Cablaggio invariato rispetto al collaudo della v0.1; batteria **scollegata**; D32 collegata via USB dati.
2. Per partire da zero (obbligatorio la prima volta, perché la v0.2 cambia la tabella delle partizioni): `pio run -t erase`, poi `pio run -t upload` e `pio device monitor`.
3. Annota dal display nome e password dell'hotspot. Collega il telefono all'hotspot.
4. Esegui i casi del §8 della specifica **in quest'ordine**: 3 (password errata), 4 (rete inesistente), 6 (internet assente), 5 (dati giusti), 7, 9, 8 (dopo un nuovo erase). Dopo ogni caso che finisce in deep sleep, premi RESET per ripartire.
5. Per ogni caso copia dalla seriale la riga `Connettivita': ...` e annotala nel registro del collaudo (§11 della specifica).
6. A fine sessione, se il display resta inutilizzato a lungo: `pio run -e lolin_d32_clear -t upload`.

Seriale attesa dopo un erase (esempio, v0.2):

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
Hotspot: si spegne tra 298 s (senza attivita')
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
Deep sleep senza risveglio: premi RESET per ripartire
```

Se il display non risponde compare invece "Refresh NON riuscito: timeout BUSY (durata N ms)"; se il refresh è troppo breve, "Refresh NON verificato: durata N ms, troppo breve (minimo atteso 1000 ms)". In entrambi i casi segue la lista di controlli.

Quando il display è bianco, **stacca l'USB e riponi il pannello**.

> **Attenzione: non ricaricare subito il firmware normale.** Dopo il caricamento la scheda si riavvia da sola e il firmware normale ridisegnerebbe le istruzioni del portale, annullando la pulizia. Ricarica `pio run -t upload` (ambiente `lolin_d32`, il predefinito) solo quando riprendi a usare il display. Le impostazioni salvate (rete e password dell'hotspot) restano: la modalità pulizia non le tocca.

`pio run` senza `-e` compila solo l'ambiente predefinito `lolin_d32`. Per compilarli entrambi: `pio run -e lolin_d32 -e lolin_d32_clear`.

## Limiti noti

- **Password della rete in chiaro nella flash** (limite accettato nel prototipo, §10 della specifica). Chi ha la scheda in mano può leggerla.
- Il collegamento alla rete di casa sposta l'hotspot sul canale del router: il telefono può staccarsi per un momento.
- **Ciclo reale a 60 minuti non collaudato**: solo la prova rapida a 2 minuti; la logica oraria è coperta dalle verifiche automatiche. Da osservare nel rodaggio a batteria: ritardo sull'ora intorno ai 30 s, deriva stimata stabile, nessun `anticipo non corretto`, breve sonno dopo l'NTP al primo risveglio dopo il portale se l'anticipo supera i 38 s circa.
- **Errori di rete non collaudati con la v0.3.1**: internet assente, router spento e RESET a ciclo avviato (casi 5, 6 e 7 completo del §9 della specifica) sono rinviati al collaudo finale prima della 1.0.
- **Server NTP del prodotto**: il NTP Pool chiede a chi distribuisce dispositivi di usare una propria "vendor zone" invece di `pool.ntp.org`. Non riguarda il prototipo; da considerare prima di vendere cornici.
- **Nessuna pausa notturna**: la cornice si aggiorna 24 ore su 24 (decisione rinviata al blocco batteria).
- **Statistiche perse con RESET**: stanno nella memoria RTC, che si azzera; il registro completo è nel file del monitor seriale.
- **Attesa di 2 s della seriale anche ai risvegli dal timer**, per dare al monitor il tempo di riagganciarsi al banco: con la batteria andrà ripensata.

## Licenza

Copyright (C) 2026 Flavio Gambardella.

Questo firmware è software libero, distribuito sotto la **GNU General Public License, versione 3 o (a tua scelta) qualsiasi versione successiva** (GPL-3.0-or-later). Il testo integrale della GPL v3 è nel file [LICENSE](LICENSE).

Il motivo è che il firmware usa GxEPD2, distribuita sotto GPL-3.0. Adafruit GFX (BSD) e il core Arduino-ESP32 (LGPL-2.1 e Apache-2.0) sono compatibili.

La licenza copre il codice, **non** i nomi "Almanacco" e "La Bottega Gambardella" né il logo.

Le fonti consultate per scrivere il codice sono elencate in [PROVENANCE.md](PROVENANCE.md).
