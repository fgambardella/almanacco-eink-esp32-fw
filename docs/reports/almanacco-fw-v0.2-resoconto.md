# Almanacco firmware v0.2.0: resoconto dell'implementazione

*21 novembre 2026 · Implementazione: Claude Code (Claude Opus 5.5) con Flavio Gambardella · Specifica: [docs/specs/almanacco-spec-fw-v0.2-wifi.md](../specs/almanacco-spec-fw-v0.2-wifi.md)*

Commit di riferimento su `main`:

| Commit | Contenuto |
| --- | --- |
| `ca23336` | Firmware v0.2.0 "WiFi e pagina di configurazione" (codice, `min_spiffs.csv`, README, PROVENANCE, copia della specifica) |
| `1bed16b` | Inattività dell'hotspot a 5 minuti e registro del collaudo al banco (§11 della specifica) |

---

## 1. Sintesi

La v0.2.0 parte dalla v0.1.3 e aggiunge: un hotspot WPA2 `Almanacco-XXXX` con captive portal; una pagina di configurazione in italiano; la prova delle credenziali della rete di casa con salvataggio solo se nome e password sono giusti; una prova di connettività in quattro passi misurati; lo spegnimento dell'hotspot per inattività o al tetto massimo; tre schermate sul display; il deep sleep finale.

- Solo librerie incluse nel core Arduino-ESP32 3.3.12 (ESP-IDF 5.5.5); nessuna libreria esterna per WiFi o portale; nessun `setInsecure`.
- Regole clean room rispettate: nessun progetto di calendario e-ink cercato o consultato; fonti annotate in [PROVENANCE.md](../../PROVENANCE.md).
- Compilazione senza errori e senza warning (`-Wall -Wextra`) in entrambi gli ambienti.
- Collaudo al banco: **11 casi su 11 del §8 riusciti**.
- Occupazione: firmware 1 309 396 byte su 1 966 080 (66,6%) con la tabella `min_spiffs.csv`; RAM statica 96 632 byte (29,5%).

---

## 2. Scelte architetturali

### 2.1 Moduli

| File | Ruolo |
| --- | --- |
| `src/main.cpp` | Sequenza del §5: seriale, rilascio dell'hold di PWR, impostazioni, radio, portale, esito, chiusura |
| `src/display_power.h/.cpp` | Invariato dalla v0.1 |
| `src/screens.h/.cpp` | Ciclo completo di refresh (PWR alto → init → disegno → refresh → ibernazione → PWR basso) e le schermate: Istruzioni, Esito, Configurazione non completata, Pulizia |
| `src/settings.h/.cpp` | Impostazioni in NVS (`Preferences`), namespace `almanacco`, chiave `schema` = 1 |
| `src/wifi_portal.h/.cpp` | Hotspot, DNS, server web, scansione, inattività, task della prova, salvataggio |
| `src/portal_page.h` | HTML/CSS/JS della pagina come stringa costante |
| `src/connectivity_check.h/.cpp` | Prova in quattro passi con risultato strutturato (`Result`) riusabile nelle versioni successive |
| `include/board_pins.h` | Pin e costanti: durate, timeout, indirizzo di prova, prefisso e alfabeto della password dell'hotspot, soglie del segnale |

### 2.2 Flusso

1. Avvio: banner, chip, MAC, causa dell'avvio; rilascio dell'hold di GPIO 33.
2. Lettura delle impostazioni (`Rete salvata: <nome>` o `Nessuna rete salvata`; la password non viene mai stampata).
3. Radio in modalità **AP+STA fin dall'inizio**; generazione e salvataggio di `ap_pass` se manca.
4. Portale: hotspot, DNS, server web, scansione asincrona, schermata 1. Ciclo principale fino allo spegnimento.
5. Uscita dal portale:
   - rete configurata dalla pagina (passi 1-2 riusciti) → schermata 2 con l'esito già misurato;
   - inattività o tetto con rete salvata → hotspot spento, prova con la rete salvata, schermata 2;
   - inattività o tetto senza rete salvata → schermata 3.
6. Chiusura: WiFi spento, PWR bloccato basso, deep sleep senza risveglio.

### 2.3 Radio e WiFi

- **AP+STA dall'inizio**: l'hotspot serve la pagina, la parte STA serve alla scansione e alla prova senza spegnere l'hotspot. L'hotspot parte sul canale 1 e segue il canale del router quando la STA si collega (§5.4.7).
- **`WiFi.persistent(false)`**: le credenziali le salva solo il modulo `settings`, e solo se funzionano. Senza questa chiamata ESP-IDF scriverebbe nella propria area della flash ogni tentativo, comprese le password sbagliate.
- **`setAutoReconnect(false)` e stop al primo rifiuto**: il core 3.3.12 riprova da solo una volta, ma solo al primo fallimento dopo l'avvio. La prova si ferma al primo evento di disconnessione e annulla quel tentativo con `WiFi.disconnect()`, così esito e durata non dipendono da quante prove sono già state fatte.
- **Eventi WiFi**: gli istanti di associazione e indirizzo IP e il motivo della disconnessione sono salvati in variabili atomiche dal task degli eventi. Le durate dei passi 1 e 2 vengono da questi istanti, non dal ciclo di attesa. Le disconnessioni con motivo `ASSOC_LEAVE` (causate da noi) sono ignorate.
- **Classificazione dei motivi** (`WIFI_REASON_*` di ESP-IDF):
  - rete non trovata: 201 `NO_AP_FOUND`, 212 `NO_AP_FOUND_IN_RSSI_THRESHOLD`;
  - password errata: 202 `AUTH_FAIL`, 15 `4WAY_HANDSHAKE_TIMEOUT`, 204 `HANDSHAKE_TIMEOUT`, 14 `MIC_FAILURE` (con WPA2 una password sbagliata fa fallire lo scambio di chiavi e il router smette di rispondere);
  - tutto il resto: "altro errore" con il codice; nessuna risposta entro 20 s: "nessuna risposta dal router".

### 2.4 Prova di connettività

- **Esecuzione in un task FreeRTOS separato** (stack 12 kB per mbedTLS): la prova può durare fino a 35 s ed è bloccante; nel task principale la pagina non avrebbe ricevuto risposte durante "Collegamento in corso…".
- **Passo 3, DNS con lwIP diretto**: `WiFi.hostByName()` usa i tempi di ripetizione interni di lwIP (fino a una decina di secondi). Si usa `dns_gethostbyname_addrtype()` con funzione di ritorno, sotto `LOCK_TCPIP_CORE()`, e un timeout proprio di 5 s. Una risposta tardiva di una prova precedente viene scartata con un numero di generazione. La cache DNS viene svuotata prima della richiesta, così il tempo misurato è quello di una richiesta reale, come a ogni risveglio orario.
- **Passo 4, HTTPS con `NetworkClientSecure` diretto**: `useBuiltinCACertBundle()` (bundle completo di Mozilla incluso nel core, `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_FULL`), timeout di connessione e di handshake da costante, richiesta `GET /generate_204` minima, lettura della sola riga di stato entro il timeout. Nessun certificato nel codice, quindi nessuna scadenza da seguire nel README: il bundle si aggiorna con la piattaforma.
- **Risultato strutturato**: esito, passo fallito, tipo di errore, codice WiFi, codice mbedTLS, codice HTTP, canale, RSSI, durata di ogni passo e totale. `credentialsValid()` è vero se i passi 1-2 sono riusciti.

### 2.5 Captive portal e server web

- DNS "pigliatutto" (`DNSServer`, asincrono nel core 3.x) che risponde a ogni nome con `192.168.4.1`.
- Opzione DHCP 114 (`WiFi.AP.enableDhcpCaptivePortal()`): comunica l'indirizzo della pagina ai telefoni recenti già al collegamento.
- Richieste a percorsi sconosciuti → 302 verso `http://192.168.4.1/`. Richieste a `/` con un altro nome nell'intestazione `Host` → stesso reindirizzamento.
- API: `GET /api/state` (stato, timer, esito della prova), `GET /api/scan[?refresh=1]` (elenco reti), `POST /api/connect` (`ssid`+`pass`, oppure `saved=1`).
- **Attività** (§5.3): contano un dispositivo che si collega all'hotspot e le richieste alla pagina e alle API, incluso il segnale di presenza. **Non contano** le richieste automatiche con cui il telefono controlla la connessione (reindirizzate), altrimenti un telefono collegato con la pagina chiusa terrebbe acceso l'hotspot fino al tetto.
- L'istante dell'ultima attività viene letto prima di `millis()`, per evitare differenze negative (enormi in aritmetica senza segno) se un evento lo aggiorna tra le due letture.
- Durante una prova i limiti di inattività e tetto non interrompono la radio: si aspetta la fine della prova (al massimo circa 35 s). Dopo un esito riuscito l'hotspot resta acceso 10 s anche oltre il tetto.

### 2.6 Pagina di configurazione

- Un'unica stringa costante, UTF-8, senza risorse esterne; tema chiaro e scuro; leggibile sul telefono.
- **Sicurezza**: i nomi delle reti (scelti da chiunque abbia un router vicino) sono inseriti sempre con `textContent`, mai come HTML. La password salvata non arriva mai alla pagina: "Mantieni questa rete" invia `saved=1` e la cornice usa la password che ha già.
- Durate e intervalli (inattività, tetto residuo, segnale di presenza 20 s, richiesta di stato 2 s, timeout WiFi, soglie del segnale, codice atteso) arrivano da `/api/state`, quindi restano definiti solo in `board_pins.h`.
- Il conto alla rovescia è calcolato nel browser: quello dell'inattività riparte a ogni risposta della cornice, quello del tetto no.
- Se il telefono perde l'hotspot durante il collegamento (cambio di canale), la pagina continua a chiedere lo stato finché torna.
- Messaggi in italiano per ogni esito: rete non trovata, password errata, nessuna risposta, altro errore con codice, nessun indirizzo IP, DNS, TLS, codice HTTP inatteso, salvataggio non riuscito.

### 2.7 Display

- La driver board è accesa solo durante un refresh: anche durante minuti di attesa del portale PWR resta basso (§3). `SPI.begin()` con i nostri pin si ripete a ogni schermata, perché `display.end()` chiude il bus.
- Esito del refresh (riuscito, timeout BUSY, troppo breve) e lista di controllo invariati dalla v0.1; un errore del display non ferma portale e prova.
- Testi in ASCII; ogni carattere non ASCII del nome di una rete diventa un solo `?`. Righe troppo larghe accorciate con "..."; titoli a capo tra le parole. Il numero di minuti nella schermata 1 viene dalla costante.
- Font: `FreeSansBold18pt7b` per i titoli, `FreeSans12pt7b` per il testo, `FreeMonoBold18pt7b` per nome, password e indirizzo da ricopiare.

### 2.8 Impostazioni e password dell'hotspot

- NVS, namespace `almanacco`, chiavi `schema`, `wifi_ssid`, `wifi_pass`, `ap_pass`. Campi nuovi si aggiungono senza toccare gli esistenti; la versione dello schema serve solo se un campo cambia significato.
- Password dell'hotspot: 8 caratteri da un alfabeto di 31 simboli (minuscole e cifre senza `0 o 1 l i`), con `esp_random()`. La radio viene accesa **prima** della generazione, perché il generatore hardware è veramente casuale solo con la radio attiva. I byte ≥ 248 vengono scartati per non favorire alcuni caratteri.

### 2.9 Salvaguardie e spazio

- `#error` se `CORE_DEBUG_LEVEL` ≥ 5: a quel livello `WebServer` stampa in seriale il corpo delle richieste, cioè anche la password WiFi.
- Riduzioni di spazio fatte quando il firmware non entrava nella partizione predefinita: tolto `sscanf` (circa 9 kB di libreria) a favore di un'analisi manuale della riga di stato HTTP; tolto il font `FreeSansBold12pt7b`, usato per una sola riga.
- L'ambiente `lolin_d32_clear` non accende il WiFi e non apre il portale; i moduli WiFi sono esclusi dal binario dal linker.

---

## 3. Decisioni prese insieme

| Decisione | Contesto | Esito |
| --- | --- | --- |
| **Tabella delle partizioni `min_spiffs.csv`** | Con quella predefinita della D32 (zone firmware da 1,25 MB) il firmware occupava il 99,9%, con circa 1,3 KB liberi | Zone firmware da 1,875 MB con due slot OTA, file system ridotto a 128 KB. Firmware al 66,6%. `huge_app.csv` (3 MB, slot unico, niente OTA) scartata |
| **Nessun server Almanacco** | Non sostenibile economicamente, nemmeno per il prodotto finito | Aggiornamenti dalle release su GitHub: via USB oggi, scaricati dalla cornice stessa da GitHub in una versione futura. Motivo per tenere i due slot OTA |
| **Inattività da 2 a 5 minuti** | Prima prova da utente: "2 minuti mettono ansia" | `AP_IDLE_TIMEOUT_MS` = 5 minuti; tetto di 15 minuti invariato |
| **Caso 6 con i dati mobili del router 4G** | L'iPhone non attiva l'hotspot con i dati spenti; il router TP-Link è 4G, quindi niente cavo WAN da staccare | Dati mobili disattivati dal pannello del router, poi "Mantieni questa rete" |
| **Avviso di esptool sul quarzo (41,01 MHz)** | Comparso in un solo caricamento | Nessuna azione: imprecisione della stima; WiFi e seriale senza problemi |
| **Commit su `main`** | Come le versioni precedenti | Due commit, nessun push |

---

## 4. Scostamenti dalla specifica iniziale

### 4.1 Approvati da Flavio e già riportati nella specifica

| § | Specifica iniziale | Implementazione |
| --- | --- | --- |
| §2 | Tabella delle partizioni predefinita, invariata | `min_spiffs.csv` (vedi §3) |
| §5.3, §6, §8 | Inattività di 2 minuti | 5 minuti |

### 4.2 Scelte dell'implementazione da conoscere

| § | Specifica | Implementazione e motivo |
| --- | --- | --- |
| §7 | `screens` con "la schermata Hello/pulizia esistenti" | Schermata "Hello world" **rimossa**: nella v0.2 nessuno la usa, e il §7 chiede anche "niente codice morto". Resta la schermata bianca della pulizia |
| §7 | Tutte le costanti in un solo file | Durate, timeout, indirizzo di prova, prefisso dell'hotspot, soglie del segnale in `board_pins.h`. Restano locali ai moduli alcune costanti di implementazione: porte 53 e 80, stack del task della prova (12 kB), chiavi NVS e versione dello schema, misure dell'impaginazione del display, intervalli di attesa interni dei cicli (2-50 ms) |
| §5.1 | Passo 4 (password dell'hotspot) prima del passo 5 (portale) | Ordine rispettato, ma la radio viene accesa prima della generazione, per avere numeri veramente casuali |
| §5.2 | "Rete salvata: <nome>, con la possibilità di lasciarla così" | Pulsante "Mantieni questa rete", che prova subito la rete salvata e chiude con la schermata 2. Resta possibile anche non fare nulla e lasciar scadere l'inattività |
| §5.2 | Nome dell'hotspot dalle ultime quattro cifre del MAC | Si usa il MAC di base, quello stampato in seriale all'avvio (la specifica non diceva quale dei MAC dell'ESP32) |
| §5.3 | "Ogni richiesta alla pagina" conta come attività | Le richieste automatiche di controllo della connessione dei telefoni non contano (vedi §2.5) |
| §5.3 | Segnale di presenza della pagina ogni 20 s | Inviato finché la pagina è aperta, anche senza digitazione |
| §5.4 | Prova e salvataggio | Aggiunta la validazione prima della prova: nome 1-32 byte, password vuota oppure 8-63 **byte** (limite di WPA2/ESP-IDF). Aggiunto il caso "salvataggio non riuscito" se la scrittura in NVS fallisce |
| §5.5 | Errori del passo 1: rete non trovata, password errata, altro (con codice) | Aggiunto "nessuna risposta dal router" per il timeout senza codice. Una disconnessione dopo l'associazione e prima dell'IP è "altro errore" del passo 1 |
| §5.5 | Passo 3, timeout 5 s | DNS con lwIP diretto e cache svuotata prima della richiesta (vedi §2.4) |
| §5.5 | Passo 4: risposta diversa da 204 | Nessuna risposta entro il timeout = "risposta inattesa" con codice 0 |
| §5.1, seriale | Righe richieste | Righe aggiuntive: `Password dell'hotspot generata e salvata`, `Hotspot aperto: <nome>, password <ap_pass>, pagina ...` (la password dell'**hotspot** è già sul display; quella di casa mai), `Scansione: N reti trovate`, `Display: schermata "..."`, `Rete salvata: <nome>`, `Credenziali non salvate: ...`, `Hotspot spento: <motivo>`, `WiFi spento`, indirizzo IP e indirizzo risolto dal DNS nei passi 2-3 |
| §5.3, seriale | `Hotspot: si spegne tra N s senza attivita'` | Testo rispettato; negli ultimi minuti N è il tempo al tetto, anche se la frase dice "senza attivita'" (osservazione del collaudo) |
| §2 (README) | Versioni della piattaforma invariate | Invariate (8.0.0); il ripiego 7.1.3 della v0.1 non è più utilizzabile, perché il core 2.0.17 non ha `NetworkClientSecure` né l'opzione DHCP 114 |

---

## 5. Test

### 5.1 Verifiche sul codice (fatte da Claude Code)

| Verifica | Metodo | Evidenza |
| --- | --- | --- |
| Compilazione senza errori e warning, entrambi gli ambienti | `pio run -e lolin_d32 -e lolin_d32_clear` con `-Wall -Wextra` sul codice del progetto | `SUCCESS` per entrambi, 0 warning in `src/` (dopo ogni modifica, compresa l'ultima) |
| Nessuna libreria esterna per WiFi/portale | Grafo delle dipendenze di PlatformIO; ricerca nel codice | Solo GxEPD2, Adafruit GFX e librerie del core (`WiFi`, `DNSServer`, `WebServer`, `Preferences`, `NetworkClientSecure`, `SPI`) |
| Nessun `setInsecure` | `grep -rn "setInsecure"` su `src`, `include`, `platformio.ini` | Nessun risultato |
| Password di casa mai in seriale né nelle risposte | Elenco di ogni uso di `wifiPass`, `g_checkPass`, `pass` e di ogni `Serial.print`/`server.send` | La password va solo a `WiFi.begin()` e a `Preferences`; `stateJson()` e `scanJson()` non la contengono; `#error` con `CORE_DEBUG_LEVEL` ≥ 5 |
| L'indirizzo di prova risponde 204 | `curl` verso `https://www.google.com/generate_204` (21/11/2026) | `204` |
| Bundle dei certificati disponibile nella versione fissata | Lettura del `sdkconfig` installato e dell'API di `NetworkClientSecure` | `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE=y`, `..._DEFAULT_FULL=y`; `useBuiltinCACertBundle()` presente |
| Sintassi del JavaScript della pagina | Estrazione dello script e `node --check` | OK |
| Revisione della logica della pagina | Rilettura del codice | Trovato e corretto un difetto: il tetto dei 15 minuti nel conto alla rovescia ripartiva a ogni risposta della scansione |
| Spazio in flash | Simboli più grandi del firmware con `xtensa-esp-elf-nm --size-sort` | Individuati `sscanf` (~9 kB) e un font superfluo; dopo la riduzione firmware al 99,9% con la tabella predefinita, poi 66,6% con `min_spiffs.csv` |
| Tabella delle partizioni generata | Lettura di `partitions.bin` | `nvs` 0x9000/20 KB, `otadata` 0xe000, `app0` 0x10000 e `app1` 0x1f0000 da 1 966 080 byte, `spiffs` 128 KB, `coredump` 64 KB |
| Intestazioni SPDX | Controllo della prima riga di ogni file in `src` e `include` | Presenti ovunque |

**Non eseguito**: la prova interattiva della pagina in un browser con una cornice simulata. Il pannello del browser mostra i file locali solo come immagine statica, e un server locale avrebbe richiesto il permesso di Flavio. La pagina è stata poi provata sul dispositivo reale al banco.

### 5.2 Collaudo al banco (21/11/2026)

**Metodologia**

- Banco: LOLIN D32 (ESP32-D0WD-V3 rev. 3.1, MAC `08:D1:F9:FD:03:60`, hotspot `Almanacco-0360`), display Waveshare 7.5" V2 con driver board Rev2.3, cablaggio della v0.1, batteria scollegata, alimentazione USB.
- Rete: router 4G TP-Link `TP-Link_C68A`, canale 1, segnale tra -53 e -56 dBm. Telefono: iPhone.
- Procedura: `pio run -t erase` (obbligatorio per la nuova tabella delle partizioni), `pio run -t upload`, `pio device monitor` nel pannello Terminale dell'app, da cui Claude Code ha letto la seriale direttamente. Pagina e display osservati da Flavio e riferiti caso per caso.
- Ordine eseguito: 5, 3, 4, 7 con l'inattività a 2 minuti; nuovo caricamento con 5 minuti; poi 9, 6; nuovo erase e caricamento; caso 8 e caso 11. I casi 1, 2 e 10 sono stati verificati lungo la strada.

**Risultati**

| Caso §8 | Esito | Evidenza |
| --- | --- | --- |
| 1. Avvio dopo erase | OK | Schermata 1 sul display; hotspot `Almanacco-0360` visibile e protetto da password. La riga `Nessuna rete salvata` non è stata catturata (monitor aperto dopo l'avvio) |
| 2. Pagina | OK | Aperta da sola sull'iPhone; testi in italiano; 2 reti con il segnale a parole e in dBm |
| 3. Password errata | OK | `Passo 1 (associazione): ERRORE password errata (codice WiFi 15), 3368 ms` · `Credenziali non salvate` · pagina "Password errata" |
| 4. Rete inesistente (nome a mano) | OK | `Passo 1 (associazione): ERRORE rete non trovata (codice WiFi 201), 2869 ms` · `Credenziali non salvate` · pagina "Rete non trovata" |
| 5. Dati giusti | OK | `Connettivita': OK (assoc 367 ms, IP 1530 ms, DNS 188 ms, HTTPS 2564 ms, totale 4656 ms)` · `Rete salvata: TP-Link_C68A` · pagina con "Collegamento in corso…", "Fatto!", tempi e conto alla rovescia · display "Configurazione completata / Rete: TP-Link_C68A / Internet: OK / La cornice ora dorme. / Premi RESET per riconfigurarla." · deep sleep |
| 6. Internet assente | OK | Dati mobili del router disattivati, "Mantieni questa rete": `Passo 3 (DNS): ERRORE nome non risolto www.google.com, 5003 ms` · `Rete salvata: TP-Link_C68A` · pagina "Rete salvata, ma internet non risponde" con spiegazione e tempi · display "Internet: errore (DNS)" |
| 7. Rete salvata, nessuna attività | OK | Dopo i casi 3 e 4 nello stesso avvio: `Hotspot spento: inattivita'` · `Connettivita': OK (assoc 358 ms, IP 1530 ms, DNS 196 ms, HTTPS 3703 ms, totale 5799 ms)` · schermata 2. I tentativi sbagliati non hanno toccato la rete salvata |
| 8. Nessuna rete, nessuna attività | OK | Dopo erase: conto da 270 a 30 s, `Hotspot spento: inattivita'`, nessuna prova, display "Configurazione non completata / Nessuna rete WiFi salvata. / Premi RESET per riprovare." |
| 9. Pagina aperta | OK | Conto tra 281 e 300 s per circa 10 minuti (segnale di presenza ogni 20 s, riga ogni 30 s), poi da 270 a 30 s verso il tetto; pagina "durata massima raggiunta"; `Hotspot spento: tetto massimo raggiunto`; `Connettivita': OK (assoc 391 ms, IP 1537 ms, DNS 112 ms, HTTPS 2156 ms, totale 4208 ms)`; schermata 2 |
| 10. Password mai in seriale | OK | Assente in tutte le seriali registrate |
| 11. Stacco dell'USB | OK | Dopo il caso 8 la schermata 3 è rimasta sul display |

**Misure**

| Misura | Valori osservati |
| --- | --- |
| Refresh completo del display | 3340-3341 ms in tutte le schermate (`_PowerOn` ~127 ms, `_Update_Full` ~2632 ms, `_PowerOff` ~29 ms), come nella v0.1 |
| Associazione | 358-391 ms |
| Indirizzo IP (DHCP) | 1528-1537 ms |
| DNS | 112-196 ms; timeout a 5003 ms nel caso 6 |
| HTTPS | 2156-3703 ms (passo più lungo e più variabile) |
| Totale prova riuscita | 4208-5799 ms |
| Rifiuto del router (passo 1) | 2869 ms (rete non trovata), 3368 ms (password errata) |

**Osservazioni**

- Il cambio di canale del §5.4.7 non è stato verificato: router e hotspot erano entrambi sul canale 1.
- In seriale, negli ultimi minuti prima del tetto, la riga dice "senza attivita'" anche se a decidere è il tetto.
- Un avviso di esptool sul quarzo (41,01 MHz) è comparso in un caricamento su quattro; nei successivi sempre 40 MHz.
- I due scollegamenti del telefono dall'hotspot visti in seriale (casi 5 e 9) erano gesti involontari di Flavio, non distacchi spontanei del telefono.
- Dopo il collaudo: riconfigurata la rete TP-Link, poi modalità pulizia (display bianco) per riporre il pannello. Le impostazioni restano nella zona `nvs`, che il caricamento non tocca.

### 5.3 Non verificato

| Aspetto | Motivo |
| --- | --- |
| Cambio di canale dopo "Salva e collega" (§5.4.7) | Router sul canale 1, lo stesso dell'hotspot |
| Telefoni Android e altri browser | Solo iPhone disponibile al banco |
| Rete nascosta reale con nome scritto a mano | Il nome a mano è stato provato solo con una rete inesistente (caso 4) |
| Rete aperta (password vuota) | Nessuna rete aperta disponibile |
| Nome di rete con caratteri non ASCII sul display | Nessuna rete di questo tipo nei paraggi |
| Errori TLS/certificato e codice HTTP diverso da 204 | Richiederebbero una rete che filtra o intercetta il traffico |
| Errore del display durante il portale (BUSY scollegato) | Non riprovato nella v0.2; logica invariata dalla v0.1 |
| Salvataggio in NVS non riuscito | Non riproducibile senza guasti della flash |
| Più dispositivi collegati insieme all'hotspot | Un solo telefono usato |

---

## 6. Punti aperti per le prossime versioni

- **v0.3, risveglio orario**: in deep sleep l'ESP32 usa un oscillatore interno lento che può derivare di qualche percento (minuti in un'ora); correggere l'ora con l'NTP a ogni risveglio.
- **v0.3, consumi**: i tempi della prova (4,2-5,8 s, HTTPS 2,2-3,7 s) sono la prima base per stimare il tempo di radio accesa a ogni risveglio; misurare più volte il passo HTTPS.
- **Cambio di canale**: verificare il §5.4.7 con un router su un canale diverso dall'1.
- **Seriale durante il tetto massimo**: eventuale testo `(tetto massimo)` al posto di `senza attivita'`.
- **Aggiornamento da GitHub**: specifica dedicata, con origine del file, verifica dell'integrità e dell'autenticità, batteria minima e compatibilità con la GPL-3.0 sulla possibilità di installare firmware modificati.
- **Spazio**: circa 640 KB liberi nella zona firmware; tenere d'occhio l'occupazione a ogni versione.
