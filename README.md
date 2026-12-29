# Almanacco firmware

**Almanacco** è un calendario da parete su carta elettronica (e-ink) per la famiglia, basato su ESP32.

Questa è la versione **v0.6.0 "Schermata della giornata"**. A ogni accensione o reset la cornice:

1. apre un **hotspot WiFi protetto** (`Almanacco-XXXX`) e mostra sul display come collegarsi;
2. serve una **pagina di configurazione in italiano** (`http://192.168.4.1`), che di solito il telefono apre da solo;
3. riceve nome e password della rete di casa, li **prova** e li salva solo se sono giusti;
4. verifica il collegamento (associazione, indirizzo IP, DNS) e poi chiede gli **eventi di oggi** al calendario Google, se è collegato; altrimenti fa la prova HTTPS;
5. **sincronizza l'ora** con NTP (fuso italiano, ora legale compresa) e, se rete e calendario funzionano, mostra **subito la giornata**; altrimenti l'esito con l'ora del prossimo aggiornamento;
6. entra nel **ciclo orario**: deep sleep, risveglio **poco dopo ogni ora piena** (30 s), collegamento alla rete, sincronizzazione dell'ora, richiesta degli eventi, meteo ogni 3 ore, schermata della giornata, di nuovo deep sleep. Ai risvegli il portale **non** si apre: per riconfigurare la cornice si preme RESET.

La v0.6 aggiunge la **schermata della giornata** (data, meteo, eventi, evento in corso o prossimo in evidenza) con le lettere accentate, dentro la zona lasciata libera dal passe-partout. Dopo un errore di rete restano visibili gli **ultimi eventi ricevuti**. Il meteo viene da Open-Meteo, per il comune scelto nella pagina (vedi "Meteo"). Il firmware legge il calendario tramite uno **script Google** nell'account di chi usa la cornice: la guida per prepararlo è in [google-script/README.md](google-script/README.md). Il collegamento si fa incollando un **codice unico** nella pagina della cornice. L'alimentazione a batteria arriverà nelle versioni successive.

Specifiche: [v0.6](docs/specs/almanacco-spec-fw-v0.6-giornata.md) (questa versione), con il [centramento del display](docs/specs/almanacco-spec-fw-v0.6-centramento.md), [v0.5](docs/specs/almanacco-spec-fw-v0.5-meteo.md), [v0.4](docs/specs/almanacco-spec-fw-v0.4-eventi.md), [v0.3.1](docs/specs/almanacco-spec-fw-v0.3.1-ntp-puntualita.md), [v0.3](docs/specs/almanacco-spec-fw-v0.3-ora-risveglio.md), [v0.2](docs/specs/almanacco-spec-fw-v0.2-wifi.md), [v0.1](docs/specs/almanacco-spec-fw-v0.1-hello-world.md).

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

Versioni fissate in [platformio.ini](platformio.ini); rispetto alla v0.1 si aggiunge solo ArduinoJson, nessuna novità nella v0.5:

| Componente | Versione | Motivo |
| --- | --- | --- |
| Piattaforma `platformio/espressif32` | 8.0.0 | È l'ultima versione stabile (non pre-release). È la prima versione ufficiale PlatformIO con il core Arduino-ESP32 3.x (3.3.12, basato su ESP-IDF 5.5). Le serie 6.x e 7.x restano sul core 2.0.17, che non riceve più aggiornamenti. |
| GxEPD2 | 1.6.9 | Contiene il driver `GxEPD2_750_T7` per il pannello V2. |
| Adafruit GFX Library | 1.13.0 | Fornisce testo e font usati da GxEPD2. |
| ArduinoJson | 7.4.3 | Interpreta le risposte dello script e di Open-Meteo (licenza MIT). Ultima stabile; contiene la correzione di sicurezza del 2 marzo 2026. |

WiFi, hotspot, DNS, server web, impostazioni, HTTPS e NTP usano **solo le librerie incluse nel core** Arduino-ESP32 (`WiFi`, `DNSServer`, `WebServer`, `Preferences`, `NetworkClientSecure`), senza librerie esterne; ArduinoJson serve solo a leggere le risposte in JSON. Il progetto compila solo con la piattaforma 8.0.0: il ripiego 7.1.3 della v0.1 non è più utilizzabile, perché il core 2.0.17 non ha `NetworkClientSecure` né l'opzione DHCP del captive portal.

### Certificati HTTPS

Ogni connessione HTTPS (eventi, meteo, ricerca della località e prova senza calendario) verifica il certificato del server con il **bundle di certificati radice incluso nel core** (ESP-IDF `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE`, elenco completo di Mozilla, attivato da `useBuiltinCACertBundle()`). Non c'è nessun certificato scritto nel codice, quindi nessuna scadenza da seguire qui: il bundle si aggiorna insieme alla piattaforma. La verifica del certificato non viene mai disattivata.

### Spazio in flash e tabella delle partizioni

La flash da 4 MB è divisa in zone dalla **tabella delle partizioni**. Dalla v0.2 il progetto usa `min_spiffs.csv`, inclusa nel core (riga `board_build.partitions` in `platformio.ini`):

| Zona | Dimensione | A cosa serve |
| --- | --- | --- |
| `nvs` | 20 KB | Impostazioni (rete, password dell'hotspot) |
| `otadata` | 8 KB | Quale delle due zone firmware avviare |
| `app0`, `app1` | 1,875 MB ciascuna | Firmware: una zona in uso, l'altra per un futuro aggiornamento via WiFi (OTA) |
| `spiffs` | 128 KB | File system, oggi non usato |
| `coredump` | 64 KB | Diagnostica dopo un crash |

La tabella predefinita della LOLIN D32 aveva zone firmware da 1,25 MB, che il firmware v0.2 riempiva al 99,9%. Con `min_spiffs.csv` la v0.2 occupava 1 309 392 byte su 1 966 080 (66,6%); la v0.3 1 353 969 byte (68,9%); la v0.3.1 1 362 129 byte (69,3%); la v0.4 1 437 257 byte (73,1%); la v0.5 1 533 901 byte (78,0%); la v0.6 occupa **1 593 633 byte (81,1%)**, di cui 47 KB di font e icone: restano circa 360 KB. L'ambiente rapido, con le verifiche automatiche, arriva all'85,1%. Si è scelta questa invece di `huge_app.csv` (3 MB, ma una zona sola e niente OTA) per tenere aperto l'aggiornamento della cornice senza cavo: Almanacco non avrà un server proprio, quindi gli aggiornamenti arriveranno dalle release su GitHub, via USB e in futuro scaricati dalla cornice stessa.

**Cambiando tabella delle partizioni bisogna cancellare la flash** prima di caricare il firmware (`pio run -t erase`, poi `pio run -t upload`): le impostazioni salvate si perdono e la password dell'hotspot viene rigenerata.

**Porta seriale non visibile?** La D32 comunica con il computer tramite un convertitore USB-seriale. Leggi la sigla sul chip vicino al connettore USB: se è un CH340, installa il driver WCH. Le versioni recenti di macOS di solito lo includono già. Prova anche un altro cavo, perché alcuni cavi trasportano solo la ricarica e non i dati.

## Compilare, caricare, monitor seriale

Cinque ambienti PlatformIO, stesso codice:

| Ambiente | Uso |
| --- | --- |
| `lolin_d32` (predefinito) | Firmware normale, ciclo di 60 minuti |
| `lolin_d32_fast` | Prova rapida al banco: ciclo di 2 minuti, risveglio 2 s dopo i minuti pari, verifiche automatiche all'avvio dal portale |
| `lolin_d32_clear` | Modalità pulizia schermo |
| `lolin_d32_center` | Modalità centramento del display |
| `lolin_d32_demo` | Dimostrazione: otto scene della giornata con dati finti |

```bash
pio run                                              # compila solo lolin_d32
pio run -e lolin_d32 -e lolin_d32_fast -e lolin_d32_clear -e lolin_d32_center -e lolin_d32_demo   # compila tutti
pio run -e lolin_d32_fast -t upload                  # carica la prova rapida
pio device monitor --filter time --filter log2file   # monitor con orario e registro su file (Ctrl+C per uscire)
pio run -e lolin_d32_fast -t erase                   # cancella TUTTA la flash, impostazioni comprese
```

Il filtro `time` mette l'orario del computer davanti a ogni riga, `log2file` salva tutto in un file `logs/device-monitor-AAMMGG-HHMMSS.log` nella cartella del progetto (escluso da git): serve per copiare le righe nel registro del collaudo.

Non alzare il livello di log del core a 5 (`CORE_DEBUG_LEVEL=5`, "verbose"): la libreria WebServer stamperebbe in seriale il corpo delle richieste, cioè anche la password della rete di casa e il codice del calendario. Il codice rifiuta di compilare in quel caso.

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
| 4a. Eventi, se il calendario è collegato | Richiesta degli eventi di oggi (vedi "Calendario") | 20 s |
| 4b. HTTPS, se non è collegato | `GET https://www.google.com/generate_204`, con verifica del certificato, risposta attesa 204 | 10 s |

Le credenziali si salvano solo se riescono i passi 1 e 2. Se fallisce il passo 3 o 4 vengono salvate comunque (nome e password erano giusti) e la pagina spiega che il problema è del router o della linea. Dopo un esito riuscito la pagina lo mostra per 10 s, poi l'hotspot si spegne.

## Calendario

### Codice unico

`<URL dello script che finisce con /exec>#<chiave>`, stampato dalla funzione `configura` dello script. Si incolla nella sezione "Calendario" della pagina. È facoltativo; lasciando vuoto il campo il collegamento salvato resta com'è, e per cambiare solo il codice basta lasciare vuoto anche il nome della rete. La pagina sa solo se il calendario è collegato: codice, URL e chiave salvati non le arrivano mai.

La cornice controlla il formato prima di provare la rete, poi prova il codice con una vera richiesta:

| Esito della prova | Il codice si salva? | Hotspot |
| --- | --- | --- |
| Riuscita | Sì | Si spegne dopo 10 s |
| Rete, tempo scaduto, HTTP 429 o 5xx, errore interno dello script | Sì, con avviso | Si spegne dopo 10 s |
| Chiave errata, accesso negato, HTTP 404, risposta non valida | No, resta quello precedente | **Resta aperto** per correggerlo, entro i soliti limiti |

Lo stesso vale per lo spegnimento quando si prova il codice **già salvato** (campo lasciato vuoto): se Google lo rifiuta l'hotspot resta aperto, se il problema è passeggero si spegne dopo 10 s. Il codice salvato non si cancella.

### Richiesta

1. `POST` a `script.google.com`, con la chiave nel corpo e mai nell'indirizzo.
2. Google risponde con un reindirizzamento, seguito a mano **una volta sola** e solo verso `https://script.googleusercontent.com`, senza la chiave. La prima connessione si chiude prima di aprire la seconda.
3. Tempo massimo complessivo 20 s, corpo massimo 16 KB, nessun nuovo tentativo.
4. Ogni campo si controlla: un solo evento malformato rende non valida tutta la risposta.

La data chiesta è quella dell'**ora piena di riferimento**, non quella dell'orologio. Errori possibili: `connessione`, `tempo scaduto`, `accesso negato`, `chiave errata`, `HTTP <codice>`, `risposta non valida`, `data diversa`, `errore dello script`.

### Sul display

- **Al massimo 7 eventi**, se ci stanno; altrimenti fino a 6 e `e altri N impegni`. Quelli già finiti all'ora piena di riferimento non si mostrano; in seriale compaiono tutti, con `(concluso)`.
- Il primo evento con orario non ancora finito, cioè quello in corso o il prossimo, è su una **fascia nera**.
- I titoli stanno su due righe al massimo. I font hanno 202 caratteri: ASCII, lettere accentate dell'Europa occidentale e virgolette tipografiche. Le altre lettere latine perdono l'accento (`Jovanović` → `Jovanovic`), le emoji si omettono, il resto diventa `?`. In seriale i titoli restano in UTF-8.
- L'ultima risposta valida si conserva in **memoria RTC** (fino a 20 eventi, titoli di 60 caratteri) e la schermata si disegna sempre da lì. **Dopo un errore gli eventi restano**, e in fondo si legge `Non aggiornato dalle HH:MM`. La lista vale solo per il suo giorno: a mezzanotte, senza rete, diventa `Eventi non disponibili`.
- Se Google rifiuta il codice compare `Codice del calendario rifiutato: premi RESET`.

Con il calendario collegato, "Aggiornato alle" e il contatore dei falliti riguardano gli **eventi**; senza calendario, la sincronizzazione dell'ora come nella v0.3.

## Meteo

Il meteo è **un'indicazione di massima** e una funzione secondaria: se manca o è lento, tutto il resto funziona lo stesso.

### Località

Si scrive il comune nella sezione "Meteo" della pagina. Dopo la prova di WiFi e calendario la cornice lo cerca con Open-Meteo, solo in Italia, e la pagina mostra un elenco: **niente si salva senza una scelta**, nemmeno con un solo risultato.

- Se il nome non si trova, una seconda ricerca con le prime 4 lettere propone i 5 nomi più simili ("Forse cercavi").
- "Cerca di nuovo" non ripete la prova del WiFi; "Salta" lascia la località di prima. Finché non si sceglie l'hotspot resta aperto, entro i soliti limiti.
- Dopo la scelta la cornice prova il meteo. La località si salva anche se la prova fallisce.
- La pagina chiede solo il nome: Open-Meteo accetta anche i CAP, ma il 28/12/2026 ne riconosceva 3 su 21 provati. Chi ne scrive uno conosciuto lo trova comunque.
- Si salvano il nome e le coordinate arrotondate a circa 1 km. Le coordinate non compaiono in seriale né nella pagina; vanno solo a Open-Meteo.

### Scaricamento

- `GET` a `api.open-meteo.com`, dopo gli eventi e mai con due connessioni sicure insieme. Tempo massimo 6 s, corpo massimo 16 KB, nessun reindirizzamento e nessun nuovo tentativo.
- Alle ore 00, 03, 06... (nella prova rapida ogni 3 aggiornamenti), e in più se l'ultimo scaricamento è fallito, se non ci sono dati utilizzabili o se la località è cambiata. Uno scaricamento previsto ma impossibile perché manca la rete vale come fallito: si riprova all'aggiornamento successivo.
- I valori orari di oggi e domani restano in memoria RTC (200 byte) e si usano per meno di 24 ore, anche quando la rete manca.
- Errori: `connessione`, `tempo scaduto`, `quota esaurita`, `HTTP <codice>`, `risposta non valida`. Una risposta non valida non sostituisce i dati in memoria.
- Il meteo non influisce su "Aggiornato alle", falliti, sonno e deriva.

### Sul display

Condizioni peggiori **da adesso a mezzanotte** (cielo e pioggia, neve, nebbia) con l'ora, minima e massima del giorno, probabilità massima di pioggia e un'icona, quella della condizione più importante. Soglie della nebbia e altre costanti sono in [include/board_pins.h](include/board_pins.h).

### Attribuzione e limiti d'uso

- Dati meteo di [Open-Meteo.com](https://open-meteo.com/), con licenza [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). La cornice li elabora: condizioni peggiori delle ore rimanenti, fasce di visibilità, temperature arrotondate.
- Località dal database [GeoNames](https://www.geonames.org/), tramite Open-Meteo, con licenza CC BY.
- L'API gratuita di Open-Meteo vale **solo per uso non commerciale**: un prodotto in vendita richiede un altro accordo.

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
- **NTP solo se il DNS è riuscito** (passo 3 della prova di connettività). Se il DNS è fallito la seriale stampa `NTP non tentato (DNS fallito)` e la cornice tiene l'ora interna.
- **Sincronizzazione riuscita** solo se in quella veglia arriva una risposta NTP valida.

### Calcolo del prossimo risveglio

| Costante | Ciclo normale | Prova rapida (`lolin_d32_fast`) |
| --- | --- | --- |
| Intervallo, allineato ai multipli | 60 min (ore piene) | 2 min (minuti pari) |
| Tolleranza prima di un multiplo | 5 min | 10 s |
| Sonno minimo | 60 s | 20 s |
| Sonno se l'ora non è mai stata sincronizzata | 60 min | 2 min |
| **Margine dopo il multiplo** | **30 s** | **2 s** |

- Ogni veglia ha un'**ora piena di riferimento**: quella per cui era programmato il risveglio. Si salva in memoria RTC e dà la data per cui chiedere gli eventi.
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
2. Associazione, indirizzo IP e DNS. La prova `generate_204` non si fa più nel ciclo.
3. NTP se il DNS è riuscito.
4. Controllo dopo l'NTP: se è ancora prima dell'ora piena, radio spenta subito e breve sonno, senza eventi né refresh.
5. Richiesta degli eventi, se il calendario è collegato e il DNS è riuscito, anche se l'NTP è fallito.
6. Meteo, se è il momento di scaricarlo.
7. WiFi spento **prima** del refresh del display.
8. Calcolo del meteo; ritardo sull'ora piena, deriva misurata e deriva stimata, se l'ora è arrivata.
9. Schermata della giornata, dalla lista in memoria RTC. Risvegli, radio, deriva, motivo di un errore e prossimo aggiornamento restano solo in seriale.
10. Deep sleep fino all'ora piena successiva più il margine, con la durata corretta; PWR bloccato basso.

In caso di errore non si riprova nella stessa veglia: la cornice tiene l'ora interna e dorme fino al prossimo aggiornamento.

### Misure in seriale

- **NTP**: una riga per tentativo e una finale, per esempio `NTP: it.pool.ntp.org -> 193.204.114.233, strato 2, andata e ritorno 48 ms` e `NTP: OK, 112 ms, ora locale 14/12/2026 10:24:30 CET`. In caso di errore il motivo: `nome non risolto`, `nessuna risposta entro 2000 ms`, `risposta scartata (<motivo>)`, `kiss-o'-death <codice>`.
- **Deriva**: scarto tra ora interna e ora NTP (positivo se l'ora interna era avanti), diviso per i secondi di sonno programmati dall'ultima sincronizzazione riuscita, come nella v0.3. Esempio: `Deriva: ora interna avanti di 1,4 s su 112 s di sonno (+1,25 %)`, seguito da `Deriva stimata: +1,27 % (era +1,28 %, misura +1,25 %)`.
- **Puntualità e ritardo sull'ora**: istante reale del risveglio (ora NTP meno il tempo dall'avvio del chip) confrontato con quello previsto e con l'ora piena di riferimento: `Ritardo sull'ora piena delle 10:24: +1,8 s`. Può essere negativo senza danni: conta che la cornice cominci a lavorare dopo l'ora piena, cosa che verifica il controllo dopo l'NTP.
- **Eventi**: `Eventi: script <a> ms, risposta <b> ms, totale <c> ms, <n> byte, memoria libera minima <m> KB`, poi esito ed elenco. "Script" va dalla connessione al reindirizzamento, "risposta" è la seconda connessione. La memoria è il minimo dall'avvio. Chiave, codice, URL e indirizzo monouso non compaiono mai.
- **Meteo**: `Meteo: scaricamento, connessione <a> ms, totale <b> ms, <n> byte`, memoria libera minima ed esito, oppure `Meteo: dati in memoria delle 12:00, prossimo scaricamento alle 15:00`; poi `Meteo: ore rimanenti 14-24: ...`.
- **Riga riassuntiva**: `Risveglio 12 (falliti 1, anticipati 2): NTP OK 112 ms, eventi OK (3) 4210 ms, meteo OK 1300 ms, radio accesa 4,6 s, ritardo sull'ora +1,8 s, deriva stimata +1,27 %; prossimo alle 10:26:02 (sonno 119,5 s programmati)`; in caso di errore inizia con `esito errore (<passo>)`. Il sonno indicato è calcolato prima del refresh; la riga `Deep sleep per ... s reali, ... s programmati` riporta quello effettivo.
- **Statistiche** (numero di misure, minimo, media, massimo) per associazione, IP, DNS, NTP, eventi (script, risposta, totale), meteo, radio accesa (in tutto, con e senza scaricamento del meteo), deriva e ritardo sull'ora, più anticipi corretti con un breve sonno, anticipi non corretti e deriva stimata, tenute in memoria RTC: blocco completo ogni 6 risvegli. Si azzerano con RESET.

## Procedura di prova al banco

La procedura della v0.6 è nel §12 della [specifica](docs/specs/almanacco-spec-fw-v0.6-giornata.md), con gli ambienti `lolin_d32_demo` e `lolin_d32_fast`. In breve:

1. Prepara lo script con [google-script/README.md](google-script/README.md); esegui `configura`, `verifica` e `provaOggi`.
2. Cablaggio invariato; batteria scollegata; D32 via USB.
3. Caricamento **senza erase** (rete e password dell'hotspot restano): `pio run -e lolin_d32_fast -t upload`.
4. `pio device monitor --filter time --filter log2file`, poi RESET.
5. Casi del §11 della specifica, nell'ordine.

All'avvio dal portale la seriale deve finire le verifiche con `Verifiche: 277 OK, 0 ERRORE`. A ogni risveglio (numeri di esempio):

```
Calendario: collegato
...
Eventi: richiesta per il 2026-12-28
WiFi spento
Eventi: script 2900 ms, risposta 1100 ms, totale 4000 ms, 214 byte, memoria libera minima 96 KB
Eventi: OK, 3 su 3, calendari ignorati 0
  tutto il giorno  Compleanno di Niccolò
  ...-11:00        Trasferta (concluso)
  15:30-16:15      Dentista
Meteo: scaricamento, connessione 900 ms, totale 1200 ms, 2284 byte
Meteo: memoria libera minima 85 KB
Meteo: OK, dati fino al 30/12/2026 00:00
Meteo: ore rimanenti 14-24: temporale ore 17, nebbia fitta ore 21, pioggia 70%
```

I collaudi delle versioni precedenti sono nelle rispettive specifiche.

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

## Modalità centramento del display

Serve una volta sola, durante il montaggio: disegna cinque cornici concentriche, a circa 1 mm l'una dall'altra e con tratti diversi, per **centrare il display dietro il passe-partout** prima di fissarlo. Specifica e procedura di montaggio completa: [Centramento del display](docs/specs/almanacco-spec-fw-v0.6-centramento.md) (§6).

È un ambiente PlatformIO a parte, `lolin_d32_center`, e funziona come la modalità pulizia: un solo refresh completo a ogni accensione o RESET, poi driver board spenta e deep sleep. **Non accende il WiFi, non apre il portale e non tocca le impostazioni salvate.**

```bash
pio run -e lolin_d32_center -t upload   # compila e carica la modalità centramento
pio device monitor                      # facoltativo: per leggere la seriale
```

| N. | Posizione rispetto all'apertura di 90×140 mm | Tratto |
| --- | --- | --- |
| 1 | 1 mm fuori | Linea continua |
| 2 | Sul bordo | Solo punti |
| 3 | 1 mm dentro | Solo trattini lunghi |
| 4 | 2 mm dentro | Punto, trattino |
| 5 | 3 mm dentro | Punto, punto, trattino |

Al centro ci sono una croce, la scritta `ALTO` e la legenda dei tratti. La seriale mostra, dopo le righe sulla scheda:

```
Modalita' centramento: cinque cornici di prova
Display: schermata "Centramento"
PWR: driver board accesa
...
Refresh completo: ~3300 ms
PWR: driver board spenta
Deep sleep senza risveglio: premi RESET per ripartire
```

Gli errori del display sono gli stessi della modalità pulizia.

L'immagine resta visibile senza alimentazione: **stacca l'USB prima di centrare**. Appoggia il passe-partout e guarda dall'alto, lato per lato, qual è la cornice più esterna visibile:

- a sinistra e a destra deve essere la stessa, e così sopra e sotto; se l'apertura è esattamente 90×140 mm, si vedono quattro linee per lato;
- lungo un lato deve restare la stessa da un'estremità all'altra, altrimenti il display è ruotato;
- per correggere, muovi il cartoncino **verso il lato dove si vedono meno linee**, senza premere sul vetro.

Se il cartoncino non si può spostare (per esempio per il cavetto), si sposta il disegno: `MAT_OFFSET_X_PX` e `MAT_OFFSET_Y_PX` in [include/board_pins.h](include/board_pins.h), circa 5 px per millimetro, positivi verso destra e verso il basso. Sulla cornice di prova l'apertura è circa 3 mm a destra del centro, quindi il valore orizzontale è 15. Lo spostamento vale solo per la modalità centramento: le altre schermate usano i quattro margini della **zona sicura**, `SAFE_MARGIN_..._PX` nello stesso file, misurati con il passe-partout montato.

Alla fine ricarica il firmware normale con `pio run -t upload`, **senza** `erase`: rete, calendario e località sono ancora salvati. Se invece il display resterà inutilizzato a lungo, usa la modalità pulizia.

Margini e misure dei tratti sono costanti all'inizio di [src/center_target.cpp](src/center_target.cpp).

## Ambiente dimostrativo

`lolin_d32_demo` mostra a rotazione le **otto scene** del §9.1 della [specifica v0.6](docs/specs/almanacco-spec-fw-v0.6-giornata.md), una ogni 3 minuti, con dati finti e la vera impaginazione della giornata. Serve a controllare la grafica e i casi rari. **Non accende il WiFi e non tocca le impostazioni salvate.** RESET riparte dalla prima scena.

```bash
pio run -e lolin_d32_demo -t upload
```

Le prime sette si confrontano con le immagini in [docs/specs/almanacco-v0.6-scene](docs/specs/almanacco-v0.6-scene); il messaggio della 5 e la riga in fondo sono diversi per correzioni successive della specifica. La scena 8 serve a controllare l'icona "poco nuvoloso".

## Limiti noti

- **v0.5 collaudata al banco il 29/12/2026** con il ciclo di 2 minuti: esiti e misure nel §13 della specifica. Non provati una giornata con più di 6 eventi insieme al meteo e Open-Meteo irraggiungibile con gli eventi riusciti.
- **v0.6 collaudata al banco il 29/12/2026** con il ciclo di 2 minuti: esiti e misure nel §15 della specifica. **Rinviati al collaudo finale**, prima della 1.0: lettura da un metro, internet assente, schermate 2 e 3 sul display, stacco dell'USB.
- **Dopo un errore si può vedere un appuntamento spostato o cancellato**, fino al primo aggiornamento riuscito. Dopo un RESET senza rete la lista è vuota.
- **Un solo tentativo per risveglio**: dopo un errore di rete si riprova all'ora dopo.
- **Soglie della nebbia** scelte per il progetto, da riguardare nel rodaggio.
- **v0.4 collaudata al banco il 27/12/2026** con il ciclo di 2 minuti: esiti e misure nel §12 della specifica. Non provati una giornata con 20 eventi e, sulla scheda, lo scorrimento della pagina fino all'esito, aggiunto dopo.
- **La chiave è l'unica protezione degli eventi**, ed è in chiaro nella flash come la password del WiFi. In caso di dubbio si esegue `nuovaChiave`.
- **Radio accesa più a lungo** rispetto alla v0.3.1: due connessioni HTTPS e l'esecuzione dello script. Al banco 7,0-9,7 s, contro 3,3-3,9 s.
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

Il motivo è che il firmware usa GxEPD2, distribuita sotto GPL-3.0. Adafruit GFX (BSD), ArduinoJson (MIT) e il core Arduino-ESP32 (LGPL-2.1 e Apache-2.0) sono compatibili.

### Font e icone

I font e le icone in `src/fonts/` sono generati con [tools/genera_font.py](tools/README.md) e distribuiti sotto **SIL Open Font License 1.1**, non sotto la GPL:

| Origine | Autori | Licenza |
| --- | --- | --- |
| [Archivo](https://github.com/Omnibus-Type/Archivo) | The Archivo Project Authors | [OFL-Archivo.txt](licenses/OFL-Archivo.txt) |
| [Source Sans 3](https://github.com/adobe-fonts/source-sans) | Adobe | [OFL-SourceSans3.txt](licenses/OFL-SourceSans3.txt) |
| [Weather Icons](https://github.com/erikflowers/weather-icons) | Erik Flowers, Lukas Bischoff | [OFL-WeatherIcons.txt](licenses/OFL-WeatherIcons.txt) |

La licenza copre il codice, **non** i nomi "Almanacco" e "La Bottega Gambardella" né il logo.

Le fonti consultate per scrivere il codice sono elencate in [PROVENANCE.md](PROVENANCE.md).
