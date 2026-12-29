# Almanacco firmware: specifica v0.5 "Meteo del giorno"

*Versione 0.5.0 · 28 dicembre 2026 · Autore della specifica: Flavio Gambardella con Claude · Licenza del firmware e dello script: GPL-3.0-or-later*

Questa specifica descrive **solo il comportamento** della v0.5. Parte dal firmware v0.4.0 (specifica `claude/almanacco-spec-fw-v0.4-eventi.md`). Tutto ciò che qui non è detto resta come nella v0.4. Va implementata in una sessione di Claude Code nuova, seguendo le regole del §0.

---

## 0. Regole clean room per chi implementa

1. Valgono tutte le regole del §0 delle specifiche precedenti: **non cercare, aprire, clonare né citare** il progetto `kristiantm/eink-family-calendar-esp32`, il suo Google Script, il suo tutorial su Instructables o altri progetti di "e-ink family calendar".
2. **Fonti ammesse**, in aggiunta a quelle precedenti: documentazione ufficiale di Open-Meteo (Forecast API, Geocoding API, termini d'uso, licenza); tabella dei codici meteo WMO riportata da Open-Meteo; documentazione ufficiale di Google sul servizio Calendar avanzato e sulla Calendar API.
3. **Nessuna libreria esterna nuova**.
4. Ogni fonte consultata va annotata in `PROVENANCE.md`.
5. Se manca un dettaglio, **chiedere a Flavio**, non dedurlo da progetti simili.
6. Commenti nel codice **in italiano**, spiegando il perché dei passaggi legati a date, memoria e radio.

## 1. Obiettivo

- La cornice chiede il meteo **direttamente a Open-Meteo**, ogni 3 ore, e conserva i valori orari in memoria RTC.
- A ogni aggiornamento calcola, senza rete, le condizioni peggiori **da adesso a fine giornata** e le mostra sulla schermata di prova.
- La località si imposta nella pagina di configurazione, scrivendo il comune e **scegliendo da un elenco**.
- Lo script Google legge i calendari più in fretta (§3).

Il meteo è una **funzione secondaria e un'indicazione di massima**: se manca o è lento, tutto il resto funziona e si mostra lo stesso.

**Fuori dallo scopo**: icone; schermata della giornata, lettere accentate e zona sicura (v0.6); vento, umidità, temperatura attuale; allerte; posizione dal GPS del telefono (i browser la concedono solo alle pagine HTTPS, il portale è in HTTP); nuovi tentativi nella stessa veglia; conservazione degli eventi dopo un errore (task 9).

## 2. Hardware e toolchain

Invariati. Annotare l'occupazione della flash (73,1 % dopo la v0.4), la memoria RTC usata e la memoria libera minima, nel ciclo (85-86 KB nella v0.4) e con l'hotspot acceso (51 KB). Se con l'hotspot acceso scende sotto 30 KB, fermarsi e chiedere a Flavio.

## 3. Script Google: lettura più veloce

**Si fa e si misura per prima, da sola**, così il suo effetto non si confonde con quello del meteo.

**Punto di partenza** (registro di Google del 27/12/2026): 0,53 s in media con la chiave sbagliata, cioè senza leggere calendari; 3,35 s con due calendari e 8 eventi. La lettura pesa quindi fino a 2,8 s. Altri 1,9 s circa misurati dalla cornice sono connessione e rete, e non dipendono dallo script.

**Tre versioni della sola lettura**, a confronto:

- **A**: quella attuale;
- **B**: titolo e stato dell'invito letti **solo per gli eventi del giorno richiesto**, dopo aver scartato gli altri in base alle date;
- **C**: servizio Calendar avanzato di Google, una chiamata `Calendar.Events.list` per calendario con le ricorrenze espanse (`singleEvents`), gestendo le eventuali pagine successive. Si attiva nel manifest. Verificare sulla documentazione che basti il permesso di **sola lettura**; se ne serve uno più ampio, scartare C e dirlo a Flavio.

**Funzione `misura`**, eseguita a mano dall'editor, senza pubblicare nulla:

- usa i calendari della proprietà `CALENDARI_PROVA`, non quelli di `CALENDARI`, così la cornice non ne risente;
- legge due giorni fissi: **13/01/2027** (pieno) e **20/01/2027** (vuoto);
- per ogni giorno fa un giro di riscaldamento non contato, poi 10 giri in cui alterna A, B e C cambiando ogni volta chi comincia;
- stampa minimo, media e massimo per versione e giorno, e `Risultati uguali: sì/no` confrontando gli eventi dopo tutte le regole del §3.5 della v0.4. Se sono diversi, stampa le differenze.

**Eventi di prova**, creati da Flavio in due calendari di prova:

| Giorno | Eventi |
| --- | --- |
| 12/01/2027 | 3 eventi con orario, da scartare |
| 13/01/2027 | 8 eventi divisi tra i due calendari: uno di tutto il giorno, uno ricorrente, uno con lettere accentate nel titolo, gli altri con orario |
| Dal 12 al 13/01/2027 | 1 evento a cavallo della mezzanotte |
| 14/01/2027 | 3 eventi con orario, da scartare |
| 20/01/2027 | Nessuno |

L'evento ricorrente non deve cadere il 20/01, che è mercoledì come il 13: usare una ripetizione mensile, non settimanale.

**Scelta**: la versione più veloce nel giorno pieno, solo se dà risultati uguali e guadagna almeno il 10 % sulla A; altrimenti resta la A. Decide Flavio, vedendo i numeri. Le versioni scartate e `misura` si tolgono dallo script finale.

**Esito** (misure di Flavio del 28/12/2026, medie di 10 giri, risultati sempre uguali):

| Misura | Versione | 13/01 (pieno) | 20/01 (vuoto) |
| --- | --- | --- | --- |
| Prima | A | 4246 ms | 798 ms |
| Prima | B | 2955 ms | 887 ms |
| Prima | C | 605 ms | 531 ms |
| Seconda | A | 3588 ms | 663 ms |
| Seconda | C | 569 ms | 422 ms |
| Seconda | D | 730 ms | 654 ms |

**Scelta di Flavio: la D**, cioè la C in cui conta la risposta all'invito di **chi esegue lo script**, come nella v0.4, e non quella del titolare del calendario. Le due differiscono solo nei calendari condivisi da altri. La D ricava l'indirizzo del proprietario con una chiamata in più, compresa nei tempi qui sopra; lo script finale la fa solo se un evento letto contiene un invito rifiutato da qualcuno.

- Richiesta, risposta, regole sugli eventi e codice unico **non cambiano**. La funzione `verifica` deve restare con 0 ERRORE.
- Gli inviti rifiutati e i duplicati tra calendari vanno coperti da `verifica` anche per la versione scelta.
- Pubblicazione della sola versione scelta: nuova versione dello **stesso** deployment. Se è la C, aggiornare manifest e guida.

## 4. Impostazioni salvate

Campi nuovi: `met_nome` (nome da mostrare), `met_lat` e `met_lon` (arrotondate a due decimali, circa 1 km). Versione dello schema incrementata; tutte le impostazioni esistenti **si conservano**. I tre campi sono presenti tutti o nessuno; un insieme incompleto o fuori intervallo vale come località assente e si segnala in seriale.

## 5. Località nella pagina di configurazione

### 5.1 Sezione "Meteo"

Dopo la sezione "Calendario":
- stato: "Località: Frosinone (FR, Lazio)" oppure "Località non impostata";
- campo **"Comune"**. Se è vuoto, la località salvata resta com'è;
- se c'è una località salvata, casella "Rimuovi la località"; campo compilato e casella insieme sono rifiutati con un messaggio.

La località è **facoltativa** e indipendente dal calendario. Si può cambiare da sola, senza riscrivere password del WiFi o codice del calendario.

### 5.2 Ricerca e scelta

La ricerca richiede internet, quindi avviene **dopo** la prova del WiFi e, se c'è, del calendario:

1. la cornice interroga la Geocoding API di Open-Meteo (`https://geocoding-api.open-meteo.com/v1/search`), solo Italia (`countryCode=IT`), lingua italiana, con verifica del certificato e tempo massimo di 6 s;
2. tiene solo i centri abitati (`feature_code` che comincia con `PPL`), elimina i doppioni con stesso nome, provincia e regione, e mostra al massimo 10 risultati;
3. la pagina elenca nome, provincia e regione; l'utente **sceglie** e preme "Usa questa località". Ci sono anche "Cerca di nuovo" e "Salta".

**Niente si salva senza una scelta esplicita, nemmeno con un solo risultato.** È la protezione principale: un errore di battitura che per caso corrisponde a un altro comune si vede prima di salvarlo.

La pagina invia la posizione nell'elenco, non le coordinate; la cornice usa quelle ricevute da Open-Meteo.

### 5.3 Errori di battitura

La ricerca di Open-Meteo confronta l'**inizio** del nome, ignorando maiuscole e accenti: trova "Frosin", non "Frosinome". Quindi:

1. testo ripulito da spazi ai bordi e doppi; minimo 3 caratteri;
2. **CAP** (5 cifre): accettato ma non proposto nella pagina, perché Open-Meteo ne conosce pochi (§12). Una sola ricerca, senza correzioni; senza risultati: `Nessun comune trovato per "03100". Scrivi il nome del comune.`;
3. **nome senza risultati**: una sola seconda ricerca con le **prime 4 lettere** (3 se il testo ne ha 4), fino a 30 risultati, ordinati per somiglianza con il testo scritto (distanza di edit, senza maiuscole e accenti; a parità, più abitanti). La pagina mostra i primi 5 sotto: `Nessun comune trovato per "Frosinome". Forse cercavi:`
4. **ancora nulla**: "Nessun comune trovato. Controlla le prime lettere e riprova." con il campo già pronto per riprovare, senza ripetere la prova del WiFi.

Il testo dell'utente va codificato nell'URL e protetto quando si ripete nella pagina.

### 5.4 Hotspot durante la scelta

- L'hotspot **resta aperto** e la cornice resta collegata al WiFi di casa finché l'utente sceglie o salta, entro i limiti di 5 minuti di inattività e 15 in totale.
- Alla scelta: località salvata, una richiesta di prova del meteo (§6.2) ed esito nella pagina ("Meteo: OK" oppure l'errore). La località **si salva anche se la prova fallisce**, perché l'ha restituita Open-Meteo. Poi spegnimento dopo 10 s come oggi.
- Se la ricerca fallisce per rete o servizio: messaggio con "Riprova" e "Salta". WiFi e calendario già salvati non si toccano.
- Se la prova del WiFi fallisce, la ricerca non si fa.
- Se il codice del calendario è rifiutato, l'hotspot resta aperto come nella v0.4 e la ricerca si fa comunque.
- Allo scadere dei limiti senza una scelta: resta la località precedente.

## 6. Meteo nel ciclo orario

### 6.1 Quando si scarica

Dopo la richiesta degli eventi (o al suo posto, se il calendario non è collegato), con il WiFi ancora acceso, e quindi sempre **dopo** NTP e controllo dell'anticipo. Condizioni necessarie: località impostata, DNS riuscito, ora sincronizzata almeno una volta. Si scarica se vale **almeno una** di queste:

- l'ora piena di riferimento è 00, 03, 06, 09, 12, 15, 18 o 21;
- l'ultimo scaricamento è fallito;
- in memoria non ci sono dati validi per il giorno di riferimento (per esempio dopo un RESET);
- la località è cambiata.

Quindi al massimo 8 scaricamenti al giorno, se riescono; dopo un fallimento si riprova all'aggiornamento successivo.

Un errore degli eventi **non** impedisce la richiesta del meteo, e viceversa.

**Ambiente rapido**: uno scaricamento ogni 3 aggiornamenti, cioè quando il numero di intervalli da 2 minuti trascorsi dalla mezzanotte locale è multiplo di 3.

### 6.2 Richiesta

`GET https://api.open-meteo.com/v1/forecast` con:

| Parametro | Valore |
| --- | --- |
| `latitude`, `longitude` | Località salvata |
| `hourly` | `weather_code,precipitation_probability,visibility` |
| `daily` | `temperature_2m_max,temperature_2m_min` |
| `timezone` | `Europe/Rome` |
| `timeformat` | `unixtime` |
| `forecast_days` | `3` |

- Il terzo giorno serve solo per il dato della mezzanotte che chiude "domani".
- `unixtime` perché Open-Meteo ignora il cambio dell'ora dentro l'intervallo richiesto: ogni istante si converte in ora locale con il fuso della cornice. Le verifiche del §9 coprono il 28/03 e il 31/10/2027.
- **Verifica del certificato** obbligatoria (`setInsecure` vietato). La connessione precedente si chiude prima di aprire questa: mai due sessioni TLS insieme.
- **Tempo massimo complessivo 6 s** (costante), connessione compresa. Corpo massimo 16 KB, controllato durante la lettura. Nessun reindirizzamento seguito, nessun nuovo tentativo.

**Controlli sulla risposta**: codice 200; nessun `error`; serie orarie della stessa lunghezza con istanti distanti 3600 s; valori numerici o `null` ed entro limiti plausibili (probabilità 0-100, visibilità non negativa, temperature tra -60 e +60 °C). A differenza degli eventi, un **singolo valore mancante non invalida la risposta**: quell'ora si ignora per quella grandezza. Un codice meteo sconosciuto si ignora e si segnala in seriale. Una risposta non valida **non sovrascrive** i dati in memoria.

**Errori**: `connessione`, `tempo scaduto`, `quota esaurita` (HTTP 429), `HTTP <codice>`, `risposta non valida`.

### 6.3 Dati in memoria RTC

Per oggi e domani: valori orari compatti (codice, probabilità, classe di visibilità), minima e massima con la loro data, istante dello scaricamento, località a cui si riferiscono. Stima: poche centinaia di byte. Il marcatore di validità della memoria RTC cambia, perché cambia la struttura.

I dati si usano se si riferiscono alla località attuale, coprono il giorno di riferimento e hanno **meno di 24 ore** (costante). Si usano anche quando WiFi, eventi o meteo falliscono.

### 6.4 Effetto sull'aggiornamento

Il meteo **non** influisce su "Aggiornato alle", sul contatore dei falliti, sul sonno e sulla deriva.

## 7. Calcolo delle condizioni

Funzioni pure, separate da rete e display.

### 7.1 Ore rimanenti

- Dall'ora che contiene il riferimento alla mezzanotte successiva, in ora locale.
- L'ora HH è l'intervallo HH:00-(HH+1):00 e si legge dal dato delle **(HH+1):00**, per tutte le grandezze. Motivo: precipitazioni e probabilità di Open-Meteo descrivono l'ora precedente. Nuvole e nebbia sono istantanee: l'approssimazione è accettata.
- Con riferimento alle 23:00 resta una sola ora, letta dal dato della mezzanotte.

### 7.2 Tre categorie

Per ogni categoria si prende il livello peggiore tra le ore rimanenti.

**Cielo e pioggia**, dal migliore al peggiore:

| Livello | Codici WMO, per intensità crescente |
| --- | --- |
| sereno | 0, 1 |
| poco nuvoloso | 2 |
| coperto | 3 |
| pioviggine | 51, 53, 55 |
| pioggia | 61 e 80, 63 e 81, 65 e 82 |
| pioggia gelata | 56 e 66, 57 e 67 |
| temporale | 95, 96, 97, 99 |

**Neve**: debole (71, 77, 85), moderata (73), forte (75, 86).

**Nebbia**: un'ora è di nebbia se il codice è 45 o 48, **oppure** se il codice è tra 0 e 3 e la visibilità è sotto 1000 m. Livelli, dal migliore al peggiore:

| Livello | Visibilità |
| --- | --- |
| foschia | Codice 45 o 48 con visibilità da 1000 a 5000 m compresi |
| nebbia | Codice 45 o 48 con visibilità oltre 5000 m o mancante |
| nebbia rada | Sotto 1000 m |
| nebbia fitta | Sotto 200 m |
| nebbia molto fitta | Sotto 50 m |

Motivo: codice e visibilità non sempre concordano. Nei dati reali di Milano del 28-29/12/2026 ci sono ore con codice 45 e visibilità di oltre 16 km, e ore con codice 0 o 1 e visibilità di 220 e 480 m. La foschia si scrive **solo** quando il codice è di nebbia: con codice 0-3 e visibilità di almeno 1000 m non si scrive nulla.

Oltre 5000 m la visibilità contraddice il codice di nebbia e **non le si crede**: si scrive "nebbia" senza livello. Confronto con le osservazioni dell'aeroporto di Linate del 28/12/2026: alle 10:00 Open-Meteo dava codice 45 e visibilità 11960 m, mentre Linate riportava nebbia con 300 m (codice giusto); alle 05:00 dava codice 0 e visibilità 480 m, mentre Linate riportava nebbia con 800 m (visibilità giusta). Per questo basta uno dei due dati. È un solo giorno e un solo aeroporto: da riguardare nel rodaggio.

Un'ora con codice di nebbia o neve non dice nulla sul cielo. Un'ora con codice 0-3 e visibilità bassa conta sia per il cielo sia per la nebbia.

**Ora mostrata**: quella del livello peggiore; a parità, prima l'intensità maggiore (solo cielo e pioggia), poi la prima ora.

### 7.3 Probabilità

La più alta tra le ore rimanenti, senza ora. È una probabilità di precipitazione in generale, quindi l'etichetta è `Pioggia`, oppure `Pioggia o neve` se nelle ore rimanenti è prevista neve.

### 7.4 Minima e massima

Del giorno di riferimento **intero**, non delle ore rimanenti. Arrotondate al grado; mai `-0`.

## 8. Schermate e seriale

Solo caratteri ASCII, come nella v0.4.

### 8.1 Schermata 2, "Esito"

Riga in più: `Meteo: <localita'>`, `Meteo: errore (<motivo>)` oppure `Meteo: localita' non impostata`.

### 8.2 Schermata 4

Titolo `Almanacco v0.5`. Blocco del meteo tra la data e gli eventi:

```
Min 3, max 11
Condizioni peggiori previste:
  temporale, ore 17
  nebbia fitta, ore 21
Pioggia: fino al 70%
da Open-Meteo
```

- Ordine delle righe: cielo e pioggia, neve, nebbia. Una riga per categoria presente. Ore a due cifre.
- `sereno` non si mostra se c'è almeno un'altra categoria.
- **Livello uguale in tutte le ore rimanenti**: `<livello> fino a sera`, senza ora. Se è l'unica riga, sta da sola senza titolo, con l'iniziale maiuscola: `Sereno fino a sera`. Con una sola ora rimanente si scrive sempre l'ora, tranne che per `Sereno`.
- Probabilità 0: `Pioggia: 0%`. Tutti i valori mancanti: riga omessa.
- Dati più vecchi dell'ultimo scaricamento previsto: `da Open-Meteo, dati delle HH:MM`.
- Nessun dato utilizzabile: solo `Meteo non disponibile`. Località assente: nessun blocco del meteo.
- Il blocco compare anche senza calendario collegato e quando gli eventi non sono disponibili.
- Se lo spazio non basta, si riduce il massimo di eventi mostrati da 8 a 6 (costante), non il meteo.

### 8.3 Seriale

```
Meteo: scaricamento, connessione <a> ms, totale <b> ms, <n> byte
Meteo: OK, dati fino al 30/12/2026 00:00
Meteo: ore rimanenti 14-24: temporale ore 17, nebbia fitta ore 21, pioggia 70%
```

oppure `Meteo: dati in memoria delle 12:00, prossimo scaricamento alle 15:00`, oppure `Meteo: ERRORE (<motivo>)`.

- Nome della località in UTF-8. Le coordinate non si stampano.
- La riga riassuntiva del risveglio aggiunge `meteo OK <b> ms`, `meteo in memoria` oppure `meteo ERRORE (<motivo>)`.
- Statistiche: tempo del meteo e **radio accesa separata** per risvegli con e senza scaricamento.
- Intestazione `Almanacco firmware v0.5.0 meteo`.

### 8.4 Attribuzione

`da Open-Meteo` sulla cornice. Nel README: attribuzione completa con link a Open-Meteo e alla licenza CC BY 4.0, menzione di GeoNames per le località, e nota che l'API gratuita vale **solo per uso non commerciale**.

## 9. Struttura del codice e verifiche automatiche

- Moduli nuovi, nomi suggeriti: `weather_source.h` (interfaccia e formato interno), `weather_source_openmeteo.h/.cpp`, `weather_summary.h/.cpp` (calcolo del §7), `place_search.h/.cpp`. Nessun tipo di ArduinoJson fuori dai moduli di Open-Meteo. La fonte deve essere sostituibile.
- Le risposte si leggono in streaming con il filtro di ArduinoJson: i risultati della ricerca contengono campi lunghi che non servono.
- Costanti nuove nello stesso file di configurazione, con il motivo in commento.

**Verifiche** (solo `lolin_d32_fast`, all'avvio dal portale). Restano tutte quelle della v0.4. I primi casi usano i **dati reali di Milano** riportati nell'Appendice A:

| Caso | Atteso |
| --- | --- |
| Appendice A, riferimento 28/12 00:00 | Solo `nebbia fitta, ore 00` (sereno omesso) |
| Appendice A, riferimento 28/12 06:00 | Solo `nebbia rada, ore 06` |
| Appendice A, riferimento 28/12 09:00 | Solo `nebbia, ore 09` |
| Appendice A, riferimento 28/12 12:00 | `Sereno fino a sera` |
| Appendice A, riferimento 29/12 06:00 (manca il dato della mezzanotte finale) | `coperto, ore 11` e `nebbia fitta, ore 19` |
| Appendice A, riferimento 29/12 19:00 (come sopra) | `Nebbia fitta fino a sera` |
| Codice 45 con visibilità `null` | `nebbia` |
| Visibilità 5001, 5000, 1000, 999, 200, 199, 50, 49 m con codice 45 | nebbia, foschia, foschia, nebbia rada, rada, fitta, fitta, molto fitta |
| Codice 45 in due ore, visibilità 1900 m e poi 16000 m | `nebbia`, seconda ora |
| Codice 0 con visibilità 3860 m | Solo sereno, niente foschia |
| Codice 0 con visibilità 480 m | Sereno e nebbia rada nella stessa ora |
| Codici 61, 65, 80 in tre ore successive | `pioggia`, ora del 65 |
| Codici 75 e 80 in ore diverse | Due righe: `pioggia` e `neve forte` |
| Neve prevista, probabilità massima 60 | `Pioggia o neve: fino al 60%` |
| Riferimento 23:00, dato della mezzanotte = 95 | `temporale, ore 23` |
| 28/03/2027 e 31/10/2027, riferimento 00:00 | 23 e 25 ore rimanenti |
| Codice sconosciuto in un'ora, le altre valide | Ora ignorata, risultato valido |
| Tutti i codici `null` | Meteo non disponibile |
| Serie di lunghezza diversa; JSON troncato; `error: true`; probabilità 130 | `risposta non valida` |
| Massima -0,4 | `0` |
| Scaricamento: riferimento 09:00; 10:00 con ultimo riuscito; 10:00 con ultimo fallito; 10:00 dopo RESET | Sì; no; sì; sì |
| Dati di 23 h 59 min; di 24 h; di un'altra località | Usati; scartati; scartati |
| Somiglianza con `Frosinome`: Frosinone, Frosolone, Frossasco | Primo Frosinone |
| Testo `03100`; `Forlì`; `  San   Giovanni ` | CAP; nome; `San Giovanni` |

Riga finale `Verifiche: N OK, M ERRORE`. Chi implementa può aggiungere casi, non toglierne.

## 10. Criteri di accettazione

**Verificabili da chi implementa:**
- Tre ambienti compilati senza errori né warning nel codice del progetto; flash e memoria RTC annotate.
- Nessun `setInsecure`; nessuna libreria nuova.
- README, `PROVENANCE.md`, guida dello script e versione aggiornati.
- Primo commit della v0.5 con la specifica v0.4 già riallineata in `docs/specs/` e questa specifica nella stessa cartella. Commit e push solo dopo il sì di Flavio.

**Verificabili da Flavio al banco**, con `lolin_d32_fast`:

1. **Script**: `misura` con `Risultati uguali: sì` per la versione scelta; `verifica` con 0 ERRORE; dopo la pubblicazione la cornice riceve ancora gli eventi.
2. **Verifiche automatiche** del firmware: tutte `OK`.
3. **Aggiornamento senza perdite**: dopo il caricamento senza erase, WiFi e calendario sono ancora salvati.
4. **Località giusta**: comune scritto bene, scelta dall'elenco, "Meteo: OK".
5. **Errori di battitura**: errore in fondo al nome (compare "Forse cercavi"), errore nelle prime lettere (messaggio "Controlla le prime lettere e riprova"), CAP conosciuto (47121, Forlì). In nessun caso si salva qualcosa senza la scelta.
6. **Salta**: la località precedente resta com'è.
7. **Ciclo**: almeno 12 risvegli, con scaricamento solo ogni 3. Annotare tempo del meteo, radio accesa con e senza scaricamento, memoria libera minima.
8. **Contenuto**: valori confrontati con la risposta di Open-Meteo aperta nel browser per le stesse coordinate.
9. **Senza calendario**: rimosso il collegamento, il meteo si vede ancora.
10. **RESET**: al primo risveglio il meteo si scarica di nuovo.
11. **Segreti**: password, chiave e identificativo dello script assenti dal registro della seriale.
12. **Stacco dell'USB**: resta l'ultima schermata, coerente.

**Rinviati al collaudo finale della 1.0** (task 4): meteo irraggiungibile con eventi riusciti, internet assente con dati in memoria. La logica è coperta dalle verifiche automatiche.

## 11. Procedura di prova passo passo (per Flavio)

1. Creare gli eventi di prova (§3), mettere gli identificativi dei due calendari in `CALENDARI_PROVA`, incollare lo script ed eseguire `misura`. Scegliere la versione e pubblicarla, prima di toccare il firmware.
2. Cablaggio invariato, batteria scollegata, D32 via USB. Caricare **senza erase**: `pio run -e lolin_d32_fast -t upload`.
3. Aprire `pio device monitor --filter time --filter log2file` e premere RESET.
4. Casi nell'ordine: 2, 3, 5, 6, 4, 7, 8, 10, 9, 11, 12. Per il caso 9, ricollegare poi il calendario con il codice unico.
5. Se il display resta inutilizzato a lungo: `pio run -e lolin_d32_clear -t upload`.

| Sintomo | Cause probabili |
| --- | --- |
| `quota esaurita` | IP della linea condiviso con altri utenti (possibile su rete mobile): annotare quanto spesso capita |
| Comune giusto non trovato | Provare solo le prime lettere |
| "Nebbia" senza livello mentre Open-Meteo dà ottima visibilità | Codice e visibilità in disaccordo (§7.2): previsto |
| `Meteo non disponibile` dopo RESET | Normale fino al primo scaricamento riuscito |

## 12. Limiti noti e decisioni rinviate

- **Terza connessione HTTPS** 8 volte al giorno: circa 1,9 s di radio in più a ogni scaricamento (§13).
- **Limite per indirizzo IP** di Open-Meteo: motivo per cui il meteo non passa dallo script Google. Il router di casa è 4G e il suo IP pubblico potrebbe essere condiviso: rischio minore, non verificato.
- **Errore nelle prime lettere del comune**: non si corregge da solo; si riprova. Se nelle prove con utenti non tecnici risultasse un problema, si valuta un elenco dei comuni dentro la pagina, che occupa flash.
- **CAP**: Open-Meteo dichiara di accettarlo, ma il 28/12/2026 ne riconosceva solo 3 su 21 provati in Italia. Per questo la pagina non lo propone.
- **Uso commerciale**: l'API gratuita non è ammessa per il prodotto.
- **Soglie della nebbia**: scelte per il progetto, modificabili come costanti.

## 13. Collaudo al banco

Prova del 29/12/2026 (00:10-01:14), eseguita da Flavio Gambardella con la guida di Claude Code, che ha letto il registro della seriale. Firmware v0.5.0, ambiente `lolin_d32_fast`, caricato senza erase. LOLIN D32 alimentata da USB, batteria scollegata. Registro: `logs/device-monitor-261229-001011.log` (non nel repository).

| Caso §10 | Esito | Note |
| --- | --- | --- |
| 1. Script | OK | Misure al §3; `verifica` 49 OK, 0 ERRORE; versione pubblicata, eventi ricevuti dalla cornice |
| 2. Verifiche automatiche | OK | `Verifiche: 217 OK, 0 ERRORE` |
| 3. Aggiornamento senza perdite | OK | Rete e calendario conservati |
| 4. Località giusta | OK | Un solo risultato, scelta, `Meteo: OK` |
| 5. Errori di battitura | OK | "Frosinome": suggerimenti; "Zrosinone": nessun comune; 47121: Forlì |
| 6. Salta | OK | Provato senza località e con una già salvata, che resta |
| 7. Ciclo | OK | 16 risvegli di seguito, uno fallito per un guasto vero della rete. Scaricamento ogni 3, più il recupero dopo il guasto |
| 8. Contenuto | OK | Condizioni, pioggia, minima e massima uguali alla risposta di Open-Meteo per lo stesso comune |
| 9. Senza calendario | OK | Meteo mostrato con `Calendario non collegato`; ricollegato, gli eventi tornano |
| 10. RESET | OK | Meteo scaricato di nuovo al primo risveglio |
| 11. Segreti | OK | Password di casa cercata da Flavio senza mostrarla: 0 righe. Assenti anche chiave, identificativo dello script e coordinate. Compare solo la password dell'hotspot, come previsto |
| 12. Stacco dell'USB | OK | Ultima schermata rimasta intatta |

Provata anche "Rimuovi la località": il blocco del meteo sparisce e l'evento resta.

**Misure**

| Grandezza | Misure | Minimo | Media | Massimo |
| --- | --- | --- | --- | --- |
| Scaricamento del meteo | 12 | 1,5 s | 1,9 s | 4,3 s (limite 6 s) |
| Ricerca della località, per richiesta | 9 | 1,1 s | 1,6 s | 2,7 s |
| Eventi, totale | 28 | 4,4 s | 5,8 s | 11,5 s (limite 20 s) |
| Radio accesa, con scaricamento del meteo | 9 | 8,6 s | 10,6 s | 13,3 s |
| Radio accesa, senza scaricamento | 13 | 7,5 s | 9,4 s | 13,8 s |
| Ritardo sull'ora | 23 | -2,7 s | +1,6 s | +3,8 s |

Radio accesa: solo risvegli riusciti e con il calendario collegato. Senza calendario, 3,8 s (una misura). Memoria libera minima: **80 KB** nel ciclo, **47 KB** con l'hotspot acceso. Display: 39 refresh riusciti su 39, circa 3,34 s l'uno.

**Osservazioni**

- **Rete di casa instabile** durante la prova, con due errori veri di collegamento e tempi più lunghi: le medie qui sopra sono probabilmente pessimistiche. Analisi nel [resoconto](../reports/almanacco-fw-v0.5-resoconto.md).
- **Display**: il 28/12, prima di questa prova, `Busy Timeout!` in tutte le fasi del refresh. Risolto ricontrollando cavi e USB: probabile contatto incerto, non individuato.
- **Non provati**: ciclo reale a 60 minuti, giornata con più di 6 eventi insieme al meteo, risposta di Open-Meteo assente con eventi riusciti.

## 14. Revisioni

| Versione | Data | Modifica |
| --- | --- | --- |
| 0.5.0 | 28/12/2026 | Prima stesura |
| 0.5.0 | 28/12/2026 | Decisione di Flavio: "foschia" quando il codice è di nebbia ma la visibilità è di almeno 1 km (§7.2, §9, §11). Confermate le altre scelte: sereno omesso con nebbia o neve, dati validi 24 ore, eventi da 8 a 6 se manca spazio |
| 0.5.0 | 28/12/2026 | Dopo il confronto con le osservazioni di Linate: "foschia" solo da 1 a 5 km; oltre 5 km con codice di nebbia si scrive "nebbia" senza livello (§7.2, §9, §11) |
| 0.5.0 | 28/12/2026 | Script Google: confronto automatico di tre versioni della lettura, compreso il servizio Calendar avanzato, con eventi di prova su date fisse (§3, §10, §11) |
| 0.5.0 | 28/12/2026 | Script Google: esito delle misure e scelta della versione D, servizio Calendar avanzato con la risposta all'invito di chi esegue lo script (§3) |
| 0.5.0 | 28/12/2026 | Decisione di Flavio: CAP tolto da etichette e messaggi, perché Open-Meteo ne riconosce pochi (§1, §5.1, §5.3, §10, §11, §12) |
| 0.5.0 | 29/12/2026 | Collaudo al banco (§13). Confermate da Flavio le scelte dell'implementazione, elencate nel [resoconto](../reports/almanacco-fw-v0.5-resoconto.md). Nessun cambiamento al firmware |

## Appendice A. Dati reali per le verifiche

Milano, Open-Meteo, risposta ottenuta da Flavio il 28/12/2026. Un valore per ora, dalle 00:00 alle 23:00 locali (UTC+1).

**28/12/2026**
- `weather_code`: 45, 45, 45, 45, 1, 0, 0, 45, 45, 45, 45, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
- `visibility` (m): 100, 100, 180, 200, 220, 480, 3860, 980, 540, 340, 11960, 16440, 19360, 21920, 24120, 24120, 24120, 24120, 24120, 24120, 24120, 24120, 24120, 24120

**29/12/2026**
- `weather_code`: 0, 0, 0, 0, 0, 0, 45, 45, 45, 45, 45, 45, 3, 3, 2, 2, 1, 2, 3, 45, 45, 45, 45, 45
- `visibility` (m): 24140, 24140, 19380, 16460, 16460, 16460, 16460, 16460, 16480, 16480, 16440, 1900, 2600, 6480, 6480, 5520, 7200, 16480, 12000, 220, 140, 120, 80, 80
