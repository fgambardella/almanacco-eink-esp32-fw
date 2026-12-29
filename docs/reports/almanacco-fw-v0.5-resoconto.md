# Almanacco firmware v0.5.0: resoconto dell'implementazione

*28 dicembre 2026 · Claude Code (Claude Opus 5.6) con Flavio Gambardella*

Comportamento e costanti sono nella specifica: [docs/specs/almanacco-spec-fw-v0.5-meteo.md](../specs/almanacco-spec-fw-v0.5-meteo.md). Qui solo ciò che lì non c'è. **Collaudo al banco superato il 29/12/2026**: esiti e misure nel §13 della specifica.

## I CAP

Open-Meteo dichiara di accettare i CAP, ma per l'Italia ne conosce pochissimi. Il 28/12/2026, su 21 provati con `countryCode=IT`, hanno dato un risultato solo 47121 e 47122 (Forlì) e 10121 (Torino); niente per 03100, 00118, 20019, 70121, 80121 e gli altri. Non potevano essere il rimedio per chi sbaglia le prime lettere: su decisione di Flavio il CAP è uscito da etichette e messaggi della pagina. La ricerca di 5 cifre funziona ancora, se Open-Meteo conosce il CAP.

## Decisioni di Flavio durante l'implementazione

| Domanda | Scelta |
| --- | --- |
| Versione della lettura nello script | **D**: servizio Calendar avanzato, conta la risposta all'invito di chi esegue lo script. Misure nel §3 della specifica |
| Pochi CAP riconosciuti da Open-Meteo | CAP tolto da etichette e messaggi |

## Scelte dell'implementazione

Dettagli che la specifica non fissava, **tutti confermati da Flavio il 29/12/2026**:

- **Sigla della provincia**: Open-Meteo dà "Provincia di Frosinone", l'esempio della specifica è "FR". C'è una tabella delle sigle; per le province sarde nate da poco si mostra il nome per esteso.
- **5 cifre senza risultati**: "Nessun comune trovato per "03100". Scrivi il nome del comune."
- **"Prime 4 lettere"**: si contano solo le lettere, non gli spazi e gli apostrofi. Altrimenti "San Giovanini" cercherebbe soltanto "San".
- **Scaricamento previsto ma rete assente**: vale come fallito, quindi si riprova dopo un'ora e non dopo tre.
- **Rimozione della località**: ha effetto solo se la prova del WiFi riesce, come per il calendario.
- **Prova del meteo nel portale**: i dati si buttano, perché la memoria RTC riparte da zero. Il primo risveglio scarica sempre.
- **Riga riassuntiva**: oltre ai tre testi previsti, `meteo non impostato` senza località e `meteo non richiesto` se non si è potuto scaricare e in memoria non c'è nulla.
- **Schermata 4 con il meteo**: titolo, ora e data più stretti, al massimo 6 eventi. Senza località resta quella della v0.4, con 8 eventi. Dopo un errore degli eventi il meteo sta sotto "Ultimo tentativo".

## Scelte tecniche

- **`https_client`**: la connessione sicura degli eventi è diventata comune a eventi, meteo e ricerca. Certificato, tempo complessivo e chiusura prima della connessione successiva stanno in un posto solo.
- **Lettura in streaming**: ArduinoJson legge dalla connessione, attraverso il lettore HTTP che gestisce i blocchi e conta i byte. In memoria restano al massimo 512 byte di corpo e i soli campi filtrati.
- **Date di minima e massima**: si ricavano con `utc_offset_seconds`, non con il fuso della cornice. Il giorno del cambio dell'ora Open-Meteo fa cominciare i giorni con lo scarto del momento della richiesta: con il fuso vero la data slitterebbe al giorno prima. C'è una verifica per il 28/03/2027.
- **Coordinate in centesimi di grado**, come numeri interi: il confronto tra località è esatto.

## Verifiche fatte da Claude Code

- Verifiche degli eventi e del meteo eseguite sul computer: **173 OK, 0 ERRORE** (81 della v0.4, 92 nuove). Le 44 della v0.3.1 non sono cambiate e si eseguono sulla scheda: il totale atteso è **217**.
- Rete finta sul computer: risposta vera a pezzi di 13 byte, troncata, bloccata (si ferma a 6 s), HTTP 429, reindirizzamento, corpo di 17 KB. I dati in memoria restano intatti dopo ogni errore.
- Pagina provata in un browser con una cornice finta: suggerimenti, CAP, nessun risultato, errore di rete, scelta mancante, testo troppo corto, scelta riuscita.
- Tre ambienti compilati senza errori né warning. Nessun `setInsecure`, nessuna libreria nuova.
- Script: `verifica` 49 OK, 0 ERRORE, confermato da Flavio nell'editor di Google, compreso un invito vero rifiutato.

| Misura | v0.4 | v0.5 |
| --- | --- | --- |
| Flash `lolin_d32` | 1 437 257 byte (73,1 %) | 1 533 901 byte (78,0 %) |
| Flash `lolin_d32_fast` | 1 463 313 byte (74,4 %) | 1 598 257 byte (81,3 %) |
| Memoria RTC, stato del ciclo | non annotata | 576 byte su 8 KB, di cui 200 di meteo |
| Memoria libera minima nel ciclo | 85-86 KB | 80 KB |
| Memoria libera minima con l'hotspot | 51 KB | 47 KB (limite 30 KB) |

UndefinedBehaviorSanitizer attivo nelle prove sul computer; AddressSanitizer non parte su questa versione di macOS.

## Guasti reali della rete durante il collaudo

### Primo errore, alle 00:24

*29/12/2026, risveglio 3 delle 00:24, ciclo rapido da 2 minuti. Guasto non provocato: Flavio ha segnalato un problema alla propria rete.*

| Risveglio | WiFi | Eventi | Meteo | Radio accesa | Deriva stimata |
| --- | --- | --- | --- | --- | --- |
| 2, 00:22 | OK, -66 dBm | OK | in memoria (00:20) | 8,5 s | +2,01 % |
| **3, 00:24** | **errore, codice 4, dopo 1317 ms** | non richiesti | scaricamento previsto ma impossibile; in memoria (00:20) | **1,4 s** | +2,01 %, invariata |
| 4, 00:26 | OK, -62 dBm | OK | OK, scaricato di nuovo | 11,7 s | +1,77 % |

**Che cosa dice il registro**

- `Passo 1 (associazione): ERRORE associazione non riuscita (codice WiFi 4), 1317 ms`. Per ESP-IDF il codice 4 è una disassociazione per inattività (il vecchio nome è "associazione scaduta"). Non è una rete non trovata (201, router spento nella v0.3) né una password errata (15, nella v0.2).
- **La causa non si può stabilire dal registro**: il codice dice come è finito il collegamento, non perché. Il segnale di quel tentativo non è annotato; nei risvegli vicini era tra -55 e -66 dBm.
- Flavio riferisce che **anche altri dispositivi si sono scollegati**: il problema era quindi con ogni probabilità nella rete o nel router, non nella cornice. Che cosa sia successo di preciso non si sa.

**Come ha reagito la cornice**

- Un solo tentativo, poi radio spenta: un guasto di questo tipo costa meno radio di un risveglio riuscito.
- Meteo calcolato dai dati in memoria. Lo scaricamento mancato è stato ripetuto al risveglio successivo, senza aspettare il terzo: conferma dal vero della scelta "scaricamento previsto ma rete assente".
- Orario tenuto dall'ora interna: risveglio delle 00:26 con 3,8 s di ritardo sull'ora piena. La deriva è stata poi misurata correttamente su 2 sonni.
- Rientro da sola al risveglio dopo, senza RESET. Refresh riuscito anche durante il guasto.

### Secondo errore, alle 01:08

Primo risveglio dopo la rimozione della località: `rete non trovata (codice WiFi 201)` dopo 2,4 s, radio accesa 2,5 s. Qui la cornice non ha proprio visto la rete, come con il router spento nella v0.3. Anche questa volta si è ripresa da sola al risveglio successivo, delle 01:10.

### Quanto è costata la rete lenta

Flavio ha fornito le durate di esecuzione dello script registrate da Google. Le 28 esecuzioni corrispondono una per una alle 28 richieste della cornice: nessuna persa o ripetuta. "Fuori dallo script" è il totale misurato dalla cornice meno la durata di Google: comprende le due connessioni sicure, il trasferimento e l'attesa dei server di Google.

| Medie | Script (Google) | Fuori dallo script | Totale | Massimo totale |
| --- | --- | --- | --- | --- |
| Dalle 00:32 alle 00:44 (7) | 1,3 s | **6,8 s** | 8,1 s | 11,5 s |
| Resto della prova (21) | 1,3 s | **3,7 s** | 5,0 s | 6,1 s |
| Tutte (28) | 1,3 s | 4,5 s | 5,8 s | 11,5 s |

- **Lo script non c'entra**: nei due periodi dura lo stesso. Il rallentamento è tutto fuori.
- **Costo del periodo lento**: circa **3,1 s in più** per risveglio, fino a 6,5 s nel caso peggiore (00:38). Quasi tutto (2,6 s su 3,1) è nella seconda connessione, quella che scarica la risposta.
- **Costo di fondo**: anche nel caso migliore restano 3,1 s fuori dallo script. Non si possono attribuire al guasto: sono il prezzo delle due connessioni.
- **Non è il segnale WiFi**: nel periodo lento era tra -57 e -69 dBm, come nel resto della prova.
- **Che cosa non si può dire**: le misure non separano WiFi di casa, linea del router e server di Google. I due errori di collegamento e gli altri dispositivi scollegati fanno pensare alla rete di casa, ma non lo dimostrano. Il periodo lento è stato scelto guardando i dati, quindi il confronto è indicativo.
- **Confronto con la v0.4** (27/12, script precedente): totale medio 5,6 s su 33 richieste. Fuori dal periodo lento la v0.5 sta a 5,0 s.

### Limiti emersi

Flavio li considera accettabili per la v0.5: nessuna modifica al firmware, se ne riparla più avanti.

- Con il ciclo vero da un'ora, un errore così breve lascia `Eventi non disponibili` **per un'ora**, perché non c'è un secondo tentativo e gli eventi precedenti non si conservano. È il comportamento previsto dalle specifiche v0.3 e v0.4; la gestione completa è rimandata al task 9.
- La riga riassuntiva dice `associazione rifiutata` per ogni errore WiFi non classificato: qui è più precisa di quanto il registro permetta di affermare.
- Il registro non distingue tra "mai associata" e "associata e subito scollegata": il codice tratta i due casi, ma stampa la stessa riga.
