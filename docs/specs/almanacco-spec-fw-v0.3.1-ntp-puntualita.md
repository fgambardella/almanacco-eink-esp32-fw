# Almanacco firmware: specifica v0.3.1 "NTP nostro e risveglio dopo l'ora"

*Versione 0.3.1 · 14 dicembre 2026, rivista il 20 dicembre 2026 (§5.4, vedi §13) · collaudata il 20 dicembre 2026 (§12) · Autore della specifica: Flavio Gambardella con Claude · Licenza del firmware: GPL-3.0-or-later*

Questa specifica descrive **solo il comportamento** della v0.3.1. Parte dal firmware v0.3.0 (specifica `claude/almanacco-spec-fw-v0.3-ora-risveglio.md`, collaudata il 13-14/12/2026) e risolve le tre decisioni aperte nel suo §10. Tutto ciò che qui non è detto resta come nella v0.3.0. Va implementata in una sessione di Claude Code nuova, seguendo le regole del §0.

---

## 0. Regole clean room per chi implementa

1. Valgono tutte le regole del §0 delle specifiche precedenti: **non cercare, aprire, clonare né citare** il progetto `kristiantm/eink-family-calendar-esp32`, il suo tutorial su Instructables o altri progetti di "e-ink family calendar".
2. **Fonti ammesse**, in aggiunta a quelle delle versioni precedenti: **RFC 4330** (SNTP versione 4) e **RFC 5905** (NTP versione 4, formato del pacchetto e dei timestamp); documentazione ed esempi ufficiali di Arduino-ESP32 per `WiFiUDP` e la risoluzione dei nomi; documentazione di lwIP ed ESP-IDF sui socket UDP. Per il client NTP **non** si prendono come riferimento implementazioni esistenti (librerie NTP per Arduino, il client SNTP di lwIP): si scrive dalle RFC.
3. **Nessuna libreria esterna**: solo il core Arduino-ESP32 ed ESP-IDF.
4. Ogni fonte consultata va annotata in `PROVENANCE.md`.
5. Se manca un dettaglio, **chiedere a Flavio**, non dedurlo da progetti simili.
6. Commenti nel codice **in italiano**, spiegando il perché dei passaggi legati a timer, deriva, radio e formato NTP.

## 1. Obiettivo

Tre modifiche, decise il 14/12/2026:

1. **Client NTP del progetto** al posto del client SNTP del core (§3). Motivo: il client del core aspetta un ritardo casuale tra 0 e 5 s prima della prima richiesta (opzione predefinita di lwIP, non modificabile nel core precompilato). Al collaudo della v0.3 l'NTP ha richiesto da 0,38 a 4,9 s e la radio è rimasta accesa da 4,8 a 10,5 s; il risparmio atteso è di circa 2,5 s di radio a risveglio, in media.
2. **NTP solo se il DNS è riuscito** (§4). Motivo: senza DNS nemmeno il server NTP si risolve; nel caso 4 del collaudo v0.3 il tentativo inutile ha portato la radio a 17,1 s.
3. **Risveglio sempre poco dopo l'ora piena** (§5). Motivo: il timer del deep sleep fa svegliare la cornice in anticipo (deriva misurata da +0,84 a +1,97 %, media +1,28 %, nessun quarzo RTC). Su un'ora sono 30–71 s: la veglia delle 00:00 cadrebbe verso le 23:59:10 e dalla v0.4 la cornice chiederebbe gli eventi del giorno prima, mostrandoli fino all'01:00. Arrotondare l'orario mostrato nasconderebbe il sintomo senza correggere i dati.

Il collaudo al banco si fa, come per la v0.3, **solo con l'ambiente `lolin_d32_fast`**.

**Fuori dallo scopo**: tutto ciò che era fuori dallo scopo nella v0.3 (Google Script, meteo, schermata della giornata, batteria, pausa notturna, riconnessione rapida, IP statico, tentativi ravvicinati dopo un errore di rete).

## 2. Hardware e toolchain

Invariati rispetto alla v0.3.0: tre ambienti (`lolin_d32`, `lolin_d32_fast`, `lolin_d32_clear`), stesse versioni fissate, tabella `min_spiffs.csv`. Tenere d'occhio l'occupazione della flash (68,9 % dopo la v0.3.0): togliere il client SNTP del core non dovrebbe aumentarla.

## 3. Client NTP del progetto

### 3.1 Comportamento

- Modulo dedicato (nome suggerito `ntp_client`), che sostituisce del tutto l'uso del client SNTP del core: nessuna chiamata `esp_sntp_*`, `configTime`, `configTzTime` o equivalenti rimane nel firmware. Il fuso orario si imposta come prima con la variabile `TZ`, indipendentemente dal client.
- **Una sola richiesta per server, inviata subito**, senza attese iniziali:
  1. risoluzione del nome del server principale (`it.pool.ntp.org`);
  2. invio di una richiesta client SNTPv4 (pacchetto di 48 byte, modalità client) dalla porta UDP locale, al server sulla porta 123;
  3. attesa della risposta per al massimo 2 s (costante);
  4. se la risoluzione del nome fallisce, la risposta non arriva o non è valida (§3.2), si ripete **una volta** con il server di riserva (`time.google.com`);
  5. se fallisce anche il server di riserva: sincronizzazione fallita, nessun altro tentativo nella veglia.
- Tetto complessivo della sincronizzazione: 5 s (costante, al posto dei 10 s della v0.3).
- L'ora si calcola dal timestamp di trasmissione del server più metà del tempo di andata e ritorno misurato con il timer monotono (`esp_timer`), e si imposta con `settimeofday`. Precisione richiesta: decimi di secondo, più che sufficiente per l'uso.
- Una sola sincronizzazione per veglia: nessuna richiesta periodica in background, nessun server NTP ricevuto dal router (DHCP).

### 3.2 Validazione della risposta

La risposta si scarta (e si passa al server di riserva, o si dichiara fallita la sincronizzazione) se una di queste condizioni non è rispettata:

- arriva dall'indirizzo del server interrogato, dalla porta 123, ed è lunga almeno 48 byte;
- modalità "server" e versione 3 o 4;
- indicatore di salto diverso da "orologio non sincronizzato";
- strato tra 1 e 15. Strato 0 è un messaggio "kiss-o'-death": si scarta e il codice di quattro caratteri si stampa in seriale (solo se ASCII stampabile);
- il timestamp di origine della risposta coincide con il timestamp di trasmissione inviato nella richiesta (protezione da risposte vecchie o non richieste);
- timestamp di trasmissione del server diverso da zero.

### 3.3 Timestamp e anno 2036

I timestamp NTP contano i secondi dal 1900 su 32 bit e si azzerano il 7 febbraio 2036. La conversione deve dare l'ora giusta anche dopo quella data, con la regola delle RFC (bit più significativo a zero = era successiva). Un caso delle verifiche automatiche lo controlla (§7).

### 3.4 Seriale

A ogni sincronizzazione, una riga per tentativo e una riga finale, per esempio:
```
NTP: it.pool.ntp.org -> 193.204.114.233, strato 2, andata e ritorno 48 ms
NTP: OK, 112 ms, ora locale 14/12/2026 10:24:30 CET
```
In caso di errore, il motivo: `nome non risolto`, `nessuna risposta entro 2000 ms`, `risposta scartata (<motivo>)`, `kiss-o'-death <codice>`.

## 4. NTP solo se il DNS è riuscito

- Nel ciclo orario e alla chiusura del portale, la sincronizzazione si tenta **solo se il passo 3 (DNS) della prova di connettività è riuscito**, anche se poi è fallito il passo 4 (HTTPS).
- Se il DNS è fallito: seriale `NTP non tentato (DNS fallito)`, esito dell'ultimo tentativo `errore (DNS)` come oggi, la cornice tiene l'ora interna e prosegue.
- Il resto del §5.3 della v0.3 resta invariato.

## 5. Risveglio sempre dopo l'ora piena

### 5.1 Ora piena di riferimento

- Ogni veglia del ciclo appartiene a un'**ora piena di riferimento**: quella per cui era stato programmato il risveglio. Si salva in memoria RTC prima del deep sleep, accanto all'istante previsto del risveglio.
- Lo stato registra anche l'ora piena di riferimento dell'ultimo aggiornamento riuscito. **Dalla v0.4, la data per cui si chiedono gli eventi è quella dell'ora piena di riferimento**, non quella letta dall'orologio nel momento della richiesta: è la rete di sicurezza nel caso raro in cui la cornice lavori comunque pochi secondi prima dell'ora (§5.4).

### 5.2 Margine dopo l'ora

- Il risveglio si programma all'ora piena **più un margine**: 30 s nell'ambiente normale, 2 s nell'ambiente rapido (costanti). Esempio: dopo l'aggiornamento delle 07:00, il prossimo risveglio è programmato per le 08:00:30.
- Motivo del valore: la deriva misurata varia di circa ±0,6 % intorno alla media, cioè circa ±20 s su un'ora; 30 s la coprono anche con una stima imperfetta.
- Restano le regole della v0.3 sul calcolo dell'ora piena successiva (tolleranza di 5 minuti, sonno minimo, sonno di riserva se l'ora non è mai stata sincronizzata), applicate all'ora piena; il margine si aggiunge dopo.

### 5.3 Correzione del sonno con la deriva stimata

- **Deriva stimata** in memoria RTC, inizialmente 0 (nessuna correzione). Convenzione del segno come nella v0.3: positiva se l'ora interna corre avanti, cioè se il timer fa svegliare in anticipo.
- A ogni sincronizzazione riuscita, la deriva misurata (calcolata come oggi, sulla somma dei sonni dall'ultima sincronizzazione) aggiorna la stima con una media mobile esponenziale: `stima = stima + 0,3 × (misura − stima)` (peso costante). La prima misura sostituisce direttamente la stima iniziale.
- Una misura fuori dall'intervallo ±5 % (costante) si considera anomala: non aggiorna la stima e si segnala in seriale.
- **Durata programmata del deep sleep** = durata reale voluta × (1 + deriva stimata). Esempio: per dormire 3599 s reali con deriva stimata +1,3 % si programmano 3645,8 s.
- La deriva stimata si azzera con la memoria RTC (RESET, accensione, caricamento del firmware): accettato.

### 5.4 Ora reale stimata e controllo dopo la sincronizzazione

*Modificato il 20/12/2026, durante l'implementazione.* La prima stesura prevedeva un controllo **prima** di accendere la radio: stimare l'ora reale del risveglio con l'ora interna e la deriva stimata e, se cadeva prima dell'ora piena, tornare a dormire senza radio. È stato tolto perché non può funzionare: il timer del deep sleep e l'ora interna contano con lo stesso oscillatore, quindi se il timer corre avanti corre avanti anche l'ora interna, e la stima coincide per costruzione con l'istante pianificato (ora piena + margine). Lo confermano i registri del collaudo v0.3: al risveglio l'ora interna segnava sempre l'istante programmato più 2,1 s di avvio, mentre l'NTP mostrava anticipi veri tra 0,6 e 2,3 s. Un anticipo si scopre solo con l'ora vera, dopo l'NTP; lì ora si corregge.

**Ora reale stimata.** A ogni risveglio dal timer, prima di accendere il WiFi, si stima l'ora reale: istante reale (stimato) di inizio del sonno + durata del sonno misurata dall'ora interna, divisa per (1 + deriva stimata). Serve solo a pianificare il sonno successivo se l'NTP fallisce (al posto dell'ora interna, che dopo un sonno è avanti della deriva); non decide nulla sul risveglio.

**Controllo dopo la sincronizzazione.** Se la sincronizzazione riesce e l'ora vera è **prima dell'ora piena di riferimento**:

1. la veglia non aggiorna: nessun refresh del display (dalla v0.4, nessuna richiesta dei dati, che va fatta dopo questo controllo); seriale `Ora vera HH:MM:SS,d: in anticipo di N s sull'ora piena delle HH:MM, breve sonno senza aggiornamento`; contatore dei risvegli anticipati;
2. la radio è già spenta; deep sleep fino all'ora piena di riferimento più il margine, con la stessa ora piena di riferimento e la durata corretta con la deriva stimata appena aggiornata dalla misura di questa veglia (§5.3); al risveglio si ripete il ciclo completo, radio compresa;
3. al massimo **due** brevi sonni consecutivi per la stessa ora piena di riferimento (costante): dopo il secondo si prosegue con l'aggiornamento, si registra `anticipo non corretto: N s` in seriale e nelle statistiche, e l'ora piena di riferimento garantisce comunque i dati giusti (§5.1).

Le misure della veglia (tempi della connessione, NTP, radio, deriva, ritardo sull'ora) entrano nelle statistiche anche quando segue un breve sonno. Senza ora vera (NTP fallito o non tentato) il controllo non si fa: la cornice prosegue con l'ora interna come nella v0.3.

Quando succede: quasi solo al primo risveglio dopo il portale o un RESET, quando la deriva stimata è ancora 0. Nel ciclo orario la cornice si sveglia allora fino a circa 47 s prima del previsto, cioè fino a 17 s prima dell'ora piena, e l'NTP arriva circa 8 s dopo il risveglio: se l'anticipo supera i circa 38 s, si corregge. Nel ciclo rapido l'anticipo massimo (circa 2,5 s su un sonno di 2 minuti) è più breve del tempo tra risveglio e NTP, quindi al banco non si presenta.

### 5.5 Statistiche e seriale

In aggiunta alle statistiche della v0.3:
- **ritardo sull'ora piena** di ogni veglia che accende la radio e riceve l'ora (istante vero del risveglio, cioè ora NTP meno il tempo dall'avvio del chip, meno ora piena di riferimento): minimo, media, massimo. Può essere negativo senza danni, se il lavoro comincia comunque dopo l'ora piena (§5.4);
- numero di risvegli anticipati corretti con un breve sonno dopo l'NTP e numero di anticipi non corretti;
- deriva stimata corrente.

La riga riassuntiva diventa, per esempio:
`Risveglio 12 (falliti 1, anticipati 2): NTP OK 112 ms, radio accesa 4,6 s, ritardo sull'ora +1,8 s, deriva stimata +1,27 %; prossimo alle 10:26:02 (sonno 119,5 s programmati)`

## 6. Schermate del display

Invariate rispetto alla v0.3.0, con due differenze nella schermata 4:
- la riga `Deriva` mostra la deriva stimata: `Deriva stimata: +1,3 %`;
- riga in più `Risvegli anticipati: N` (anticipi corretti con un breve sonno dopo l'NTP, §5.4).

Con il risveglio dopo l'ora piena, `Aggiornato alle` mostra di norma l'ora piena (nell'ambiente rapido il minuto pari) senza arrotondamenti: l'orario mostrato è quello vero della sincronizzazione.

## 7. Verifiche automatiche all'avvio (solo `lolin_d32_fast`)

Restano tutte le verifiche della v0.3.0. I casi del calcolo del sonno con le costanti dell'ambiente normale si aggiornano con il margine di 30 s (deriva stimata 0):

| Ora locale della veglia | Prossimo risveglio atteso | Sonno reale atteso |
| --- | --- | --- |
| Lun 14/12/2026 07:00:40 | 08:00:30 | 3590 s |
| Lun 14/12/2026 06:57:30 | 08:00:30 (tolleranza) | 3780 s |
| Lun 14/12/2026 06:54:00 | 07:00:30 | 390 s |
| Lun 14/12/2026 23:59:30 | Mar 15/12 01:00:30 (tolleranza) | 3660 s |
| Dom 28/03/2027 01:30:00 CET | 03:00:30 CEST | 1830 s |
| Dom 31/10/2027 02:30:00 CEST | 02:00:30 CET | 1830 s |

Casi nuovi:

| Caso | Atteso |
| --- | --- |
| Durata programmata: 3599 s reali con deriva stimata +1,3 % | 3645,8 s (±0,1 s) |
| Durata programmata: 70 s reali con deriva stimata +1,3 % | 70,9 s (±0,1 s) |
| Media mobile: stima +1,00 %, misura +2,00 % | nuova stima +1,30 % |
| Misura anomala +7 % con stima +1,3 % | stima invariata +1,30 % |
| Ora reale stimata: inizio sonno 06:00:31 reale, 3600,0 s misurati dall'ora interna, deriva stimata +1,3 % | 06:00:31 + 3553,8 s = 06:59:44,8 |
| Ora reale stimata: come sopra ma 3650,0 s misurati | 07:00:34,2 |
| Controllo dopo l'NTP: ora vera 06:59:44,8, deriva stimata +1,3 %, riferimento 07:00, margine 30 s, nessun breve sonno precedente | anticipo 15,2 s; breve sonno di 45,2 s reali, 45,8 s programmati (±0,1 s) |
| Controllo dopo l'NTP: ora vera 07:00:04,0 | nessun breve sonno, si prosegue |
| Controllo dopo l'NTP: ora vera 06:59:44,8, già due brevi sonni per le 07:00 | anticipo non corretto 15,2 s, si prosegue |
| Pacchetto NTP valido costruito a mano (strato 2, origine coincidente) | accettato, ora decodificata corretta |
| Pacchetto con strato 0 e codice `RATE` | scartato, kiss-o'-death `RATE` |
| Pacchetto con origine diversa dalla richiesta | scartato |
| Pacchetto con indicatore "non sincronizzato" | scartato |
| Timestamp NTP dopo il 7/2/2036 (bit più significativo a zero, era 1) | data decodificata nel 2036 o oltre, non nel 1900 |

Chi implementa calcola i valori esatti dei pacchetti di prova e può aggiungere casi, senza toglierne. Un `ERRORE` è un difetto da correggere prima del collaudo.

## 8. Struttura del codice

- Nuovo modulo `ntp_client.h/.cpp` (§3); `time_sync` si riduce a fuso orario e uso del client; nessun residuo del client SNTP del core.
- Deriva stimata, ora piena di riferimento, contatori nuovi in `cycle_state`; margine, correzione con la deriva, ora reale stimata e controllo dopo l'NTP in `scheduler`, come funzioni pure provate dalle verifiche del §7.
- Costanti nuove nello stesso file di configurazione: timeout per server, tetto della sincronizzazione, margine (normale e rapido), peso della media mobile, limite della deriva anomala, numero massimo di brevi sonni.
- Intestazioni SPDX, niente codice morto, niente funzioni fuori scopo. Versione `v0.3.1`, intestazione seriale `Almanacco firmware v0.3.1 ora-risveglio`.

## 9. Criteri di accettazione

**Verificabili da chi implementa:**
- Compilazione dei tre ambienti senza errori e senza warning nel codice del progetto; occupazione della flash annotata.
- Nessuna chiamata al client SNTP del core; nessuna libreria esterna; nessun `setInsecure`.
- La password della rete non compare mai in seriale né sul display.
- README, PROVENANCE.md (con le RFC) e versione aggiornati.

**Verificabili da Flavio al banco**, tutti con l'ambiente `lolin_d32_fast`:
1. **Verifiche automatiche**: tutte `OK`, vecchie e nuove.
2. **NTP veloce**: su almeno 10 risvegli riusciti, la sincronizzazione dura meno di 1 s e la seriale mostra server, strato e andata e ritorno. Annotare minimo e massimo della radio accesa, da confrontare con i 4,8–10,5 s della v0.3.
3. **Risveglio dopo l'ora**: dopo le prime due sincronizzazioni (quando la deriva stimata si è assestata), ogni veglia che accende la radio cade **dopo** il minuto pari, con ritardo tra 0 e 5 s; nessun `anticipo non corretto`.
4. **Nessun breve sonno al banco** (riscritto il 20/12/2026, §5.4): nel ciclo rapido l'anticipo massimo è più breve del tempo tra risveglio e NTP, quindi `breve sonno senza aggiornamento` e `anticipo non corretto` non devono comparire; la prima riga di ogni risveglio mostra l'ora reale stimata uguale alla prevista. La logica del breve sonno è coperta dalle verifiche automatiche (§7); il breve sonno vero si osserva nel rodaggio a 60 minuti (§11).
5. **Internet assente** per un risveglio (dati mobili del router spenti): `NTP non tentato (DNS fallito)`, radio accesa intorno ai 7 s (associazione, IP e timeout del DNS) invece dei 17,1 s della v0.3; al risveglio successivo tutto torna OK.
6. **Router spento** per un risveglio: comportamento della v0.3 (errore `rete non trovata`, radio circa 2,5 s), poi recupero.
7. **RESET durante il ciclo**: portale come oggi; dopo il rientro nel ciclo la deriva stimata riparte da 0 (`Deriva stimata: ... (prima misura)` al primo risveglio).
8. In nessun caso la seriale mostra la password della rete di casa.
9. Staccando l'USB, sul display resta l'ultima schermata, coerente con lo stato reale.

## 10. Procedura di prova passo passo (per Flavio)

1. Cablaggio invariato; batteria scollegata; D32 collegata via USB.
2. Caricamento senza erase (la rete salvata resta): `pio run -e lolin_d32_fast -t upload`.
3. Monitor seriale: `pio device monitor --filter time --filter log2file` (registro in `logs/`).
4. Premere RESET con il monitor già aperto, così le verifiche automatiche compaiono nel registro (caso 1). Lasciare scadere il portale: la cornice entra nel ciclo.
5. Eseguire i casi nell'ordine 1, 4, 2, 3 (sono tutti nello stesso ciclo: basta lasciarla andare per una dozzina di risvegli, circa 25 minuti), poi 5, 6, 7, 8, 9. La sessione dura circa un'ora.
6. A fine sessione, se il display resta inutilizzato a lungo: `pio run -e lolin_d32_clear -t upload`.

## 11. Limiti noti e decisioni rinviate

- **Ciclo reale a 60 minuti**: come per la v0.3, si osserva solo nel rodaggio a batteria (task 22 di `claude/TASKS.md`). Da controllare allora: ritardo sull'ora piena intorno ai 30 s, deriva stimata stabile, nessun `anticipo non corretto`; il breve sonno dopo l'NTP al primo risveglio dopo il portale, se l'anticipo supera i circa 38 s (§5.4).
- **Temperatura**: l'oscillatore interno cambia frequenza con la temperatura; la media mobile segue variazioni lente, quelle rapide le scopre il controllo dopo l'NTP e le corregge con un breve sonno (al prezzo di una seconda connessione). Da osservare in cornice.
- **Server NTP nel prodotto**: il NTP Pool chiede a chi distribuisce dispositivi di usare una propria "vendor zone" invece di `pool.ntp.org`. Non riguarda il prototipo; da considerare prima di vendere cornici.
- **Pausa notturna**: sempre rinviata al blocco batteria (task 23).
- **Casi del §9 rinviati al collaudo finale della 1.0** (decisione del 20/12/2026, §12): internet assente (caso 5), router spento (caso 6) e RESET a ciclo avviato (caso 7 completo). Richiedono di staccare la rete dati del router, spegnerlo o ripetere l'attesa del portale; il collaudo minimo della v0.3.1 si è limitato alle funzioni nuove.

## 12. Collaudo al banco

Prova del 20/12/2026 (21:40-22:14), eseguita da Flavio Gambardella con la guida di Claude Code, che ha letto il registro della seriale passo per passo. Firmware v0.3.1 (commit `ce05ae5`), ambiente `lolin_d32_fast`, caricato senza erase. Banco invariato rispetto alla v0.3: LOLIN D32 (ESP32-D0WD-V3 rev. 3.1, MAC `08:D1:F9:FD:03:60`, hotspot `Almanacco-0360`), batteria scollegata, alimentazione USB; router 4G `TP-Link_C68A`, canale 1, segnale -57 dBm. Registro: `logs/device-monitor-261220-214052.log` (non nel repository).

**Collaudo minimo.** Per decisione di Flavio si sono provate solo le funzioni introdotte dalla v0.3.1, senza attese lunghe, senza staccare la rete dati del router e senza riconfigurare il WiFi della cornice: casi 1, 2, 3, 4, 8 e 9 completi, caso 7 in forma ridotta, casi 5 e 6 non eseguiti. I casi 5, 6 e 7 completo verranno provati a fondo nel collaudo finale prima del rilascio della versione 1.0 (§11). Il caso 7 ridotto si appoggia al fatto che il percorso del portale azzera lo stato del ciclo, deriva compresa, a ogni ingresso (anche quello iniziale): la prima misura della deriva dopo il portale è la stessa che si vedrebbe dopo un RESET a ciclo avviato.

**Rete salvata.** All'avvio la seriale ha stampato `Nessuna rete salvata`: la rete era stata cancellata dall'erase del caso 7 della v0.3 (registro del 14/12/2026, 00:16) e non era più stata salvata. Flavio l'ha inserita di nuovo dalla pagina del portale (`Hotspot spento: configurazione completata` alle 21:43:27): unica riconfigurazione, inevitabile, non un difetto della v0.3.1. Uscire dal portale con la configurazione invece che per inattività ha accorciato l'attesa; dopo l'uscita il codice è lo stesso.

| Caso §9 | Esito | Righe della seriale / note |
| --- | --- | --- |
| 1. Verifiche automatiche | OK | `Verifiche: 44 OK, 0 ERRORE` all'avvio dopo il RESET |
| 2. NTP veloce | OK | 16 sincronizzazioni su 16 (ingresso nel ciclo e 15 risvegli), tutte sotto 1 s: da 101 a 277 ms. Ogni volta la riga `NTP: it.pool.ntp.org -> <ip>, strato N, andata e ritorno X ms`: 10 indirizzi diversi del pool, strato 2 (13 volte) o 3 (3 volte), andata e ritorno da 52 a 209 ms; mai il server di riserva. Radio accesa da 3,3 a 3,9 s, contro i 4,8–10,5 s della v0.3 |
| 3. Risveglio dopo l'ora | OK | Ritardo sull'ora piena da +1,6 a +2,5 s su tutti i 15 risvegli (media +2,2 s sui primi 12), sempre dopo il minuto pari; dal risveglio 3 in poi tra +2,0 e +2,5 s. Nessun `anticipo non corretto` |
| 4. Nessun breve sonno al banco | OK | Nessun `breve sonno senza aggiornamento` né `anticipo non corretto`; `Anticipi corretti con un breve sonno dopo l'NTP: 0, anticipi non corretti: 0` nei blocchi statistiche dei risvegli 6 e 12. Ora reale stimata uguale alla prevista (xx:xx:02,0) in tutti i 15 risvegli |
| 5. Internet assente | Non eseguito | Rinviato al collaudo finale della 1.0 |
| 6. Router spento | Non eseguito | Rinviato al collaudo finale della 1.0 |
| 7. RESET durante il ciclo | OK (ridotto) | Dopo l'uscita dal portale, al risveglio 1: `Deriva stimata: +1,56 % (prima misura)`. RESET a ciclo avviato rinviato al collaudo finale della 1.0 |
| 8. Password mai in seriale | OK | Ricerca della password della rete di casa nel registro, fatta da Flavio senza mostrarla: 0 occorrenze. Nel registro compare solo la password dell'hotspot, come previsto |
| 9. Stacco dell'USB | OK | Monitor chiuso e USB staccata durante il sonno dopo il risveglio 15: sul display è rimasta la schermata 4 con `Aggiornato alle 22:12`, `Dom 20/12/2026`, `Risvegli: 15 (falliti: 0)`, `Ultima connessione: OK, 3,6 s`, `Deriva stimata: +1,1 %`, `Risvegli anticipati: 0`, `Prossimo aggiornamento: 22:14`, coerente con la seriale |

**Misure (blocco statistiche dopo 12 risvegli, tutti riusciti)**

| Grandezza | Minimo | Media | Massimo | v0.3 |
| --- | --- | --- | --- | --- |
| Associazione | 357 ms | 362 ms | 369 ms | 456–531 ms |
| Indirizzo IP | 1528 ms | 1530 ms | 1534 ms | 1531–1764 ms |
| DNS | 51 ms | 75 ms | 201 ms | 52–393 ms |
| HTTPS | 1170 ms | 1292 ms | 1577 ms | 1947–3996 ms |
| NTP | 101 ms | 174 ms | 268 ms | 380–4901 ms |
| Radio accesa | 3,3 s | 3,5 s | 3,8 s | 4,8–10,5 s |
| Deriva misurata | +0,99 % | +1,22 % | +1,78 % | +0,84 – +1,97 % |
| Ritardo sull'ora | +1,6 s | +2,2 s | +2,5 s | (anticipo 0,6–2,3 s) |

**Osservazioni**

- **Puntualità**: con la correzione della deriva il risveglio cade tra 0,4 s prima e 0,5 s dopo l'istante pianificato; dal risveglio 6 in poi entro ±0,2 s. Nella v0.3, senza correzione, l'anticipo era tra 0,6 e 2,3 s. Il ritardo sull'ora è quindi quasi tutto margine (2 s nel ciclo rapido).
- **Deriva stimata**: la prima misura (+1,56 %) viene da un sonno di soli 30 s ed è la meno precisa; la media mobile è poi scesa a +1,10 % dopo 12 risvegli e +1,09 % dopo 15, vicina alla media della v0.3 (+1,28 %). Da riguardare nel rodaggio a 60 minuti, dove una misura vale su un sonno 30 volte più lungo.
- **NTP**: il client del progetto toglie del tutto l'attesa casuale del client SNTP del core; la radio accesa è ora dominata dall'indirizzo IP (1,53 s) e dalla prova HTTPS (1,2–1,6 s).
- **Seriale, dettagli di forma** (nessun effetto sul comportamento):
  - Gli orari con i decimi sono troncati, le durate arrotondate, quindi le righe `Puntualita'` e `Ritardo sull'ora` possono differire di un decimo. Al risveglio 1: `risveglio alle 21:44:01,5` e `Ritardo sull'ora piena delle 21:44: +1,6 s`.
  - Il sonno della riga riassuntiva è calcolato prima del refresh del display (circa 3,5 s prima), quindi è più lungo di quello effettivo della riga `Deep sleep per`. Al risveglio 1: 116,6 s contro 113,0 s programmati. La scelta è voluta e commentata nel codice.
- **Schermata 4**: il titolo resta `Almanacco v0.3`, come previsto dal §6 (schermate invariate salvo due righe).

## 13. Revisioni

| Versione | Data | Modifica |
| --- | --- | --- |
| 0.3.1 | 14/12/2026 | Prima stesura: client NTP del progetto, NTP solo con DNS riuscito, risveglio dopo l'ora piena con margine, correzione della deriva e controllo prima della radio |
| 0.3.1 | 20/12/2026 | Durante l'implementazione, decisione di Flavio: tolto il controllo prima della radio, che non può accorgersi di un anticipo perché timer e ora interna contano con lo stesso oscillatore; al suo posto il controllo dopo l'NTP con breve sonno senza aggiornamento (§5.4). Ritardo sull'ora misurato sull'istante del risveglio (§5.5). Aggiornati §5.4, §5.5, §6, §7, §8, §9 (casi 4 e 7), §11 |
| 0.3.1 | 20/12/2026 | Collaudo al banco minimo compilato (§12): casi 1, 2, 3, 4, 8, 9 OK, caso 7 OK in forma ridotta; casi 5, 6 e 7 completo rinviati al collaudo finale prima della 1.0 (§11) |
