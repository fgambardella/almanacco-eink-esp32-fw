# Almanacco firmware v0.5.0: resoconto dell'implementazione

*28 dicembre 2026 · Claude Code (Claude Opus 5.6) con Flavio Gambardella*

Comportamento e costanti sono nella specifica: [docs/specs/almanacco-spec-fw-v0.5-meteo.md](specs/almanacco-spec-fw-v0.5-meteo.md). Qui solo ciò che lì non c'è. **Il collaudo al banco è ancora da fare.**

## I CAP

Open-Meteo dichiara di accettare i CAP, ma per l'Italia ne conosce pochissimi. Il 28/12/2026, su 21 provati con `countryCode=IT`, hanno dato un risultato solo 47121 e 47122 (Forlì) e 10121 (Torino); niente per 03100, 00118, 20019, 70121, 80121 e gli altri. Non potevano essere il rimedio per chi sbaglia le prime lettere: su decisione di Flavio il CAP è uscito da etichette e messaggi della pagina. La ricerca di 5 cifre funziona ancora, se Open-Meteo conosce il CAP.

## Decisioni di Flavio durante l'implementazione

| Domanda | Scelta |
| --- | --- |
| Versione della lettura nello script | **D**: servizio Calendar avanzato, conta la risposta all'invito di chi esegue lo script. Misure nel §3 della specifica |
| Pochi CAP riconosciuti da Open-Meteo | CAP tolto da etichette e messaggi |

## Scelte da confermare

Dettagli che la specifica non fissa:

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
| Memoria libera minima nel ciclo | 85-86 KB | da misurare |
| Memoria libera minima con l'hotspot | 51 KB | da misurare; sotto 30 KB ci si ferma |

UndefinedBehaviorSanitizer attivo nelle prove sul computer; AddressSanitizer non parte su questa versione di macOS.
