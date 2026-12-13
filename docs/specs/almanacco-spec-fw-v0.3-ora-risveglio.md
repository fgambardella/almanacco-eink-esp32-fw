# Almanacco firmware: specifica v0.3 "Ora e risveglio orario"

*Versione 0.3.0 · 13 dicembre 2026 · Autore della specifica: Flavio Gambardella con Claude · Licenza del firmware: GPL-3.0-or-later*

Questa specifica descrive **solo il comportamento** della v0.3. Parte dal firmware v0.2.0 (specifica `claude/almanacco-spec-fw-v0.2-wifi.md`), di cui riusa hardware, toolchain, tabella delle partizioni, impostazioni salvate, portale, prova di connettività, gestione del pin PWR e degli errori del display. Va implementata in una sessione di Claude Code nuova, seguendo le regole del §0.

---

## 0. Regole clean room per chi implementa

1. Valgono tutte le regole del §0 delle specifiche v0.1 e v0.2: **non cercare, aprire, clonare né citare** il progetto `kristiantm/eink-family-calendar-esp32`, il suo tutorial su Instructables o altri progetti di "e-ink family calendar".
2. **Fonti ammesse**, in aggiunta a quelle delle versioni precedenti: documentazione di ESP-IDF su modalità di sleep, sorgenti di risveglio, memoria RTC, orologio RTC e SNTP; documentazione ed esempi ufficiali di Arduino-ESP32 su ora e SNTP (`configTzTime` e simili); documentazione POSIX/newlib su `TZ`, `time`, `localtime_r`, `strftime`; documentazione di PlatformIO sui filtri del monitor seriale.
3. **Nessuna libreria esterna** per ora, NTP o sonno: solo il core Arduino-ESP32 ed ESP-IDF.
4. Ogni fonte consultata va annotata in `PROVENANCE.md`.
5. Se manca un dettaglio, **chiedere a Flavio**, non dedurlo da progetti simili.
6. Commenti nel codice **in italiano**, spiegando il perché dei passaggi legati a timer, memoria RTC, radio e display.

## 1. Obiettivo

Al banco, alimentata via USB, la cornice deve:
- dopo la configurazione, **sincronizzare l'ora** con NTP (fuso italiano, ora legale compresa);
- entrare in un **ciclo orario**: deep sleep, risveglio allo scoccare di ogni ora, collegamento alla rete salvata, sincronizzazione dell'ora, aggiornamento del display, di nuovo deep sleep;
- **non aprire il portale** ai risvegli orari; il portale resta legato all'accensione e al tasto RESET;
- **misurare** a ogni risveglio i tempi della connessione e la deriva del timer del deep sleep, base per la stima dei consumi.

Il collaudo al banco della v0.3 si fa **solo con l'ambiente di prova rapida** (intervallo di 2 minuti, §5.4). Il ciclo reale a 60 minuti si verifica più avanti, con la batteria collegata (§10).

**Fuori dallo scopo**: Google Script ed eventi (v0.4), meteo (v0.5), schermata della giornata e lettere accentate (v0.6), batteria (v0.7 e oltre), gestione completa degli errori di rete (task 9), **pausa notturna** (rinviata al blocco batteria, §10), correzione automatica della deriva, riconnessione rapida con canale e BSSID ricordati, IP statico, tentativi ravvicinati dopo un errore.

## 2. Hardware e toolchain

- Invariati rispetto alla v0.2: LOLIN D32 alimentata **solo da USB**, batteria scollegata, stesso display e stessi pin, stesse versioni fissate di piattaforma e librerie, tabella delle partizioni `min_spiffs.csv`.
- **Nuovo ambiente PlatformIO di prova rapida** (nome suggerito `lolin_d32_fast`): stesso firmware con intervallo di 2 minuti al posto di 60 (§5.4). L'ambiente normale e `lolin_d32_clear` restano.
- Da verificare e annotare nel README: se la LOLIN D32 monta un quarzo da 32,768 kHz per l'orologio RTC. Senza quarzo il timer del deep sleep usa l'oscillatore interno lento, che può derivare di qualche percento; la v0.3 non cambia la sorgente dell'orologio RTC, la misura e basta (§5.5).

## 3. Regola di alimentazione del display

Invariata (§3 della v0.2): la driver board resta accesa **solo durante un refresh**, PWR basso con hold in deep sleep.

**Nuova regola sulla radio**: a ogni risveglio il WiFi si spegne **prima** del refresh del display, appena finite prova di connettività e sincronizzazione. Radio e display non restano accesi insieme senza motivo.

## 4. Stato e impostazioni

### 4.1 Impostazioni salvate (NVS)

Invariate rispetto alla v0.2 (§4). Nessun nuovo campo: fuso orario e server NTP sono costanti (§7), non impostazioni, perché il mercato è solo l'Italia.

### 4.2 Stato del ciclo (memoria RTC)

Un modulo dedicato (nome suggerito `cycle_state`) tiene in memoria RTC lo stato che deve sopravvivere al deep sleep. La memoria RTC **si azzera** con il tasto RESET, all'accensione e dopo un caricamento del firmware: è accettato (§10). Contenuto minimo:

| Dato | Uso |
| --- | --- |
| Marcatore di validità | Distinguere memoria RTC valida da memoria non inizializzata |
| Ora mai sincronizzata sì/no | Scelta del sonno di riserva (§5.4) e testi del display |
| Istante dell'ultima sincronizzazione riuscita | Riga "Aggiornato alle" |
| Istante previsto del prossimo risveglio | Misura della deriva (§5.5) |
| Istante in cui la cornice è andata a dormire | Misura della deriva |
| Contatore dei risvegli orari e dei risvegli falliti | Display e seriale |
| Esito dell'ultimo tentativo (riuscito, oppure passo fallito) | Display |
| Statistiche dei tempi (§5.6) | Seriale |

## 5. Comportamento

### 5.1 Avvio e causa del risveglio

1. **Seriale**: come la v0.2, con intestazione `Almanacco firmware v0.3.0 ora-risveglio`, dati del chip, MAC, causa dell'avvio **e causa del risveglio** da deep sleep.
2. **Rilascio dell'hold** di GPIO 33, come nelle versioni precedenti.
3. Lettura delle impostazioni e dello stato RTC.
4. **Scelta del percorso**:
   - risveglio dal **timer** del deep sleep con memoria RTC valida: ciclo orario (§5.3), **senza portale**;
   - qualunque altra causa (accensione, tasto RESET, caricamento del firmware), oppure timer con memoria RTC non valida: portale (§5.2).

### 5.2 Portale e ingresso nel ciclo

Il portale funziona come nella v0.2 (§5.2–5.5), con queste differenze alla chiusura:

| Situazione alla chiusura del portale | Comportamento |
| --- | --- |
| Rete salvata e prova di connettività riuscita | Sincronizzazione NTP (§5.4), schermata 2 aggiornata (§6), poi ciclo orario |
| Rete salvata ma prova fallita (rete non raggiungibile o internet assente) | Schermata 2 con l'errore, poi ciclo orario: si riprova all'ora successiva |
| Nessuna rete salvata | Schermata 3 e deep sleep **senza risveglio**, come nella v0.2 |

**Correzione della seriale**: negli ultimi minuti prima del tetto di 15 minuti, la riga periodica deve dire che a spegnere l'hotspot sarà il tetto, per esempio `Hotspot: si spegne tra N s (tetto massimo)`, e non più `senza attivita'`. Solo ASCII.

### 5.3 Ciclo orario

A ogni risveglio dal timer:

1. Seriale con il numero del risveglio, l'ora interna (prima della sincronizzazione) e l'ora prevista del risveglio.
2. Se **non c'è una rete salvata** (caso anomalo): schermata 3, deep sleep senza risveglio.
3. **Prova di connettività completa** in quattro passi, la stessa della v0.2 (§5.5), compreso il passo HTTPS. Motivo: nella v0.3 sostituisce la richiesta HTTPS vera che arriverà con la v0.4 e fornisce le misure ripetute del passo HTTPS. Nella v0.4 andrà tolta o sostituita.
4. Se i passi 1 e 2 sono riusciti: **sincronizzazione NTP** (§5.4), anche se i passi 3 o 4 sono falliti (NTP usa UDP e può riuscire lo stesso).
5. **Misura della deriva** (§5.5), solo se la sincronizzazione è riuscita.
6. WiFi spento (§3).
7. Aggiornamento dello stato RTC e delle statistiche; riga riassuntiva in seriale (§5.6).
8. **Refresh del display** con la schermata di prova (§6).
9. Calcolo del prossimo risveglio (§5.4), driver board spenta, GPIO 33 basso con hold, deep sleep con risveglio dal timer.

**In caso di errore** (WiFi, connettività o NTP): nessun nuovo tentativo nella stessa veglia. La cornice tiene l'ora interna, registra l'errore, aggiorna il display (che dice quando è riuscito l'ultimo aggiornamento e qual è stato l'errore) e dorme fino all'ora successiva.

### 5.4 Ora, NTP e calcolo del sonno

- **Fuso orario**: stringa POSIX costante `CET-1CEST,M3.5.0,M10.5.0/3` (ora solare UTC+1, ora legale UTC+2 dall'ultima domenica di marzo all'ultima domenica di ottobre).
- **Server NTP**: `it.pool.ntp.org` principale, `time.google.com` di riserva, entrambi costanti.
- **Sincronizzazione**: si considera riuscita **solo** se in questa veglia arriva una risposta NTP valida. L'ora interna mantenuta dall'orologio RTC durante il deep sleep non conta come sincronizzazione. Timeout costante, valore iniziale 10 s. Durata misurata e stampata in seriale.
- **Allineamento all'ora**: la cornice si sveglia allo scoccare dell'ora (07:00, 08:00…), non 60 minuti dopo il risveglio precedente. Il calcolo usa l'ora interna appena sincronizzata, oppure l'ora interna non sincronizzata se la sincronizzazione è fallita ma l'ora è stata sincronizzata almeno una volta. Poiché gli scarti del fuso italiano sono di ore intere, l'allineamento si può calcolare sulle ore piene UTC; nei giorni del cambio d'ora il sonno dura quanto serve ad arrivare alla prossima ora piena reale.
- **Finestra di tolleranza**: se la veglia avviene fino a 5 minuti (costante) **prima** di un'ora piena, vale come aggiornamento di quell'ora e il prossimo risveglio è all'ora piena successiva. Esempio: veglia alle 06:57:30, il prossimo risveglio è alle 08:00, non alle 07:00. Motivo: il timer del deep sleep può far svegliare in anticipo, e un secondo sonno di pochi minuti sprecherebbe un ciclo.
- **Sonno minimo**: se il calcolo dà meno di 60 s (costante), si salta all'ora piena successiva.
- **Ora mai sincronizzata**: sonno fisso di 60 minuti (costante), senza allineamento.
- **Prova rapida** (`lolin_d32_fast`): intervallo di 2 minuti, allineato ai minuti pari (10:00, 10:02, 10:04…), tolleranza di 10 s, sonno minimo di 20 s, sonno di riserva di 2 minuti. Stessa logica, solo costanti diverse.

### 5.4.1 Verifiche automatiche all'avvio (solo `lolin_d32_fast`)

Il collaudo al banco si fa solo con l'intervallo di 2 minuti, quindi la logica con le costanti orarie e l'ora legale si verificano con istanti fissi. Nell'ambiente `lolin_d32_fast`, all'avvio dal portale (non ai risvegli), la seriale stampa una riga per caso con risultato calcolato, risultato atteso e `OK` o `ERRORE`, più una riga finale `Verifiche: N OK, M ERRORE`.

**Ora legale**: conversione in ora locale di istanti UTC fissi a cavallo dei cambi d'ora del 2027 (il prossimo cambio reale è il 28 marzo 2027):

| Istante UTC | Ora locale attesa |
| --- | --- |
| 2027-03-28 00:59:59 | 01:59:59 CET |
| 2027-03-28 01:00:00 | 03:00:00 CEST |
| 2027-10-31 00:59:59 | 02:59:59 CEST |
| 2027-10-31 01:00:00 | 02:00:00 CET |

**Calcolo del sonno con le costanti dell'ambiente normale** (intervallo 60 minuti, tolleranza 5 minuti, sonno minimo 60 s). La funzione pura del §7 riceve le costanti come parametri, quindi si può provare con quelle orarie anche nell'ambiente rapido:

| Ora locale della veglia | Prossimo risveglio atteso | Sonno atteso |
| --- | --- | --- |
| Lun 14/12/2026 07:00:40 | 08:00:00 | 3560 s |
| Lun 14/12/2026 06:57:30 | 08:00:00 (tolleranza) | 3750 s |
| Lun 14/12/2026 06:54:00 | 07:00:00 | 360 s |
| Lun 14/12/2026 23:59:30 | Mar 15/12 01:00:00 (tolleranza) | 3630 s |
| Dom 28/03/2027 01:30:00 CET | 03:00:00 CEST | 1800 s |
| Dom 31/10/2027 02:30:00 CEST | 02:00:00 CET | 1800 s |

Chi implementa può aggiungere altri casi, senza toglierne. Un `ERRORE` è un difetto da correggere prima del collaudo.

### 5.5 Misura della deriva del timer

Quando la sincronizzazione NTP riesce, la seriale stampa:
- lo scarto tra l'ora interna **prima** della sincronizzazione e l'ora NTP, in secondi con il segno (positivo se l'ora interna era avanti);
- la durata del sonno appena concluso;
- la deriva in percentuale (scarto diviso durata del sonno).

Esempio: `Deriva: ora interna avanti di 1,4 s su 112 s di sonno (+1,25 %)`. Il valore entra nelle statistiche (§5.6). Nessuna correzione automatica nella v0.3: dopo il collaudo si decide se serve. Con sonni di 2 minuti lo scarto è di pochi secondi, quindi va stampato con almeno un decimale.

### 5.6 Statistiche e riga riassuntiva

- Per ogni passo della prova di connettività, per l'NTP, per il totale con radio accesa e per la deriva: numero di misure, minimo, media, massimo, tenuti in memoria RTC.
- A ogni risveglio, oltre alla riga della connettività della v0.2, una riga di riepilogo, per esempio:
  `Risveglio 12 (falliti 1): NTP OK 180 ms, radio accesa 5,1 s, deriva +1,25 %; prossimo alle 10:24:00 (sonno 112 s)`
- Ogni 6 risvegli (costante), le statistiche complete in un blocco leggibile.
- Righe solo ASCII, nessuna password, come nella v0.2.

## 6. Schermate del display

Orientamento, bordo, testi solo ASCII e regola dell'"ultima schermata vera" invariati rispetto alla v0.2 (§6). I giorni della settimana sono abbreviati senza accenti: `Lun Mar Mer Gio Ven Sab Dom`.

**Schermata 2, "Esito"** (dopo il portale): come nella v0.2, ma le ultime righe diventano:
```
Prossimo aggiornamento: HH:MM
Premi RESET per riconfigurarla.
```
Se l'ora non è stata sincronizzata: `Prossimo aggiornamento: tra 60 minuti` (nell'ambiente rapido, `tra 2 minuti`).

**Schermata 4, "Prova del ciclo orario"** (nuova, a ogni risveglio orario). Testi indicativi, impaginazione libera:
```
Almanacco v0.3

Aggiornato alle 07:00
Dom 13/12/2026

Risvegli: 12 (falliti: 1)
Ultima connessione: OK, 4,7 s
Deriva: +1,2 %

Prossimo aggiornamento: 08:00
```
- `Aggiornato alle` riporta l'ora dell'**ultima sincronizzazione riuscita**, non l'ora corrente.
- Se l'ultimo tentativo è fallito, sotto compare `Ultimo tentativo HH:MM: errore (<passo>)`, con il passo fallito: `rete non trovata`, `password errata`, `nessun indirizzo IP`, `DNS`, `HTTPS`, `ora non ricevuta`.
- Se l'ora non è mai stata sincronizzata: `Ora non disponibile` al posto di `Aggiornato alle` e della data.

### Errori del display

Come nella v0.2: un errore del display si registra in seriale e non blocca il ciclo. Il sonno e il risveglio successivo avvengono comunque.

## 7. Struttura del codice

Struttura della v0.2, con in più, per esempio:

```
src/
├── time_sync.h/.cpp     fuso, NTP (§5.4)
├── cycle_state.h/.cpp   stato in memoria RTC e statistiche (§4.2, §5.6)
├── scheduler.h/.cpp     calcolo del prossimo risveglio e deep sleep a tempo (§5.4)
└── self_check.h/.cpp    verifiche automatiche del §5.4.1, compilate solo in lolin_d32_fast
```

- Tutte le costanti nuove (fuso, server NTP, timeout NTP, intervallo, tolleranza, sonno minimo, sonno di riserva, frequenza del blocco statistiche) nello stesso file di configurazione delle versioni precedenti, con il motivo in commento. I valori dell'ambiente `lolin_d32_fast` si scelgono con un flag di compilazione dell'ambiente, nello stesso file. Le costanti dell'ambiente normale restano accessibili anche nell'ambiente rapido, per le verifiche del §5.4.1.
- La logica di calcolo del sonno è una funzione pura (ora attuale e costanti come parametri → istante del prossimo risveglio), separata dalla chiamata di deep sleep.
- Intestazioni SPDX in ogni file; niente codice morto; niente funzioni fuori scopo (§1).

## 8. Criteri di accettazione

**Verificabili da chi implementa:**
- `pio run` compila senza errori e senza warning nel codice del progetto, per tutti e tre gli ambienti.
- Nessuna libreria esterna aggiunta; nessun `setInsecure`.
- La password della rete non compare mai in seriale né sul display (verifica sul codice).
- Costanti in un solo file; README, PROVENANCE.md e versione aggiornati a v0.3.0; README con l'esito della verifica del quarzo da 32,768 kHz (§2).

**Verificabili da Flavio al banco**, tutti con l'ambiente `lolin_d32_fast`:
1. **Verifiche automatiche**: tutte le righe del §5.4.1 (ora legale e calcolo del sonno con le costanti orarie) sono `OK`.
2. **Ingresso nel ciclo**: dopo il portale con i dati giusti, la seriale mostra la sincronizzazione NTP riuscita con l'ora locale corretta; la schermata 2 indica il prossimo aggiornamento a un minuto pari.
3. **Ciclo**: almeno 5 risvegli consecutivi, ciascuno entro la tolleranza dal minuto pari previsto; a nessun risveglio si apre il portale; la schermata 4 si aggiorna ogni volta e il contatore cresce; dopo 6 risvegli compare il blocco delle statistiche.
4. **Errore di rete**: con internet assente per un risveglio (dati mobili del router spenti), la schermata 4 mostra l'ultimo aggiornamento riuscito e `Ultimo tentativo HH:MM: errore (DNS)` o `(ora non ricevuta)`; al risveglio successivo, con internet tornato, l'errore sparisce.
5. **Router spento** per un risveglio: errore `rete non trovata`, la cornice dorme comunque fino al minuto pari successivo e poi recupera.
6. **RESET durante il ciclo**: si apre il portale con la schermata 1; lasciando passare l'inattività, la cornice rientra nel ciclo.
7. **Nessuna rete salvata** (dopo `pio run -e lolin_d32_fast -t erase`, lasciando scadere il portale): schermata 3 e nessun risveglio successivo.
8. In nessun caso la seriale mostra la password della rete di casa.
9. Staccando l'USB, sul display resta l'ultima schermata, coerente con lo stato reale.

L'ambiente normale a 60 minuti si compila ma **non si collauda** in questa versione (§10).

## 9. Procedura di prova passo passo (per Flavio)

1. Cablaggio invariato; batteria scollegata; D32 collegata via USB.
2. Per partire da zero: `pio run -e lolin_d32_fast -t erase`, poi `pio run -e lolin_d32_fast -t upload`.
3. Monitor seriale con orario e registrazione su file: `pio device monitor --filter time --filter log2file`. Il file del registro serve per copiare le righe nel registro del collaudo (§11).
4. Configurare la rete dal telefono come nella v0.2, poi eseguire i casi del §8 nell'ordine 1, 2, 3, 4, 5, 6, 7. La sessione dura circa un'ora.
5. A fine sessione, se il display resta inutilizzato a lungo: `pio run -e lolin_d32_clear -t upload`.

**Se qualcosa non va:**

| Sintomo | Cause probabili |
| --- | --- |
| A ogni risveglio si apre il portale | Causa del risveglio non riconosciuta o memoria RTC considerata non valida: controllare le righe della seriale sulla causa |
| Il monitor seriale perde la porta dopo il deep sleep | Comportamento del convertitore USB-seriale o del sistema operativo: riaprire il monitor; la cornice continua il ciclo |
| Risvegli sempre in anticipo di qualche secondo | Deriva del timer: annotare i valori, è il dato che serve |
| `ora non ricevuta` con internet funzionante | Porta UDP 123 filtrata dal router o server NTP non raggiungibile: annotare e provare con il server di riserva |
| Ora sbagliata di un'ora esatta | Fuso orario o ora legale: controllare le righe di verifica del §5.4.1 |

## 10. Limiti noti e decisioni rinviate

- **Ciclo reale a 60 minuti non collaudato** (deciso il 13/12/2026): niente prove notturne con il prototipo acceso e la seriale collegata. Il collaudo si limita all'ambiente rapido; la logica oraria è coperta dalle verifiche del §5.4.1, che usano la stessa funzione e le costanti dell'ambiente normale. Restano da osservare sul campo, con la batteria collegata (blocco 5 di `claude/TASKS.md`): deriva su sonni lunghi, allineamento all'ora piena nel tempo, comportamento su molte ore. Eventuali difetti si correggono allora.
- **Pausa notturna** (13/12/2026): saltare gli aggiornamenti di notte (per esempio dalle 0 alle 5) toglierebbe circa un quarto dei risvegli. Idea approvata, ma rinviata al blocco batteria: si decide con l'autonomia misurata. Nella v0.3 la cornice si aggiorna 24 ore su 24. La funzione di calcolo del sonno (§7) è il punto dove andrà aggiunta.
- **Correzione della deriva**: nessuna; si decide dopo aver visto i dati.
- **Riconnessione rapida e IP statico**: rinviati. Prima serve una misura di riferimento senza ottimizzazioni. L'IP statico non è adatto a un utente non tecnico.
- **Statistiche perse con RESET**: la memoria RTC si azzera; accettato, il registro completo è nel file del monitor seriale.
- **Ora legale reale**: verificata solo con istanti fissi (§5.4.1); il primo cambio reale sarà il 28 marzo 2027.
- **Consumo**: alimentazione USB, nessuna misura di corrente in questa versione (blocco batteria).

## 11. Collaudo al banco

*Da compilare dopo la prova.*

| Caso §8 | Esito | Righe della seriale / note |
| --- | --- | --- |
| 1. Verifiche automatiche | | |
| 2. Ingresso nel ciclo | | |
| 3. Ciclo | | |
| 4. Errore di rete | | |
| 5. Router spento | | |
| 6. RESET durante il ciclo | | |
| 7. Nessuna rete salvata | | |
| 8. Password mai in seriale | | |
| 9. Stacco dell'USB | | |

## 12. Revisioni

| Versione | Data | Modifica |
| --- | --- | --- |
| 0.3.0 | 13/12/2026 | Prima stesura |
| 0.3.0 | 13/12/2026 | Collaudo solo nell'ambiente `lolin_d32_fast`, senza la prova notturna a 60 minuti; aggiunte le verifiche automatiche del calcolo del sonno con le costanti orarie (§5.4.1); ciclo reale rinviato al blocco batteria (§10) |
