# Script Google di Almanacco

Questo script legge gli eventi del giorno dai tuoi calendari Google e li passa alla cornice. Gira nel **tuo** account Google: nessun altro server è coinvolto.

Serve un computer e circa un quarto d'ora. Non occorre saper programmare: si copia, si incolla e si preme qualche pulsante. I nomi dei pulsanti sono tra virgolette, prima in italiano e poi, tra parentesi, in inglese; Google ogni tanto li ritocca, quindi potresti trovarli scritti in modo un po' diverso.

**Che cosa può fare lo script**: solo leggere i calendari. Non può creare, modificare o cancellare eventi. Alla cornice manda titolo e orari; mai descrizione, luogo, partecipanti o nome del calendario.

## 1. Creare il progetto

1. Apri <https://script.google.com> ed entra con il tuo account Google.
2. Premi "Nuovo progetto" ("New project"). In alto, al posto di "Progetto senza titolo", scrivi `Almanacco`.
3. Si apre un file di nome `Codice.gs` (`Code.gs`) con poche righe. Cancella tutto e incolla l'intero contenuto di [Codice.gs](Codice.gs).
4. Nel menu a sinistra apri "Impostazioni progetto" ("Project Settings"), l'icona a forma di ingranaggio. Metti la spunta a "Mostra il file manifest "appsscript.json" nell'editor" ("Show "appsscript.json" manifest file in editor").
5. Torna a "Editor", l'icona con i simboli `< >`. Nell'elenco dei file ora c'è `appsscript.json`: aprilo, cancella tutto e incolla l'intero contenuto di [appsscript.json](appsscript.json). Questo file attiva anche il servizio Calendar di Google, che lo script usa per leggere gli eventi.
6. Salva con l'icona a forma di dischetto, oppure Ctrl+S (Cmd+S sul Mac).

## 2. Pubblicare come app web

1. In alto a destra premi "Esegui il deployment" ("Deploy") e scegli "Nuovo deployment" ("New deployment").
2. Accanto a "Seleziona tipo" ("Select type") premi l'ingranaggio e scegli "App web" ("Web app").
3. Controlla le due voci, che arrivano già giuste dal manifest:
   - "Esegui come" ("Execute as"): **te stesso** ("Me"), con il tuo indirizzo;
   - "Chi può accedere" ("Who has access"): **"Chiunque"** ("Anyone"). Attenzione: **non** "Chiunque abbia un Account Google" ("Anyone with Google account"), perché la cornice non ha un account.
4. Premi "Esegui il deployment" ("Deploy").

"Chiunque" significa che chiunque può *bussare* all'indirizzo. Per avere gli eventi serve anche la chiave, che conosci solo tu.

## 3. Autorizzare

Google chiede il permesso di leggere i calendari:

1. premi "Autorizza accesso" ("Authorize access") e scegli il tuo account;
2. può comparire l'avviso "Google non ha verificato questa app" ("Google hasn't verified this app"). Compare perché lo script è personale e nessuno lo ha sottoposto al controllo di Google. **Si prosegue solo perché il codice è il tuo**, incollato da te poco fa: davanti allo stesso avviso per un'app altrui, fermati. Premi "Avanzate" ("Advanced"), poi "Vai a Almanacco (non sicura)" ("Go to Almanacco (unsafe)");
3. il permesso richiesto è vedere i calendari, in sola lettura. Premi "Consenti" ("Allow").

Alla fine Google mostra l'**URL dell'app web**, che finisce con `/exec`. Copialo: serve subito, al passo 4. Se hai già chiuso la finestra, lo ritrovi in "Esegui il deployment" ("Deploy") > "Gestisci deployment" ("Manage deployments").

## 4. Ottenere il codice unico

### Salvare l'indirizzo dell'app

Lo script deve conoscere il proprio indirizzo pubblicato. Quando lo si esegue dall'editor Google può non fornirglielo, quindi lo scrivi tu, una volta sola:

1. apri "Impostazioni progetto" ("Project Settings") e scorri fino a "Proprietà script" ("Script properties");
2. premi "Aggiungi proprietà script" ("Add script property");
3. come proprietà scrivi `URL_APP`, come valore incolla l'URL dell'app web, quello che finisce con `/exec`;
4. premi "Salva proprietà script" ("Save script properties").

### Eseguire `configura`

1. Torna all'editor e apri `Codice.gs`.
2. In alto, nel menu a discesa accanto a "Esegui" ("Run") e "Debug", scegli la funzione `configura`.
3. Premi "Esegui". Se Google chiede di nuovo l'autorizzazione, ripeti il passo 3 della guida ("Autorizzare").
4. In basso si apre il "Log di esecuzione" ("Execution log"), con l'elenco dei calendari e il **codice unico**:

   ```
   https://script.google.com/macros/s/.../exec#...
   ```

5. Copia **tutta** la riga, compresi il `#` e quello che segue.

**Tratta il codice come una password**: chi lo possiede legge i tuoi eventi. Non pubblicarlo e non lasciarlo in una chat condivisa.

**Al posto del codice c'è un avviso?** `URL_APP` manca oppure non finisce con `/exec`: ricontrolla la proprietà e di averla salvata, poi esegui di nuovo `configura`.

### Collegare la cornice

Premi RESET sulla cornice, collega il telefono o il computer alla sua rete `Almanacco-XXXX`, apri `http://192.168.4.1` e incolla il codice in "Codice di collegamento". Se la rete di casa è già salvata, lascia vuoto il nome della rete. Copia il codice sul telefono **prima** di collegarti alla rete della cornice, perché da lì può mancare internet.

## 5. Scegliere i calendari

All'inizio lo script legge solo il calendario principale. Per sceglierne altri:

1. esegui `configura`: ogni calendario compare con il suo identificativo e con `[attivo]` oppure `[ - ]`;
2. in "Impostazioni progetto" > "Proprietà script" aggiungi la proprietà `CALENDARI`;
3. come valore scrivi gli identificativi separati da una virgola, per esempio `nome@gmail.com, abc123@group.calendar.google.com`. Se vuoi anche il calendario principale, mettilo nell'elenco;
4. esegui di nuovo `configura` per controllare. Un identificativo sbagliato viene segnalato.

Vale subito, dal prossimo aggiornamento della cornice: non serve ripubblicare lo script né toccare la cornice.

## 6. Controllare che funzioni

| Funzione | Che cosa fa |
| --- | --- |
| `provaOggi` | Stampa la risposta che la cornice riceverebbe per oggi |
| `verifica` | Prova le regole con eventi finti; l'ultima riga deve dire `0 ERRORE`. Una riga "Calendario non letto" con "errore previsto" fa parte della prova |

Aprendo nel browser l'URL che finisce con `/exec`, **senza** `#` e chiave, si deve leggere `{"v":1,"ok":false,"errore":"metodo"}`: vuol dire che l'app è pubblicata.

## 7. Aggiornare lo script

Salvare non basta: la cornice usa l'ultima versione **pubblicata**. Va creata una nuova versione **dello stesso deployment**, perché un deployment nuovo avrebbe un altro URL: dovresti correggere `URL_APP`, eseguire di nuovo `configura` e inserire il nuovo codice nella cornice.

1. Incolla il nuovo `Codice.gs` (e `appsscript.json`, se è cambiato) e salva.
2. "Esegui il deployment" > "Gestisci deployment" ("Manage deployments").
3. Seleziona il deployment attivo e premi "Modifica" ("Edit"), l'icona a forma di matita.
4. In "Versione" ("Version") scegli "Nuova versione" ("New version"), poi premi "Esegui il deployment" ("Deploy").

## 8. Cambiare la chiave o revocare l'accesso

- **Il codice è finito in mani sbagliate**: esegui `nuovaChiave`. Il codice vecchio smette subito di funzionare. Copia quello nuovo e inseriscilo nella pagina della cornice, dopo RESET.
- **Spegnere tutto**: "Gestisci deployment", seleziona il deployment e scegli "Archivia" ("Archive"). La cornice mostrerà un errore.
- **Togliere il permesso allo script**: dalla pagina <https://myaccount.google.com/permissions> rimuovi l'accesso di `Almanacco`.

## 9. Problemi comuni

| Che cosa vedi | Causa probabile e rimedio |
| --- | --- |
| `configura` non stampa il codice | Manca la proprietà `URL_APP`, o non finisce con `/exec` (passo 4) |
| Cornice: `accesso negato` | L'accesso non è "Chiunque": correggilo in "Gestisci deployment" (passo 2), con una nuova versione |
| Cornice: `HTTP 404` | Deployment archiviato o codice copiato a metà: esegui `configura` e ricopia tutto |
| Cornice: `chiave errata` | Chiave cambiata con `nuovaChiave`, o codice copiato a metà |
| Cornice: `errore dello script` o `risposta non valida` | Apri "Esecuzioni" ("Executions") nel menu a sinistra dell'editor e guarda l'errore dell'ultima esecuzione |
| Cornice: "calendari non letti" | Un identificativo in `CALENDARI` è sbagliato, oppure quel calendario non è più condiviso con te: esegui `configura` |
| Le modifiche allo script non hanno effetto | Manca la nuova versione dello stesso deployment (passo 7) |
| Nel registro: `Calendar is not defined` | Il servizio Calendar non è attivo: incolla di nuovo `appsscript.json` (passo 1), salva e crea una nuova versione (passo 7) |
| Manca un evento | Hai rifiutato l'invito? (Conta solo la tua risposta, non quella di chi condivide il calendario con te.) Il calendario è `[attivo]`? Gli eventi già finiti restano nella risposta, ma la cornice non li mostra |

## Licenza

GPL-3.0-or-later, come il firmware. Copyright (C) 2026 Flavio Gambardella.
