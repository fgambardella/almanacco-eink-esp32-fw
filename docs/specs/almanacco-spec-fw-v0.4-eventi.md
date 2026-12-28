# Almanacco firmware: specifica v0.4 "Eventi del giorno"

*Versione 0.4.0 · 27 dicembre 2026 · Autore della specifica: Flavio Gambardella con Claude · Licenza del firmware e dello script: GPL-3.0-or-later*

Questa specifica descrive **solo il comportamento** della v0.4, composta da due parti: uno **script Google** e il **firmware** che lo interroga. Parte dal firmware v0.3.1 (specifica `claude/almanacco-spec-fw-v0.3.1-ntp-puntualita.md`). Tutto ciò che qui non è detto resta come nella v0.3.1. Va implementata in una sessione di Claude Code nuova, seguendo le regole del §0.

---

## 0. Regole clean room per chi implementa

1. Valgono tutte le regole del §0 delle specifiche precedenti: **non cercare, aprire, clonare né citare** il progetto `kristiantm/eink-family-calendar-esp32`, il suo Google Script, il suo tutorial su Instructables o altri progetti di "e-ink family calendar". La regola vale **anche per lo script Google**.
2. **Fonti ammesse**, in aggiunta a quelle delle versioni precedenti: documentazione ufficiale di Google Apps Script (app web, Content service, `CalendarApp`, `PropertiesService`, `ScriptApp`, `Utilities`, manifest, autorizzazioni, quote); documentazione ufficiale di ArduinoJson; documentazione ed esempi ufficiali di Arduino-ESP32 per `HTTPClient` e `NetworkClientSecure`; MDN per JavaScript.
3. **Una sola libreria esterna nuova**: ArduinoJson (licenza MIT), ultima versione stabile 7.x, fissata esattamente in `platformio.ini`. Nessun'altra.
4. Ogni fonte consultata va annotata in `PROVENANCE.md`.
5. Se manca un dettaglio, **chiedere a Flavio**, non dedurlo da progetti simili.
6. Commenti nel codice, script compreso, **in italiano**, spiegando il perché dei passaggi legati a sicurezza, date, reindirizzamento e memoria.

## 1. Obiettivo

- Uno script nell'account Google di Flavio (Gmail personale) restituisce gli eventi di un giorno, da uno o più calendari, a chi conosce la chiave.
- La cornice li chiede a ogni risveglio, per la data dell'**ora piena di riferimento**, e li elenca sulla schermata di prova.
- Il collegamento si configura incollando un **codice unico** nella pagina della cornice.

**Fuori dallo scopo**: meteo (v0.5); schermata della giornata, font con lettere accentate e zona sicura (v0.6); conservazione degli ultimi eventi validi dopo un errore (task 9); distinzione degli eventi per calendario o persona; descrizione e luogo degli eventi; foglio Google modello; `clasp`; lettura diretta dei file ICS; nuovi tentativi dopo un errore.

## 2. Hardware e toolchain

Invariati: LOLIN D32 via USB, batteria scollegata, tre ambienti (`lolin_d32`, `lolin_d32_fast`, `lolin_d32_clear`), stesse versioni fissate, tabella `min_spiffs.csv`. Annotare l'occupazione della flash (69,3 % dopo la v0.3.1). L'aggiunta di ArduinoJson comporta uno scaricamento sul computer: chiedere conferma a Flavio prima.

---

# Parte A. Script Google

## 3. Script

### 3.1 File e pubblicazione

Cartella `google-script/` nello stesso repository:

| File | Contenuto |
| --- | --- |
| `Codice.gs` | Lo script, in un solo file da incollare |
| `appsscript.json` | Manifest: fuso `Europe/Rome`, runtime V8, app web eseguita come il proprietario e accessibile a chiunque anche senza account, autorizzazione al calendario in **sola lettura** |
| `README.md` | Guida passo passo in italiano (§3.6) |

- **Autorizzazioni**: dichiarare nel manifest solo quelle necessarie. Verificare sulla documentazione che le funzioni usate accettino `calendar.readonly`; se una richiede di più, chiedere a Flavio prima di allargare i permessi.
- Nessun segreto nel repository: né chiave, né URL pubblicato, né identificativi dei calendari.

### 3.2 Proprietà dello script

| Proprietà | Contenuto | Se manca |
| --- | --- | --- |
| `CHIAVE` | 32 caratteri esadecimali minuscoli | Ogni richiesta è rifiutata |
| `CALENDARI` | Identificativi separati da virgola; spazi ignorati | Solo il calendario principale |
| `URL_APP` | URL pubblicato che finisce con `/exec`, inserito a mano | Si usa quello fornito da Google (§3.3) |

Si leggono a ogni richiesta: per cambiarle non serve ripubblicare lo script.

### 3.3 Funzioni eseguite a mano dall'editor

- **`configura`**:
  1. se `CHIAVE` manca, la genera e la salva; se esiste, **non la cambia**;
  2. stampa nel registro l'elenco dei calendari dell'account con nome, identificativo e `[attivo]` oppure `[ - ]`; segnala gli identificativi in `CALENDARI` che non corrispondono a nulla;
  3. stampa il **codice unico**: `<URL che finisce con /exec>#<chiave>`.
  - L'URL è quello di `URL_APP`, se presente; altrimenti quello restituito da Google, **solo se finisce con `/exec`**. Se è assente o è quello di sviluppo (`/dev`), non stampa alcun codice e spiega come compilare `URL_APP`. Chi implementa non può dare per scontato che l'URL restituito dall'editor sia quello giusto: si verifica al collaudo (§9, caso 2).
- **`nuovaChiave`**: sostituisce la chiave, avverte che il codice precedente non vale più e stampa il nuovo codice unico.
- **`provaOggi`**: stampa la risposta che la cornice riceverebbe per oggi, senza passare dalla rete.
- **`verifica`**: verifiche automatiche (§8.2).

**Generazione della chiave**: non usare `Math.random`. Ricavarla da `Utilities.getUuid()`, per esempio con lo SHA-256 di due UUID concatenati, troncato a 32 cifre esadecimali.

Le altre funzioni sono private (nome con `_` finale), così il menu dell'editor mostra solo quelle utili.

### 3.4 Richiesta e risposta

**Richiesta**: `POST` con corpo JSON. La chiave sta nel corpo, mai nell'URL.
```json
{"v":1,"chiave":"<32 caratteri>","data":"2026-12-28"}
```
`data` è facoltativa: se manca, vale il giorno corrente nel fuso `Europe/Rome`.

**Risposta riuscita**:
```json
{"v":1,"ok":true,"data":"2026-12-28","totale":3,"ignorati":0,"eventi":[
  {"t":"Compleanno di Niccolò","g":true,"i":null,"f":null},
  {"t":"Trasferta","g":false,"i":null,"f":"11:00"},
  {"t":"Dentista","g":false,"i":"15:30","f":"16:15"}
]}
```

| Campo | Significato |
| --- | --- |
| `v` | Versione del formato |
| `data` | Giorno a cui si riferiscono gli eventi |
| `totale` | Eventi del giorno prima del taglio a 20 |
| `ignorati` | Calendari in `CALENDARI` che non si sono potuti leggere |
| `t` | Titolo |
| `g` | Tutto il giorno; in questo caso `i` e `f` sono `null` |
| `i`, `f` | Inizio e fine `HH:MM`, ora italiana. `i` è `null` se l'evento è cominciato in un giorno precedente, `f` è `null` se finisce in un giorno successivo |

**Risposta di errore**: `{"v":1,"ok":false,"errore":"<codice>"}`, con codice:

| Codice | Causa |
| --- | --- |
| `chiave` | Chiave mancante, errata o non ancora generata. Un solo codice per i tre casi |
| `richiesta` | Corpo assente, JSON non valido, versione sconosciuta |
| `data` | Data non valida o inesistente (per esempio `2026-02-30`) |
| `metodo` | Richiesta `GET`. Serve anche a controllare dal browser che l'app sia pubblicata |
| `interno` | Qualunque altro errore, compreso nessun calendario leggibile. Il dettaglio va solo nel registro di Google |

- La chiave si controlla **prima** di validare la data e di leggere il calendario.
- L'esito sta nel JSON e non nel codice HTTP, perché il Content service non offre un modo documentato per sceglierlo.
- `doPost` non scrive mai nel registro la chiave né i titoli.

### 3.5 Regole sugli eventi

- **Giorno**: da mezzanotte a mezzanotte in `Europe/Rome`, calcolata sul calendario e non come "+24 ore" (il 28/03/2027 dura 23 ore, il 31/10/2027 ne dura 25).
- Entrano gli eventi che si sovrappongono al giorno, **anche se già conclusi**: a nasconderli è la cornice (§6). Un evento che finisce esattamente alle 00:00 del giorno **non** entra. Uno che finisce alla mezzanotte successiva ha `f` = `24:00`. Un evento di durata zero entra se comincia nel giorno.
- Un evento **tutto il giorno** vale per le date indicate nel calendario, qualunque sia il fuso del calendario; la data finale di Google è esclusa.
- **Ricorrenze**: le risolve Google.
- **Esclusi** gli inviti rifiutati dal proprietario. Quelli senza risposta o "forse" restano.
- **Duplicati**: lo stesso evento presente in più calendari attivi (stesso identificativo e stesso inizio) compare una volta.
- **Titoli**: normalizzati in Unicode NFC (le lettere accentate diventano un solo carattere), accenti ed emoji conservati, a capo e caratteri di controllo sostituiti da uno spazio, massimo 80 caratteri Unicode con `…` finale se tagliati. Titolo vuoto: `(senza titolo)`.
- **Ordine**: prima quelli di tutto il giorno, poi quelli già in corso dal giorno precedente, poi per inizio, fine e titolo. Massimo **20** dopo l'ordinamento.
- Descrizione, luogo, partecipanti e nome del calendario non escono mai dallo script.

### 3.6 Guida (`google-script/README.md`)

Scritta per chi non ha mai usato Apps Script, senza affidarsi ai colori per indicare pulsanti o voci:

1. creare il progetto, incollare `Codice.gs`, rendere visibile il manifest nelle impostazioni e incollare `appsscript.json`;
2. pubblicare come app web, eseguita come sé stessi, accesso "Chiunque";
3. autorizzare. Spiegare l'eventuale avviso di app non verificata: compare perché lo script è personale, e si prosegue solo perché il codice è il proprio;
4. inserire l'URL pubblicato nella proprietà `URL_APP` (al collaudo Google non l'ha fornito dall'editor), eseguire `configura` e copiare il codice unico, da trattare **come una password**: chi lo possiede legge gli eventi;
5. aggiungere calendari con `CALENDARI`;
6. aggiornare lo script creando una **nuova versione dello stesso deployment**: un deployment nuovo avrebbe un altro URL;
7. cambiare la chiave, revocare l'accesso, risolvere i problemi comuni.

---

# Parte B. Firmware

## 4. Impostazioni salvate

- Campi nuovi: `cal_url` (URL senza `#` e chiave) e `cal_key` (chiave). Versione dello schema incrementata; rete e password dell'hotspot esistenti **si conservano**.
- Sono presenti entrambi o nessuno. Uno solo dei due vale come collegamento assente e si segnala in seriale.
- Salvati in chiaro nella flash, come la password del WiFi (limite accettato nel prototipo).
- **Codice unico valido**: spazi e a capo ai bordi eliminati; `https`, host esattamente `script.google.com`, percorso che comincia con `/macros/s/` e finisce con `/exec`, un solo `#`, chiave di 32 cifre esadecimali minuscole, lunghezza totale entro 300 caratteri (costante).

## 5. Comportamento

### 5.1 Pagina di configurazione

Nuova sezione **"Calendario"**, dopo quella del WiFi:
- stato: "Calendario collegato" oppure "Calendario non collegato";
- campo **"Codice di collegamento"**. Se è vuoto, il collegamento salvato resta com'è;
- se c'è un collegamento salvato, casella "Rimuovi il collegamento al calendario". La rimozione ha effetto solo se la prova del WiFi riesce; codice nuovo e casella insieme sono rifiutati con un messaggio;
- istruzioni brevi: il codice si prepara prima, dal computer; i passaggi in quattro righe; l'indirizzo della guida nel repository GitHub, come testo da ricopiare, perché il telefono collegato all'hotspot può non avere internet.

**Il collegamento è facoltativo, la chiave no**: si può salvare solo il WiFi, ma un URL senza chiave è rifiutato. Si può anche aggiungere o cambiare solo il codice, con la rete già salvata, senza riscrivere la password del WiFi.

Messaggi per un codice non valido, mostrati prima di provare la rete:

| Caso | Messaggio |
| --- | --- |
| Manca `#` o la chiave | "Manca la chiave. Copia tutto il codice stampato da configura." |
| URL che finisce con `/dev` | "Questo è l'indirizzo di prova. Serve quello che finisce con /exec." |
| Altro, compresa una chiave di lunghezza sbagliata | "Codice non valido. Copialo di nuovo dal registro di Google." |

La cornice **non invia mai** alla pagina il codice, l'URL o la chiave salvati, nemmeno mascherati.

### 5.2 Prova dopo "Salva e collega"

1. Associazione, indirizzo IP e DNS come oggi. Le credenziali WiFi si salvano con la regola attuale (v0.2, §5.4.4), indipendentemente dal calendario.
2. Passo 4:
   - con un codice nuovo o già salvato: richiesta degli eventi (§5.4) **senza data**, perché in quel momento l'ora può non essere sincronizzata;
   - senza collegamento: `generate_204`, come oggi.
3. Esito nella pagina: "Calendario collegato. Eventi di oggi: N", oppure l'errore in italiano chiaro.

**Quando si salva un codice nuovo:**

| Esito | Si salva | Motivo |
| --- | --- | --- |
| Riuscita | Sì | |
| DNS, connessione, tempo scaduto, HTTP 429 o 5xx, `interno` | Sì, con avviso | Il codice può essere giusto: dipende dalla rete o da Google |
| `chiave`, accesso negato, HTTP 404, altri errori HTTP, risposta non valida | No | Il codice o la pubblicazione sono sbagliati |

Se la prova del WiFi fallisce, il codice nuovo non è stato provato e non si salva.

**Hotspot dopo un errore degli eventi:**
- se Google rifiuta il codice, nuovo o già salvato, l'hotspot **resta aperto** per correggerlo, entro i limiti di 5 e 15 minuti;
- se l'errore è passeggero (seconda riga della tabella), si spegne dopo 10 s come per una configurazione riuscita.

Se il codice nuovo non si salva, resta quello precedente. La stessa prova si fa alla chiusura del portale per inattività o tetto, usando il collegamento salvato. Alla chiusura per configurazione completata si riusa l'esito appena ottenuto, senza una seconda richiesta.

### 5.3 Ciclo orario

L'ordine diventa:

1. associazione, IP, DNS;
2. NTP, solo se il DNS è riuscito;
3. **controllo dell'anticipo** dopo l'NTP (v0.3.1, §5.4). Se segue un breve sonno: radio spenta subito, **nessuna richiesta** degli eventi, nessun refresh;
4. se il collegamento c'è e il DNS è riuscito: richiesta degli eventi, anche se l'NTP è fallito;
5. WiFi spento, statistiche, refresh, deep sleep.

- La prova `generate_204` **esce dal ciclo orario**, anche senza collegamento.
- **Data richiesta**: quella locale dell'ora piena di riferimento, mai quella dell'orologio al momento della richiesta. Se l'ora non è mai stata sincronizzata e il riferimento manca, si invia la richiesta senza data.
- Se la data è stata inviata, una risposta con `data` diversa si scarta (`data diversa`).

**Aggiornamento riuscito.** Con il collegamento configurato, un aggiornamento è riuscito quando arrivano eventi validi; l'orario di "Aggiornato alle" è quello della ricezione, dall'ora interna. Senza collegamento resta la regola della v0.3 (sincronizzazione dell'ora). Il contatore dei falliti segue la stessa definizione. Calcolo del sonno e deriva continuano a dipendere solo dall'ora e non dagli eventi.

### 5.4 Richiesta degli eventi

1. Connessione HTTPS a `script.google.com` con **verifica del certificato** (bundle del core; `setInsecure` vietato) e `POST` del §3.4.
2. Google risponde con un reindirizzamento a un indirizzo monouso. Si segue **a mano e una volta sola**, con queste regole:
   - la destinazione è `https` e l'host è **esattamente** `script.googleusercontent.com`;
   - richiesta `GET`, senza corpo e **senza la chiave**;
   - la prima connessione si chiude prima di aprire la seconda, per non tenere due sessioni TLS in memoria;
   - destinazione `accounts.google.com`: errore `accesso negato` (app non pubblicata per "Chiunque"). Qualunque altra: `risposta non valida`.
3. Se la prima risposta è già `200` con un JSON valido, si accetta senza seconda richiesta.
4. Corpo massimo 16 KB (costante), controllato durante la lettura anche se la dimensione non è dichiarata. Il codice deve gestire le risposte a blocchi (chunked).
5. Un corpo che non è JSON, per esempio una pagina HTML di Google con codice 200, è `risposta non valida`.
6. Si controllano `v`, `ok`, tipi e limiti di ogni campo. Un solo evento malformato rende non valida l'intera risposta: meglio un errore visibile di un impegno mancante.
7. **Tempo massimo complessivo 20 s** (costante), reindirizzamento compreso. Nessun nuovo tentativo.

**Errori**, con testi ASCII per seriale e display: `connessione`, `tempo scaduto`, `accesso negato`, `chiave errata`, `HTTP <codice>`, `risposta non valida`, `data diversa`, `errore dello script`. Se la radio o il DNS sono falliti, la richiesta non si tenta e resta l'errore di quel passo.

### 5.5 Modulo della fonte degli eventi

Il resto del firmware conosce solo un'interfaccia generica (nome suggerito `event_source`): data facoltativa in ingresso; esito, misure e lista degli eventi in uscita. Il codice legato a Google sta in un modulo separato, sostituibile.

Formato interno fisso: data; totale; numero di eventi presenti (0-20); per ogni evento titolo UTF-8, "tutto il giorno", inizio e fine in minuti dalla mezzanotte (0-1440), con un valore riservato per "comincia prima" e "finisce dopo". Nessun tipo di ArduinoJson fuori dal modulo di Google.

Con 20 titoli da 80 caratteri, fino a 4 byte ciascuno, la lista può occupare circa 6,5 KB: non va messa sullo stack.

### 5.6 Seriale e statistiche

Esempio:
```
Eventi: richiesta per il 2026-12-28
Eventi: script <a> ms, risposta <b> ms, totale <c> ms, <n> byte, memoria libera minima <m> KB
Eventi: OK, 3 su 3, calendari ignorati 0
  tutto il giorno  Compleanno di Niccolò
  ...-11:00        Trasferta
  15:30-16:15      Dentista
```

- "Script" va dalla connessione al reindirizzamento, esecuzione dello script compresa; "risposta" copre la seconda connessione.
- I titoli si stampano in UTF-8, come eccezione alla regola delle righe ASCII: è qui che si verificano gli accenti.
- **Non compaiono mai**: chiave, codice unico, URL dello script, indirizzo monouso, password. All'avvio solo `Calendario: collegato` oppure `Calendario: non collegato`.
- Statistiche in memoria RTC: i tempi "script", "risposta" e "totale" sostituiscono quello di `HTTPS`. Il marcatore di validità della memoria RTC cambia, perché cambia la struttura.
- La riga riassuntiva del risveglio aggiunge `eventi OK (3) <c> ms` oppure `eventi ERRORE (<motivo>)`.

## 6. Schermate del display

Orientamento, bordo e soli caratteri ASCII invariati fino alla v0.6. Nei titoli ogni carattere non ASCII diventa **un** `?` (uno per carattere, non per byte).

**Schermata 2, "Esito"**: riga in più, `Calendario: OK, N eventi oggi`, `Calendario: errore (<motivo>)` oppure `Calendario: non collegato`. Con il calendario collegato, la riga `Internet` è OK se almeno una connessione sicura a Google è riuscita, anche se poi gli eventi sono falliti.

**Schermata 4, "Prova degli eventi"**, testi indicativi:
```
Almanacco v0.4

Aggiornato alle 08:00
Lun 28/12/2026

Tutto il giorno  Compleanno di Niccol?
fino alle 11:00  Trasferta
15:30-16:15      Dentista

Risvegli: 12 (falliti: 1)
Radio accesa: <x> s
Deriva stimata: +1,1 %
Prossimo aggiornamento: 09:00
```

- La data è quella degli eventi mostrati.
- **Eventi conclusi nascosti**: non si mostra un evento con orario finito prima dell'ora piena di riferimento o esattamente a quell'ora. Alle 11:00 un impegno 09:00-10:00 o 10:00-11:00 sparisce, uno 09:00-12:00 resta perché è in corso. Gli eventi di tutto il giorno e quelli che finiscono in un giorno successivo restano sempre. Un evento di durata zero si nasconde solo se comincia prima dell'ora di riferimento. Se l'ora di riferimento manca, non si nasconde nulla. Il filtro sta nel firmware e non nello script, perché è una scelta di visualizzazione e non dipende dalla fonte degli eventi. La seriale stampa comunque tutti gli eventi, con `(concluso)` accanto a quelli nascosti.
- Al massimo 8 eventi (costante) tra quelli rimasti, poi `... e altri N`, dove N è `totale` meno i conclusi e i mostrati. Titoli tagliati alla larghezza disponibile.
- Evento che comincia oggi e finisce dopo: `dalle HH:MM`. In corso per tutta la giornata: `Tutto il giorno`.
- Nessun evento nella giornata: `Nessun evento oggi`. Eventi presenti ma tutti conclusi: `Nessun altro evento oggi`.
- Calendari non letti: `Attenzione: N calendari non letti`.
- **Dopo un errore**: nessun elenco e mai `Nessun evento oggi`. Compaiono `Eventi non disponibili`, l'ultimo aggiornamento riuscito con la **sua** data e `Ultimo tentativo HH:MM: errore (<motivo>)`.
- Dopo un errore, se dal RESET non è mai riuscito un aggiornamento: `Mai aggiornato` al posto dell'ultimo aggiornamento.
- Eventi ricevuti ma ora mai sincronizzata: `Ora non disponibile` al posto di `Aggiornato alle`, seguito dalla data ricevuta e dagli eventi.
- Senza collegamento: `Calendario non collegato`; il resto come nella v0.3.1.

## 7. Struttura del codice

- Moduli nuovi, nomi suggeriti: `event_source.h` (interfaccia e formato interno), `event_source_google.h/.cpp` (richiesta, reindirizzamento, interpretazione), `calendar_code.h/.cpp` (validazione del codice unico).
- Interpretazione della risposta, validazione del codice, controllo della destinazione, scelta della data, filtro degli eventi conclusi e conversione dei titoli in ASCII sono **funzioni pure**, provate dalle verifiche del §8.1.
- La prova di connettività si divide, così il ciclo può fermarsi al DNS.
- Costanti nuove nello stesso file di configurazione, con il motivo in commento.
- Intestazioni SPDX anche nello script. Versione `v0.4.0`, intestazione seriale `Almanacco firmware v0.4.0 eventi`.

## 8. Verifiche automatiche

### 8.1 Firmware (solo `lolin_d32_fast`, all'avvio dal portale)

Restano tutte quelle della v0.3.1. Casi nuovi:

| Caso | Atteso |
| --- | --- |
| Riferimento 28/12/2026 00:00, orologio 27/12/2026 23:59:52 | Data richiesta `2026-12-28` |
| Riferimento 28/12/2026 23:00, orologio 23:00:35 | Data richiesta `2026-12-28` |
| Codice unico valido, con spazi e a capo ai bordi | Accettato, URL e chiave separati |
| Senza `#`; chiave di 31 caratteri; URL `/dev`; `http`; host `script.google.com.example.org` | Tutti rifiutati, con il messaggio giusto |
| Destinazione `https://script.googleusercontent.com/...` | Accettata |
| Destinazione `http`; host `script.googleusercontent.com.example.org` | Rifiutate |
| Destinazione `https://accounts.google.com/...` | `accesso negato` |
| Risposta di esempio del §3.4 | 3 eventi, orari e assenze corretti |
| Risposta con zero eventi | Riuscita, lista vuota |
| `totale` 23 con 20 eventi | 20 presenti, totale 23 |
| `f` = `24:00` | 1440 minuti |
| Errore `chiave` | `chiave errata` |
| Pagina HTML; JSON troncato; versione 2; 21 eventi; orario `25:00` | `risposta non valida` |
| Data della risposta diversa da quella richiesta | `data diversa` |
| Titolo `Perché Niccolò` per il display | `Perch? Niccol?` |
| Riferimento 11:00; eventi 09:00-10:00, 10:00-11:00, 09:00-12:00, 11:00-12:00, 15:30-16:15 | Nascosti i primi due, mostrati gli altri tre |
| Riferimento 11:00; evento tutto il giorno, evento 09:00 che finisce domani, evento `f` = `24:00` | Tutti mostrati |
| Riferimento 11:00; eventi di durata zero alle 10:30 e alle 11:00 | Nascosto il primo, mostrato il secondo |
| Riferimento 23:00; un solo evento 09:00-10:00 | `Nessun altro evento oggi` |

### 8.2 Script (funzione `verifica`, con eventi finti)

- Durata del giorno: 24 ore il 28/12/2026, 23 il 28/03/2027, 25 il 31/10/2027.
- Evento a cavallo della mezzanotte, visto dal primo e dal secondo giorno.
- Evento che finisce alle 00:00 del giorno: escluso. Che finisce alla mezzanotte successiva: `24:00`.
- Evento tutto il giorno di tre giorni: presente nei tre giorni, assente nel quarto.
- Invito rifiutato escluso; duplicato eliminato; ordine corretto; taglio a 20 con `totale` giusto.
- Titolo con accento scomposto, a capo, emoji, vuoto e di 100 caratteri.
- Chiave mancante, errata e non generata: sempre `chiave`. Data inesistente: `data`.

Riga finale in entrambi i casi: `Verifiche: N OK, M ERRORE`. Chi implementa può aggiungere casi, non toglierne.

## 9. Criteri di accettazione

**Verificabili da chi implementa:**
- Tre ambienti compilati senza errori né warning nel codice del progetto; flash annotata.
- Nessun `setInsecure`; ArduinoJson unica libreria aggiunta.
- Nessun segreto nel repository, nella seriale, sul display o nelle risposte della pagina (verifica sul codice).
- README, guida dello script, `PROVENANCE.md` e versione aggiornati.

**Verificabili da Flavio al banco**, con `lolin_d32_fast` e un calendario Google dedicato, "Prova Almanacco":

1. **Verifiche automatiche** del firmware e dello script: tutte `OK`.
2. **`configura`**: stampa calendari e codice unico con URL `/exec`. Annotare se l'URL è arrivato da solo o se è servito `URL_APP`. Rieseguita, stampa la stessa chiave.
3. **Codici sbagliati** nella pagina: senza chiave, con `/dev`, con un carattere della chiave cambiato. Messaggio giusto, niente salvato.
4. **Codice giusto**: "Calendario collegato. Eventi di oggi: N"; il WiFi già salvato non va riscritto.
5. **Eventi di prova**: titolo con accenti, ricorrente, tutto il giorno, a cavallo della mezzanotte. Corretti in seriale; sul display `?` al posto degli accenti.
6. **Due calendari** attivi: lista unica e ordinata, senza ripubblicare lo script né toccare la cornice.
7. **Eventi conclusi e giornata vuota**: un evento che finisce tra pochi minuti sparisce al primo aggiornamento successivo alla fine; finiti tutti, `Nessun altro evento oggi`; senza eventi nella giornata, `Nessun evento oggi`.
8. **Ciclo**: almeno 10 risvegli riusciti. Annotare minimo, media e massimo di "script", "risposta", "totale" e radio accesa, da confrontare con i 3,3-3,9 s della v0.3.1. Non c'è una soglia: è la misura che serve.
9. **Chiave cambiata a ciclo avviato** (`nuovaChiave`): `errore (chiave errata)`, `Eventi non disponibili`, ciclo regolare. Dopo RESET e nuovo codice, tutto torna OK.
10. **Segreti**: password, chiave e identificativo dello script assenti dal registro della seriale (ricerca fatta da Flavio).
11. **Stacco dell'USB**: resta l'ultima schermata, coerente.

## 10. Procedura di prova passo passo (per Flavio)

1. Creare in Google Calendar il calendario "Prova Almanacco" e gli eventi del caso 5. Usare solo questo evita di avere impegni reali nei registri.
2. Seguire `google-script/README.md` fino a `configura`; mettere in `CALENDARI` l'identificativo di "Prova Almanacco". Eseguire `verifica` e `provaOggi`.
3. Cablaggio invariato, batteria scollegata, D32 via USB. Caricare **senza erase**: `pio run -e lolin_d32_fast -t upload`.
4. Aprire `pio device monitor --filter time --filter log2file` e premere RESET.
5. Portare il codice sul telefono prima di collegarsi all'hotspot, oppure aprire la pagina dal computer. Il portale si chiude comunque dopo 15 minuti.
6. Casi nell'ordine: 1, 2, 3, 4, 5, 8, 6, 7, 9, 10, 11.
7. Alla fine, mettere in `CALENDARI` i calendari veri. Se il display resta inutilizzato a lungo: `pio run -e lolin_d32_clear -t upload`.

| Sintomo | Cause probabili |
| --- | --- |
| `accesso negato` | App pubblicata solo per sé stessi: scegliere "Chiunque" |
| `HTTP 404` | Deployment eliminato o URL incompleto |
| `chiave errata` | `configura` mai eseguita, chiave cambiata, codice copiato a metà |
| `risposta non valida` | Errore di Google o dello script: guardare le esecuzioni nell'editor |
| Modifiche allo script senza effetto | Manca la nuova versione dello stesso deployment |
| Calendario non letto | Identificativo errato o calendario non più condiviso |

## 11. Limiti noti e decisioni rinviate

- **Radio accesa più a lungo**: due connessioni HTTPS e l'esecuzione dello script al posto di `generate_204`. L'aumento non è noto; incide sull'autonomia e va misurato qui.
- **La chiave è l'unica protezione** degli eventi: l'app è raggiungibile da chiunque conosca l'URL. In caso di dubbio, `nuovaChiave`.
- **Eventi vecchi dopo un errore** (task 9): la lista completa può occupare circa 6,5 KB, troppo per stare comodamente nella memoria RTC lenta da 8 KB insieme al resto. Al task 9 si sceglie tra lista ridotta, NVS o nessun refresh dopo un errore.
- **Dipendenza da Google**: formato del reindirizzamento, tempi e quote possono cambiare senza preavviso.
- **Mezzanotte**: coperta dalle verifiche automatiche; il ciclo reale si osserva nel rodaggio (task 22).
- **Internet assente, router spento, RESET a ciclo avviato**: sempre nel collaudo finale della 1.0 (task 4), dove si controlla anche che la richiesta degli eventi non venga tentata.
- **Prodotto**: la preparazione dello script non è adatta a un utente non tecnico. Il foglio Google modello è tra i "Nice to have". L'accesso a Google direttamente dalla cornice, con un codice da digitare sul telefono, non è possibile: Google non ammette Calendar in quel flusso (verificato il 27/12/2026).

## 12. Collaudo al banco

Prova del 27/12/2026 (18:29-19:36), eseguita da Flavio Gambardella con la guida di Claude Code, che ha letto il registro della seriale. Firmware v0.4.0, ambiente `lolin_d32_fast`, caricato senza erase. Hardware come nella v0.3.1: LOLIN D32 alimentata da USB, batteria scollegata, router `TP-Link_C68A`, canale 1. Registro: `logs/device-monitor-261227-182939.log` (non nel repository).

| Caso §9 | Esito | Note |
| --- | --- | --- |
| 1. Verifiche automatiche | OK | Firmware: `Verifiche: 125 OK, 0 ERRORE` sulla scheda. Script: `verifica` con 0 ERRORE (riferito da Flavio) |
| 2. `configura` | OK | L'URL **non** è arrivato da solo: è servita la proprietà `URL_APP`. Rieseguita, stampa lo stesso codice |
| 3. Codici sbagliati | OK | Senza chiave e con `/dev`: messaggi giusti, senza provare la rete. Una cifra della chiave cambiata: `chiave errata`, codice non salvato, hotspot rimasto aperto |
| 4. Codice giusto | OK | Collegamento salvato, WiFi non riscritto |
| 5. Eventi di prova | OK | Accenti corretti in seriale, un `?` ciascuno sul display; ricorrente e tutto il giorno corretti. A cavallo della mezzanotte visto solo il primo giorno (`dalle 23:00`); il secondo è coperto dalle verifiche automatiche |
| 6. Due calendari | OK | 8 eventi in una lista unica e ordinata, senza ripubblicare lo script né toccare la cornice |
| 7. Eventi conclusi e giornata vuota | OK | Un evento finito alle 19:00 è sparito al risveglio delle 19:00, con `(concluso)` in seriale. Visti `Nessun evento oggi` e `Nessun altro evento oggi` |
| 8. Ciclo | OK | 26 risvegli riusciti su 29; i 3 falliti sono quelli voluti del caso 9. Nessun anticipo |
| 9. Chiave cambiata | OK | `Eventi non disponibili`, ultimo aggiornamento fermo alle 19:20, falliti in aumento, ciclo regolare. Dopo RESET il codice vecchio è rifiutato con l'hotspot aperto; con quello nuovo tutto torna OK |
| 10. Segreti | OK | Password di casa, chiave vecchia, chiave nuova e identificativo dello script: nessuno compare nel registro (ricerca fatta da Flavio) |
| 11. Stacco dell'USB | OK | Ultima schermata rimasta intatta |

**Misure (26 risvegli riusciti: minimo / media / massimo)**

| Grandezza | Un calendario, 0-6 eventi (20) | Due calendari, 8 eventi (6) | Tutti (26) |
| --- | --- | --- | --- |
| Script | 2,8 / 3,6 / 4,5 s | 4,8 / 5,2 / 5,4 s | 2,8 / 4,0 / 5,4 s |
| Risposta | 1,6 / 1,9 / 2,9 s | 1,6 / 1,8 / 2,2 s | 1,6 / 1,9 / 2,9 s |
| Totale eventi | 4,7 / 5,6 / 6,5 s | 6,6 / 7,0 / 7,2 s | 4,7 / 5,9 / 7,2 s |
| Radio accesa | 7,0 / 8,1 / 8,9 s | 9,0 / 9,4 / 9,7 s | 7,0 / 8,4 / 9,7 s |

Memoria libera minima: 85-86 KB nel ciclo, 51 KB con l'hotspot acceso. Ritardo sull'ora: da +1,0 a +2,6 s.

**Osservazioni**

- **Radio accesa**: più del doppio dei 3,3-3,9 s della v0.3.1.
- **Lettura dei calendari**: con la chiave sbagliata, cioè senza leggere i calendari, lo script impiega circa 2,4 s; con due calendari e 8 eventi circa 5,2 s. Non è separato il peso del numero di calendari da quello del numero di eventi. Possibile miglioria dello script: leggere titolo e stato dell'invito solo degli eventi di oggi.
- **Usabilità della pagina**: l'esito di "Mantieni questa rete" compariva in fondo, fuori dallo schermo. Corretto dopo il collaudo e provato solo in un browser, non sulla scheda.
- **Non provati**: risposta vicina al massimo di 20 eventi e 16 KB, ciclo reale a 60 minuti.

## 13. Revisioni

| Versione | Data | Modifica |
| --- | --- | --- |
| 0.4.0 | 27/12/2026 | Prima stesura |
| 0.4.0 | 27/12/2026 | Eventi conclusi nascosti sul display, con filtro nel firmware sull'ora piena di riferimento (§3.5, §6, §7, §8.1, §9 caso 7) |
| 0.4.0 | 27/12/2026 | Decisioni di Flavio durante l'implementazione: hotspot aperto se Google rifiuta il codice, nuovo o già salvato (§5.2); `Ora non disponibile` se gli eventi arrivano ma l'ora non è mai stata sincronizzata (§6). Collaudo al banco (§12) |
| 0.4.0 | 27/12/2026 | Riportate nel testo le decisioni della riga precedente (§5.2, §6). Confermate da Flavio le scelte dell'implementazione: rimozione del collegamento solo con il WiFi riuscito, codice nuovo non salvato se il WiFi fallisce, `Mai aggiornato`, riga `Internet` della schermata 2, messaggio per la chiave di lunghezza sbagliata (§5.1, §5.2, §6). `URL_APP` come passo normale della guida (§3.6). Nessun cambiamento al firmware |
