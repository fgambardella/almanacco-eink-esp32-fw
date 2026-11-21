# Almanacco firmware: specifica v0.2 "WiFi e pagina di configurazione"

*Versione 0.2.0 · 21 novembre 2026 · Autore della specifica: Flavio Gambardella con Claude · Licenza del firmware: GPL-3.0-or-later*

Questa specifica descrive **solo il comportamento** della v0.2. Parte dal firmware v0.1.3 (specifica `claude/almanacco-spec-fw-v0.1-hello-world.md`), di cui riusa hardware, toolchain, gestione del pin PWR, misura dei tempi di refresh, gestione degli errori del display e modalità pulizia schermo. Va implementata in una sessione di Claude Code nuova, seguendo le regole del §0.

---

## 0. Regole clean room per chi implementa

1. Valgono tutte le regole del §0 della specifica v0.1: **non cercare, aprire, clonare né citare** il progetto `kristiantm/eink-family-calendar-esp32`, il suo tutorial su Instructables, il suo portale di configurazione ("FamilyCalendar") o altri progetti di "e-ink family calendar".
2. **Fonti ammesse**, in aggiunta a quelle della v0.1: documentazione ed esempi ufficiali di Arduino-ESP32 per le librerie `WiFi`, `WebServer`, `DNSServer`, `Preferences`, `HTTPClient` e `NetworkClientSecure`; documentazione di ESP-IDF su WiFi, NVS, codici di errore del WiFi e bundle dei certificati; MDN per HTML, CSS e JavaScript.
3. **Nessuna libreria esterna** per il WiFi o il portale (niente WiFiManager o simili): si usano solo le librerie incluse nel core Arduino-ESP32. Motivo: controllo completo dei testi in italiano e della pagina.
4. Ogni fonte consultata va annotata in `PROVENANCE.md`.
5. Se manca un dettaglio, **chiedere a Flavio**, non dedurlo da progetti simili.
6. Commenti nel codice **in italiano**, spiegando il perché dei passaggi legati all'hardware e alla radio (PWR, AP+STA, canale, timeout).

## 1. Obiettivo

Al banco, alimentata via USB, la cornice deve:
- aprire un **hotspot WiFi protetto** e una **pagina di configurazione in italiano**, con le istruzioni mostrate sul display;
- ricevere nome e password della rete di casa, **provarli** e salvarli solo se funzionano;
- verificare la **connettività internet** in quattro passi misurati;
- mostrare sul display l'esito finale, spegnere la driver board e andare in deep sleep.

**Fuori dallo scopo**: NTP e ora, risveglio a tempo (v0.3), Google Script e relativi campi della pagina (v0.4), meteo e località (v0.5), lettere accentate sul display (v0.6), batteria e rilevamento dell'alimentazione (v0.7 e oltre), cifratura delle credenziali, QR code, aggiornamenti OTA.

## 2. Hardware e toolchain

- Invariati rispetto alla specifica v0.1 (§2 e §3): LOLIN D32 alimentata **solo da USB**, batteria scollegata, display Waveshare 7.5" V2 con driver board Rev2.3, stessi pin, stesse versioni fissate di piattaforma e librerie.
- Nessuna nuova libreria esterna (§0.3). Se serve aggiornare la piattaforma, chiedere prima a Flavio.
- Tabella delle partizioni: `min_spiffs.csv` del core (due zone firmware da 1,875 MB con OTA possibile, file system da 128 KB), al posto di quella predefinita della scheda (zone da 1,25 MB), che il firmware v0.2 riempiva al 99,9%. Decisione del 21/11/2026: aggiornamenti senza server Almanacco, via USB dalle release su GitHub e in futuro scaricati dalla cornice stessa da GitHub.

## 3. Regola di alimentazione del display

La driver board resta **accesa solo durante un refresh**. Per ogni schermata: PWR alto, inizializzazione, refresh completo, ibernazione, PWR basso, come nei passi 2–7 del §4 della v0.1. Durante l'attesa del portale (anche per minuti) il pannello **non** resta alimentato: Waveshare avverte che un pannello alimentato senza refresh in corso può danneggiarsi.

## 4. Impostazioni salvate

- Modulo dedicato (nome suggerito `settings`), basato su `Preferences` (NVS), namespace `almanacco`, con una chiave di **versione dello schema** per le migrazioni future.
- Campi della v0.2:

| Campo | Contenuto | Note |
| --- | --- | --- |
| `wifi_ssid` | Nome della rete di casa | Fino a 32 byte, anche non ASCII |
| `wifi_pass` | Password della rete di casa | Fino a 63 caratteri; vuota per reti aperte. Salvata in chiaro (limite accettato nel prototipo, §10) |
| `ap_pass` | Password dell'hotspot della cornice | Generata al primo avvio (§5.1) |

- L'archivio deve permettere di aggiungere campi nelle versioni successive senza perdere quelli esistenti.

## 5. Comportamento

### 5.1 Avvio

1. **Seriale**: come la v0.1, con intestazione `Almanacco firmware v0.2.0 wifi-config`, dati del chip, MAC e causa dell'avvio.
2. **Rilascio dell'hold** di GPIO 33, come nella v0.1.
3. **Lettura delle impostazioni**. In seriale: `Rete salvata: <nome>` oppure `Nessuna rete salvata`. La password non va **mai** stampata.
4. **Password dell'hotspot**: se `ap_pass` manca, ne genera una casuale di 8 caratteri con il generatore hardware dell'ESP32, usando solo lettere minuscole e cifre senza caratteri ambigui (esclusi `0`, `o`, `1`, `l`, `i`), e la salva. Resta la stessa ai riavvii successivi.
5. **Modalità portale** (§5.2) dopo ogni accensione o reset, con o senza rete salvata. Nella v0.2 non ci sono risvegli da deep sleep: il comportamento al risveglio sarà definito nella v0.3, con il vincolo che il risveglio orario **non** dovrà aprire il portale.

### 5.2 Hotspot e pagina di configurazione

- **Hotspot**: nome `Almanacco-XXXX`, dove `XXXX` sono le ultime quattro cifre esadecimali del MAC in maiuscolo; protetto con WPA2 e la password `ap_pass`; indirizzo `192.168.4.1`.
- **Captive portal**: un server DNS risponde a ogni nome con l'indirizzo della cornice, e le richieste a indirizzi sconosciuti portano alla pagina, così il telefono la apre da solo quando si collega. Se non succede, l'indirizzo `http://192.168.4.1` mostrato sul display deve funzionare sempre.
- **Display, schermata 1 "Istruzioni"** (§6), disegnata una volta all'apertura dell'hotspot.
- **Pagina**, in italiano UTF-8 (nel browser le lettere accentate si usano liberamente), leggibile sul telefono, **senza risorse esterne** (niente CDN, font o script da internet: il telefono collegato all'hotspot non ha internet):
  - titolo "Configura Almanacco";
  - se c'è una rete salvata: "Rete salvata: <nome>", con la possibilità di lasciarla così;
  - elenco delle reti trovate dalla scansione, ordinate per segnale, con il segnale indicato **a parole o con un numero** (per esempio "ottimo / buono / debole") e non solo con un colore o un'icona; pulsante "Aggiorna elenco";
  - campo per scrivere il nome a mano (reti nascoste);
  - campo password, con la possibilità di mostrarla mentre si scrive;
  - pulsante "Salva e collega";
  - conto alla rovescia dell'hotspot calcolato **nel browser**, che riparte a ogni attività.
- La password salvata **non viene mai inviata alla pagina**, nemmeno mascherata o nascosta nel codice HTML.

### 5.3 Spegnimento dell'hotspot per inattività

- Conta come attività: un dispositivo che si collega all'hotspot, ogni richiesta alla pagina, un segnale di presenza che la pagina aperta invia ogni 20 s circa (così chi sta scrivendo la password non viene interrotto).
- Senza attività per **5 minuti** l'hotspot si spegne. **Tetto massimo** di 15 minuti dall'apertura, attività o no. Entrambi i valori sono costanti in un solo file di configurazione.
- In seriale, una riga ogni 30 s: `Hotspot: si spegne tra N s senza attivita'` (solo ASCII), più una riga quando un dispositivo si collega o si scollega.
- Allo spegnimento per inattività o tetto:
  - con una rete salvata: prova di connettività (§5.5), poi schermata 2;
  - senza rete salvata: schermata 3 "Configurazione non completata".
  - In entrambi i casi poi §5.6.

### 5.4 Salvataggio e prova della rete

1. "Salva e collega": la cornice resta in modalità hotspot e **intanto** prova a collegarsi alla rete indicata (modalità AP+STA).
2. La pagina mostra "Collegamento in corso…" e chiede lo stato alla cornice ogni 2 s circa.
3. Esegue la prova di connettività (§5.5).
4. **Le credenziali si salvano solo se riescono i passi 1 e 2** (associazione e indirizzo IP), cioè se nome e password sono giusti. Un errore ai passi 3–4 dipende dal router o dalla linea: le credenziali si salvano comunque e la pagina lo spiega.
5. Se il passo 1 o 2 fallisce: niente salvataggio, la pagina mostra l'errore in italiano chiaro (§5.5) e si può riprovare senza riavviare. L'eventuale rete salvata in precedenza resta invariata.
6. Se riesce: la pagina mostra l'esito completo per circa 10 s (costante), poi la cornice spegne l'hotspot, mostra la schermata 2 e prosegue con il §5.6.
7. **Limite noto da verificare al banco**: collegandosi, la cornice sposta l'hotspot sul canale radio della rete di casa e il telefono può staccarsi per un momento. La pagina deve riprendere da sola a chiedere lo stato quando il telefono si ricollega; se non ci riesce, l'esito resta comunque visibile sul display e in seriale.

### 5.5 Prova di connettività

Quattro passi in ordine. Ognuno ha un timeout (costante), un esito e una durata in millisecondi stampati in seriale. Al primo fallimento ci si ferma.

| Passo | Cosa verifica | Timeout iniziale | Errori distinti |
| --- | --- | --- | --- |
| 1. Associazione | Collegamento alla rete WiFi | 20 s (insieme al passo 2) | Rete non trovata; password errata; altro errore (con il codice del WiFi) |
| 2. Indirizzo IP | Indirizzo dal router (DHCP) | (vedi sopra) | Nessun indirizzo ricevuto |
| 3. DNS | Risoluzione di `www.google.com` | 5 s | Nome non risolto |
| 4. HTTPS | Richiesta GET a `https://www.google.com/generate_204` con **verifica del certificato** | 10 s | Errore TLS o di certificato; risposta diversa da 204 (con il codice ricevuto) |

- **Vietato** disattivare la verifica del certificato (`setInsecure` o equivalenti). Usare il bundle di certificati del core, se disponibile nella versione fissata; altrimenti il certificato radice necessario come costante, documentando la scelta e la sua scadenza nel README. In caso di dubbio, chiedere a Flavio.
- Chi implementa verifica che l'indirizzo del passo 4 risponda davvero 204. Indirizzo e codice atteso sono costanti.
- Dopo il passo 1 stampa anche canale e potenza del segnale (RSSI in dBm).
- A fine prova, una riga riassuntiva, per esempio: `Connettivita': OK (assoc 2140 ms, IP 310 ms, DNS 45 ms, HTTPS 980 ms, totale 3475 ms)`.
- Motivo dei tempi: sono la prima base per stimare quanto resterà acceso il WiFi a ogni risveglio orario, cioè il consumo.
- Il modulo della prova (nome suggerito `connectivity_check`) restituisce un risultato strutturato (esito, passo fallito, codici, tempi), riusabile nelle versioni successive.

### 5.6 Chiusura

1. Hotspot e WiFi spenti.
2. Driver board spenta (§3), GPIO 33 basso con hold.
3. Seriale: `Deep sleep: premi RESET per ripetere`.
4. Deep sleep **senza risveglio**, come nella v0.1.

## 6. Schermate del display

- Orientamento verticale come nella v0.1, bordo di 2 px come nella v0.1.
- **Solo caratteri ASCII** fino alla v0.6: i testi sono scritti in modo da non richiedere lettere accentate. I caratteri non ASCII nel nome di una rete si sostituiscono con `?` sul display (non nella pagina e non nella seriale).
- Il display si aggiorna **solo ai cambi di stato**, mai a intervalli. Nessun conto alla rovescia sul display.
- L'**ultima schermata prima del deep sleep deve dire il vero**: non deve mai restare la schermata 1 con l'hotspot spento.

Testi (indicativi; impaginazione libera, purché leggibile a un metro):

**Schermata 1, "Istruzioni"**
```
Configura Almanacco

1. Collegati alla rete WiFi
   Almanacco-XXXX
   Password: <ap_pass>

2. Apri la pagina
   http://192.168.4.1
   (di solito si apre da sola)

La rete Almanacco si spegne
se non la usi per 5 minuti.
```
Il numero di minuti viene dalla costante.

**Schermata 2, "Esito"**
```
Configurazione completata        (se i passi 1-2 sono riusciti)
Rete: <nome>
Internet: OK                     oppure
Internet: errore (DNS)           oppure
Internet: errore (HTTPS)

La cornice ora dorme.
Premi RESET per riconfigurarla.
```
Se il fallimento è al passo 1 o 2 con la rete salvata (allo spegnimento per inattività), il titolo diventa `Rete non raggiungibile` e la riga dice `Errore: rete non trovata`, `password errata` o `nessun indirizzo IP`.

**Schermata 3, "Configurazione non completata"**
```
Configurazione non completata

Nessuna rete WiFi salvata.
Premi RESET per riprovare.
```

### Errori del display

Come nella v0.1 (timeout BUSY, refresh troppo breve, lista di controllo in seriale). Un errore del display **non** blocca il portale né la prova di connettività: si registra in seriale e si prosegue. La chiusura (§5.6) avviene comunque.

## 7. Struttura del codice

Struttura della v0.1, con in più i moduli che servono, per esempio:

```
src/
├── main.cpp               sequenza del §5
├── display_power.h/.cpp   invariato
├── screens.h/.cpp         le tre schermate del §6 e la schermata Hello/pulizia esistenti
├── settings.h/.cpp        impostazioni salvate (§4)
├── wifi_portal.h/.cpp     hotspot, DNS, server web, inattività (§5.2–5.4)
├── portal_page.h          HTML/CSS/JS della pagina, come stringa costante
└── connectivity_check.h/.cpp  prova in quattro passi (§5.5)
```

- Tutte le costanti (durate, timeout, indirizzo di prova, prefisso dell'hotspot) in un solo file (`include/config.h` o `board_pins.h`), con il motivo in commento.
- La modalità pulizia schermo (`lolin_d32_clear`) resta invariata e non apre il portale.
- Intestazioni SPDX in ogni file sorgente; niente codice morto; niente funzioni fuori scopo.

## 8. Criteri di accettazione

**Verificabili da chi implementa:**
- `pio run` compila senza errori e senza warning nel codice del progetto, per entrambi gli ambienti.
- Nessuna libreria esterna aggiunta per WiFi o portale; nessun `setInsecure`.
- La password della rete non compare mai in seriale né nelle risposte della pagina (verifica sul codice).
- Costanti in un solo file; README, PROVENANCE.md e versione aggiornati a v0.2.0.

**Verificabili da Flavio al banco:**
1. Dopo `pio run -t erase` e il caricamento: seriale con `Nessuna rete salvata`, schermata 1 sul display, hotspot `Almanacco-XXXX` visibile dal telefono e protetto da password.
2. Collegandosi all'hotspot, la pagina si apre da sola oppure all'indirizzo `http://192.168.4.1`; tutti i testi sono in italiano; l'elenco delle reti mostra il segnale a parole o numeri.
3. Con una **password sbagliata**: la pagina dice "password errata" (o il messaggio di associazione fallita), si può riprovare senza riavviare, niente viene salvato.
4. Con un **nome di rete inesistente** scritto a mano: "rete non trovata".
5. Con i dati giusti: la pagina mostra l'esito; la seriale mostra i quattro passi con i tempi e la riga riassuntiva; schermata 2 con `Internet: OK`; deep sleep.
6. **Internet assente** (per esempio hotspot del telefono con i dati mobili spenti, oppure router scollegato dalla linea): credenziali salvate, schermata 2 con l'errore al passo DNS o HTTPS.
7. Premendo RESET con una rete salvata: la pagina mostra "Rete salvata: <nome>"; lasciando passare 5 minuti senza toccare nulla, la cornice fa la prova e mostra la schermata 2.
8. Dopo `pio run -t erase`, lasciando passare 5 minuti senza collegarsi: schermata 3.
9. Con la pagina aperta e un campo in compilazione, l'hotspot **non** si spegne dopo 5 minuti; si spegne comunque al tetto di 15 minuti.
10. In nessun caso la seriale mostra la password della rete di casa.
11. Staccando l'USB dopo ogni prova, sul display resta l'ultima schermata, coerente con lo stato reale.

## 9. Procedura di prova passo passo (per Flavio)

1. Cablaggio invariato rispetto al collaudo della v0.1; batteria scollegata; D32 collegata via USB.
2. Per partire da zero: `pio run -t erase` (cancella tutta la flash, impostazioni comprese), poi `pio run -t upload` e `pio device monitor`.
3. Annotare dal display nome e password dell'hotspot. Collegare il telefono.
4. Eseguire i casi del §8 in quest'ordine: 3 (password errata), 4 (rete inesistente), 6 (internet assente), 5 (dati giusti), 7, 9, 8 (dopo un nuovo erase).
5. Per ogni caso, copiare dalla seriale la riga riassuntiva della connettività e annotarla nel registro del collaudo (§11).
6. A fine sessione, se il display resta inutilizzato a lungo: `pio run -e lolin_d32_clear -t upload`.

**Se qualcosa non va:**

| Sintomo | Cause probabili |
| --- | --- |
| Hotspot non visibile | Firmware non in modalità portale (controllare la seriale); telefono che filtra le reti a 2,4 GHz |
| La pagina non si apre da sola | Comportamento del telefono: usare `http://192.168.4.1` |
| Il telefono si stacca dopo "Salva e collega" | Cambio di canale (§5.4.7): ricollegarsi, oppure leggere l'esito sul display |
| "Rete non trovata" con la rete giusta | Rete solo a 5 GHz (l'ESP32 usa solo i 2,4 GHz); segnale troppo debole |
| Errore HTTPS con DNS riuscito | Certificato o bundle mancante; ora del dispositivo non necessaria per questa prova ma da annotare; filtro del router |
| Il display mostra ancora le istruzioni dopo lo spegnimento | Violazione del §6: segnalare come bug |

## 10. Limiti noti e decisioni rinviate

- **Password in chiaro nella flash**: limite accettato nel prototipo (21/11/2026). La cifratura delle credenziali è da approfondire nella progettazione del prodotto: sull'ESP32 classico richiede la cifratura della flash, che brucia eFuse in modo irreversibile; va valutata con i vincoli della GPL-3.0 sulla possibilità di installare firmware modificati.
- **Nessun rilevamento USB/batteria** (deciso il 21/11/2026): la D32 non lo offre senza modifiche hardware; il portale usa il conto alla rovescia sull'inattività in ogni caso.
- **QR code** per collegarsi all'hotspot: tra i "Nice to have".

## 11. Collaudo al banco

Prova del 21/11/2026, eseguita da Flavio Gambardella con la guida di Claude Code. Firmware v0.2.0 con la tabella delle partizioni `min_spiffs.csv`. Ordine dei casi: 5, 3, 4, 7 con l'inattività a 2 minuti; poi 9, 6, 8 con l'inattività a 5 minuti. Banco: LOLIN D32 (ESP32-D0WD-V3 rev. 3.1, MAC `08:D1:F9:FD:03:60`, hotspot `Almanacco-0360`), batteria scollegata, alimentazione USB. Rete di casa: router 4G TP-Link `TP-Link_C68A`, canale 1, segnale tra -53 e -56 dBm. Telefono: iPhone. Refresh completo del display: 3340-3341 ms in tutte le schermate.

| Caso §8 | Esito | Riga riassuntiva della seriale / note |
| --- | --- | --- |
| 1. Avvio dopo erase | OK | Schermata 1 e hotspot protetto da password visibili. La riga `Nessuna rete salvata` non è stata catturata: il monitor seriale si è aperto dopo l'avvio |
| 2. Pagina | OK | Aperta da sola sull'iPhone; testi in italiano; 2 reti con il segnale a parole e in dBm |
| 3. Password errata | OK | `Connettivita': ERRORE al passo associazione, password errata (assoc 3368 ms, totale 3370 ms)` (codice WiFi 15); niente salvato |
| 4. Rete inesistente | OK | `Connettivita': ERRORE al passo associazione, rete non trovata (assoc 2869 ms, totale 2870 ms)` (codice WiFi 201); niente salvato |
| 5. Dati giusti | OK | `Connettivita': OK (assoc 367 ms, IP 1530 ms, DNS 188 ms, HTTPS 2564 ms, totale 4656 ms)`; pagina con "Collegamento in corso…", esito, tempi e conto alla rovescia; schermata 2 con `Internet: OK` |
| 6. Internet assente | OK | Dati mobili del router 4G disattivati dal suo pannello (l'hotspot dell'iPhone non si attiva con i dati spenti). `Connettivita': ERRORE al passo DNS, nome non risolto (assoc 369 ms, IP 1528 ms, DNS 5003 ms, totale 6906 ms)`; credenziali salvate; pagina "Rete salvata, ma internet non risponde"; schermata 2 con `Internet: errore (DNS)` |
| 7. Rete salvata, nessuna attività | OK | Con l'inattività a 2 minuti: `Connettivita': OK (assoc 358 ms, IP 1530 ms, DNS 196 ms, HTTPS 3703 ms, totale 5799 ms)`; i casi 3 e 4 fatti prima non avevano toccato la rete salvata |
| 8. Nessuna rete, nessuna attività | OK | Con l'inattività a 5 minuti: `Hotspot spento: inattivita'`, nessuna prova, schermata 3 |
| 9. Pagina aperta | OK | L'hotspot non si è spento dopo 5 minuti (conto tra 281 e 300 s); spento al tetto di 15 minuti, poi prova della rete salvata: `Connettivita': OK (assoc 391 ms, IP 1537 ms, DNS 112 ms, HTTPS 2156 ms, totale 4208 ms)` |
| 10. Password mai in seriale | OK | Non compare in nessuna delle seriali registrate |
| 11. Stacco dell'USB | OK | Dopo il caso 8 la schermata 3 è rimasta sul display |

**Osservazioni**

- **Inattività da 2 a 5 minuti**: alla prova da utente 2 minuti "mettono ansia". Costante `AP_IDLE_TIMEOUT_MS` aggiornata, specifica e README di conseguenza.
- **Cambio di canale (§5.4.7) non verificato**: il router è sul canale 1, lo stesso di partenza dell'hotspot, quindi il telefono non si è mai staccato dopo "Salva e collega". Da riprovare con un router su un altro canale.
- **Tempi del passo HTTPS** tra 2156 e 3703 ms: è il passo più lungo e più variabile, da misurare più volte per la stima dei consumi (v0.3).
- **Seriale durante il tetto massimo**: negli ultimi minuti la riga dice ancora `si spegne tra N s senza attivita'` anche se a decidere è il tetto. È il testo richiesto dal §5.3; eventuale miglioria in una revisione futura.
- **Avviso di esptool sul quarzo** (`Detected crystal freq 41.01 MHz`): comparso in un solo caricamento su quattro, poi sempre 40 MHz. Imprecisione della stima di esptool; WiFi e seriale senza problemi.

## 12. Revisioni

| Versione | Data | Modifica |
| --- | --- | --- |
| 0.2.0 | 21/11/2026 | Prima stesura |
| 0.2.0 | 21/11/2026 | §2: tabella delle partizioni `min_spiffs.csv` (decisa durante l'implementazione) |
| 0.2.0 | 21/11/2026 | §5.3, §6, §8: inattività dell'hotspot da 2 a 5 minuti, dopo la prima prova al banco (2 minuti mettono ansia) |

---