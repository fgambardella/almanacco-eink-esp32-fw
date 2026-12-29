# Almanacco firmware v0.4.0: resoconto dell'implementazione

*27 dicembre 2026 · Claude Code (Claude Opus 5.6) con Flavio Gambardella*

Comportamento, costanti e collaudo sono nella specifica: [docs/specs/almanacco-spec-fw-v0.4-eventi.md](../specs/almanacco-spec-fw-v0.4-eventi.md). Qui solo ciò che lì non c'è.

## Decisioni di Flavio durante l'implementazione

| Domanda | Scelta |
| --- | --- |
| Codice nuovo rifiutato con il WiFi giusto: l'hotspot si spegne? | **Resta aperto**, entro i limiti di 5 e 15 minuti. Se scadono si prova il collegamento salvato in precedenza |
| Google rifiuta il codice già salvato, senza un codice nuovo: l'hotspot si spegne? | **Resta aperto** anche in questo caso. Per un errore passeggero (rete, tempo scaduto, HTTP 429 o 5xx, errore interno) si spegne dopo 10 s |
| Eventi ricevuti ma ora mai sincronizzata: che cosa mostra "Aggiornato alle"? | **"Ora non disponibile"**, seguito dalla data ricevuta e dagli eventi |
| ArduinoJson | Autorizzata la 7.4.3, che corregge il problema di sicurezza del 2/3/2026 |

## Scelte da confermare

Dettagli che la specifica non fissa, risolti nel modo più semplice:

- **Rimozione del collegamento**: ha effetto solo se la prova del WiFi riesce, come ogni altro salvataggio. Codice nuovo e casella di rimozione insieme sono rifiutati con un messaggio.
- **WiFi fallito**: il codice nuovo non è stato provato e non si salva. **DNS fallito**: si salva con avviso, come da tabella.
- **"Mai aggiornato"** sulla schermata 4, dopo un errore, se dal RESET non è mai riuscito un aggiornamento.
- **Riga "Internet" della schermata 2** con il calendario collegato: OK se almeno una connessione sicura a Google è riuscita, anche se poi gli eventi sono falliti.
- **Chiave di lunghezza sbagliata**: messaggio "Codice non valido", non "Manca la chiave".

## Scelte tecniche

- **HTTP scritto nel progetto** (`http_reader`) invece di `HTTPClient`: servono insieme un tempo massimo complessivo, un limite al corpo durante la lettura, anche a blocchi, e nessun reindirizzamento automatico.
- **Nome risolto da noi** e connessione all'indirizzo, con il nome host passato al TLS per la verifica del certificato: così anche il DNS rispetta il tempo complessivo.
- **Un solo posto per la lista** (`event_source::sharedList()`), in memoria statica: 6,5 KB fuori dallo stack e nessuna allocazione che possa fallire.
- **Stack del task principale a 12 KB** (erano 8), come il task della prova nel portale: due connessioni TLS e il JSON nella stessa veglia.
- **Inizio dopo la fine ammesso**: la notte del ritorno all'ora solare un evento può andare dalle 02:30 alle 02:15. Rifiutarlo farebbe scartare tutta la giornata.
- **Controllo dell'anticipo in due tempi**: la decisione si prende subito dopo l'NTP, così la radio si spegne senza chiedere gli eventi; stampe e correzione della deriva vengono dopo, con la stessa ora.
- **Lo script legge un giorno in più per parte** e poi filtra: gli eventi di tutto il giorno di calendari con un altro fuso hanno confini diversi.

## Correzioni dopo il collaudo al banco

- **Pagina, esito visibile** (segnalato da Flavio, 27/12/2026): premendo "Mantieni questa rete", in cima, l'esito compariva in fondo e non si vedeva. Ora la pagina scorre fino al riquadro quando il messaggio cambia, ma non a ogni aggiornamento dello stato. Provato in un browser a 375×812 con una cornice finta.
- **Guida dello script**: `URL_APP` è diventato un passo normale, prima di `configura`, perché al collaudo Google non ha fornito l'indirizzo dall'editor.

## Verifiche fatte da Claude Code

- Verifiche automatiche del firmware eseguite sul computer: **125 OK, 0 ERRORE** (44 della v0.3.1, 81 nuove).
- Richiesta degli eventi con connessioni finte, 14 controlli riusciti: reindirizzamento, chiave assente dalla seconda richiesta, mai due sessioni insieme, chiave e indirizzi assenti dalla seriale, scadenza dei 20 s, corpo troppo grande, secondo reindirizzamento non seguito.
- Script eseguito con Node.js e servizi Google finti: `verifica` **40 OK, 0 ERRORE**, più `configura` con URL assente, `/dev` ed `/exec`.
- Pagina provata in un browser con una cornice finta: codice sbagliato, rifiutato, salvato con avviso, rimosso.
- Tre ambienti compilati senza errori né warning nel codice del progetto.
- Flash: `lolin_d32` 1 437 257 byte (73,1 %, era 69,3 %), `lolin_d32_fast` 1 463 313 (74,4 %), `lolin_d32_clear` 524 008 (26,7 %).
- Nessun `setInsecure`; nessun segreto nel repository.

Il collaudo al banco, fatto poi con Flavio, è nel §12 della specifica. AddressSanitizer non parte su questa versione di macOS: le prove sul computer hanno usato solo UndefinedBehaviorSanitizer.
