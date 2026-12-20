# Almanacco firmware v0.3.1: resoconto dell'implementazione

*20 dicembre 2026 · Claude Code (Claude Opus 5.5) con Flavio Gambardella*

Comportamento, costanti, collaudo e decisioni aperte sono nella specifica: [docs/specs/almanacco-spec-fw-v0.3.1-ntp-puntualita.md](specs/almanacco-spec-fw-v0.3.1-ntp-puntualita.md). Qui solo ciò che lì non c'è.

## Scelte tecniche

- **Socket UDP di lwIP** (`lwip_socket`, `lwip_sendto`, `lwip_recvfrom` con il timeout di ricezione `SO_RCVTIMEO`) invece di `WiFiUDP`: `recvfrom()` ritorna appena arriva la risposta, quindi l'andata e ritorno si misura senza attese a passi fissi, e l'indirizzo del mittente arriva insieme al pacchetto. Una prima versione con `select()` occupava solo 172 byte in più.
- **Risoluzione del nome NTP**: la stessa funzione del passo 3 (`connectivity_check::resolveName`, client DNS di lwIP con timeout fissato da noi), senza svuotare la cache.
- **Timestamp di trasmissione della richiesta**: l'ora interna, come chiede la RFC 4330. Il server lo ricopia nell'origine e così si riconosce la risposta giusta; non serve che l'ora sia giusta (dopo un RESET è il 1970).
- **Ordine dei controlli sulla risposta**: lo strato 0 si controlla prima dell'indicatore di salto, così un kiss-o'-death (che di solito ha anche "non sincronizzato") viene riconosciuto e il suo codice stampato.
- **Ora reale stimata**: finché non arriva l'ora NTP, l'ora reale è l'ora interna meno l'anticipo accumulato secondo la deriva stimata (`internalAheadUs` in memoria RTC, azzerato a ogni sincronizzazione). L'ora interna non viene mai corretta a stima, così la misura della deriva resta quella della v0.3.
- **Deriva misurata "come oggi"**: scarto diviso per la somma dei sonni **programmati**, come nella v0.3, per avere numeri confrontabili con il collaudo precedente. Rispetto al modello del §5.4 (durata reale = misurata / (1 + deriva)) la stima risulta più bassa di circa d² (0,017 punti a +1,3 %): circa 0,6 s su un'ora, coperti dal margine di 30 s.
- **Ritardo sull'ora**: misurato sull'istante del risveglio (ora NTP meno il tempo dall'avvio del chip), come la "Puntualità" della v0.3, coerente con l'esempio "+1,8 s" della specifica. Il **controllo dopo l'NTP** usa invece l'ora vera al momento del controllo, cioè quando la cornice comincia a lavorare: un ritardo negativo di qualche secondo non fa danni se l'aggiornamento parte comunque dopo l'ora piena.
- **Breve sonno dopo l'NTP**: avviene dopo la misura della deriva e l'aggiornamento della stima, così il sonno è già corretto con la misura di questa veglia. Le misure della veglia entrano nelle statistiche; esito dell'ultimo tentativo, contatore dei falliti e ora piena dell'ultimo aggiornamento riuscito restano quelli della veglia precedente, perché l'aggiornamento non c'è stato.

## Scostamenti dalla specifica

| Specifica | Implementazione |
| --- | --- |
| §3.1: attesa di 2 s per la risposta | Gli stessi 2 s valgono anche per la risoluzione del nome di ciascun server (la specifica non fissava un limite); ogni passo è comunque troncato al tetto di 5 s |
| §3.2: un pacchetto da un mittente diverso | Considerato la risposta (scartata, si passa al server di riserva), come dice il testo; non si resta in attesa di un altro pacchetto |
| §5.5: contatori | `Risveglio N` conta tutti i risvegli dal timer, compresi quelli finiti con un breve sonno |
| §5.5: riga riassuntiva | Con un errore inizia con `esito errore (<passo>)`, come nella v0.3; con NTP saltato per il DNS dice `NTP non tentato (DNS fallito)` |
| Seriale | Righe in più: ora reale stimata del risveglio e ora piena di riferimento nella prima riga, `Ritardo sull'ora piena delle HH:MM`, `Deriva stimata: ... (era ..., misura ...)`, `Deep sleep per X s reali, Y s programmati` |
| §7 | 24 casi della specifica (dopo la revisione del 20/12) più 20 aggiunti: sonno all'ora piena esatta, mezzo secondo prima e al margine, tre con le costanti rapide (margine 2 s), deriva 0, prima misura, anomalia negativa, controllo dopo l'NTP senza ora piena di riferimento, 7 pacchetti NTP (versione 3, codice non stampabile, strato 16, 47 byte, modalità client, versione 2, trasmissione a zero), la richiesta, due casi di era. Totale 44 |

## Modifica alla specifica: dal controllo prima della radio a quello dopo l'NTP

Decisa da Flavio il 20/12/2026, durante l'implementazione; annotata nel §5.4 e nel §13 della specifica.

**Il problema.** Il §5.4 della prima stesura stimava, prima di accendere la radio, l'ora reale del risveglio con l'ora interna e la deriva stimata, e rimandava a dormire la cornice se la stima cadeva prima dell'ora piena. I registri del collaudo v0.3 mostrano che al risveglio l'ora interna segna **sempre** l'istante programmato più 2,1 s di avvio (12 risvegli su 12), mentre l'NTP ha mostrato anticipi veri tra 0,6 e 2,3 s. Timer del deep sleep e ora interna contano con lo stesso oscillatore: se il timer corre avanti, corre avanti anche l'ora interna. La stima coincideva quindi per costruzione con l'istante pianificato e il controllo non poteva mai scattare; il caso 4 del §9 non si sarebbe mai presentato.

**La soluzione.** Il controllo prima della radio è stato tolto. Resta la stima dell'ora reale, che serve a pianificare il sonno quando l'NTP fallisce. Il controllo si fa **dopo l'NTP**, con l'ora vera: se la cornice è ancora prima dell'ora piena di riferimento non aggiorna il display (dalla v0.4 non chiederà i dati), dorme fino all'ora piena più il margine con la deriva appena aggiornata, e al risveglio ripete il ciclo completo. Al massimo due volte di seguito, poi `anticipo non corretto` e si prosegue. Tra le tre alternative proposte (breve sonno, attesa da sveglia senza radio, attesa con la radio accesa) Flavio ha scelto il breve sonno: costa una seconda connessione, circa 5 s di radio, ma solo nei rari casi in cui serve.

**Quando succede.** Quasi solo al primo risveglio dopo il portale o un RESET, con la deriva stimata ancora a 0, nel ciclo orario: il risveglio può arrivare fino a circa 47 s prima del previsto, cioè 17 s prima dell'ora piena; con circa 8 s tra risveglio e NTP, si corregge se l'anticipo supera i 38 s circa. Nel ciclo rapido non succede (anticipo massimo circa 2,5 s), quindi il caso 4 del §9 è diventato "nessun breve sonno al banco" e la logica è provata dalle verifiche automatiche.

**Codice toccato**: `scheduler` (via `checkBeforeRadio`, nuove `estimateRealWakeUs` e `checkAfterSync`), `main.cpp` (via il breve sonno all'inizio del risveglio, nuovo passo 8 dopo l'NTP), commenti e testi di statistica in `cycle_state`, verifiche automatiche (4 casi nuovi del controllo dopo l'NTP al posto dei 2 del controllo prima della radio, che restano come casi della stima dell'ora reale).

## Verifiche fatte da Claude Code

- Verifiche automatiche del §7 compilate ed eseguite sul computer (clang di macOS, intestazioni finte in `.pio/hosttest/`, fuori dal repository): **44 OK, 0 ERRORE**, senza warning con `-Wall -Wextra`.
- Controllo di sintassi di `main.cpp` e `cycle_state.cpp` con le stesse intestazioni finte: nessun errore né warning.
- Nessuna chiamata `esp_sntp_*`, `configTime`, `configTzTime` o `setInsecure` nel firmware (ricerca nel codice).
- Password di casa: nessuna nuova riga di seriale o del display la usa (lettura del codice).
- Compilazione dei tre ambienti con PlatformIO senza errori né warning nel codice del progetto (`-Wall -Wextra`). Due warning (`snprintf` troncato in `self_check.cpp`, buffer troppo piccoli per le righe di dettaglio delle verifiche) sono stati corretti.
- Flash: `lolin_d32` 1 362 129 byte (69,3 %, era 68,9 % con la v0.3.0), `lolin_d32_fast` 1 371 833 byte (69,8 %), `lolin_d32_clear` 522 756 byte (26,6 %). La specifica si aspettava di non aumentare: gli 8 KB in più sono il client NTP (circa 5 KB) e le funzioni socket UDP di lwIP (circa 3 KB), che prima non erano collegate; il codice SNTP tolto pesava meno.
- Simboli SNTP nel firmware: restano solo `sntp_setserver` e due variabili (circa 200 byte), usati dal client DHCP di lwIP per memorizzare i server NTP del router (`CONFIG_LWIP_DHCP_GET_NTP_SRV` del core precompilato). Il client SNTP non c'è e il firmware non legge quei server.

## Non verificato

- Tutto il comportamento sulla scheda: client NTP sulla rete vera, tempi di radio, correzione del sonno, schermata 4 (collaudo del §9).
- Il breve sonno dopo l'NTP su una scheda vera: al banco non si presenta (§5.4 della specifica); si vedrà nel rodaggio a 60 minuti.
