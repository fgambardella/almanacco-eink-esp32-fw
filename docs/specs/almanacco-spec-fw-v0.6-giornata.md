# Almanacco firmware: specifica v0.6 "Schermata della giornata"

*Versione 0.6.0 · 29 dicembre 2026 · Autore della specifica: Flavio Gambardella con Claude · Licenza del firmware: GPL-3.0-or-later*

Questa specifica descrive **solo il comportamento** della v0.6. Parte dal firmware v0.5.0 con la modalità di centramento già aggiunta (`claude/almanacco-spec-fw-v0.6-centramento.md`). Tutto ciò che qui non è detto resta come nella v0.5.

**Implementata e collaudata al banco il 29/12/2026**, con quattro casi rinviati (§15). Le immagini di riferimento sono nella cartella `almanacco-v0.6-scene/` accanto a questa specifica (§9.1). Se un'immagine e il testo non coincidono, **vale il testo**: segnalarlo a Flavio.

---

## 0. Regole clean room per chi implementa

1. Valgono tutte le regole del §0 delle specifiche precedenti: **non cercare, aprire, clonare né citare** il progetto `kristiantm/eink-family-calendar-esp32` o altri progetti di "e-ink family calendar", comprese le loro icone e i loro font.
2. **Fonti ammesse**, in aggiunta: documentazione e sorgenti di Adafruit GFX (formato `GFXfont`); documentazione di FreeType o Pillow; repository di Google Fonts per Archivo e Source Sans 3; repository `erikflowers/weather-icons`; tabelle Unicode.
3. **Nessuna libreria nuova nel firmware.** Gli strumenti sul computer per generare i font e lo scaricamento dei file dei font richiedono il sì di Flavio, con il comando esatto.
4. Ogni fonte va annotata in `PROVENANCE.md`.
5. Se manca un dettaglio, **chiedere a Flavio**.
6. Commenti nel codice in italiano. Commit e push solo dopo il sì di Flavio.

## 1. Obiettivo

- La schermata di prova diventa la **schermata della giornata**, versione B "Agenda", in italiano con le lettere accentate.
- Tutte le schermate stanno nella zona lasciata libera dal passe-partout.
- Dopo un errore di rete la cornice mostra ancora gli ultimi eventi ricevuti.

**Fuori dallo scopo**: secondo tentativo dopo un errore; batteria; livelli di grigio; refresh parziale; distinzione degli eventi per persona; contenuti da almanacco; modifiche allo script Google e alla pagina di configurazione.

## 2. Hardware e toolchain

Invariati. Annotare flash (78,0 % dopo la v0.5; 81,3 % nell'ambiente rapido), memoria RTC (576 byte) e memoria libera minima (80 KB nel ciclo, 47 KB con l'hotspot). Stima dei font e delle icone: 50-65 KB. **Fermarsi e chiedere a Flavio** se l'ambiente rapido supera il 90 % della flash o se la memoria libera con l'hotspot scende sotto 30 KB.

## 3. Zona sicura

- Area attiva 480×800 in verticale. Margini misurati al centramento del 29/12/2026: **47 px a sinistra, 17 px a destra, 72 px sopra, 72 px sotto**. La zona sicura è quindi 416×656 px, spostata di 15 px a destra come l'apertura del passe-partout.
- I quattro margini sono costanti **indipendenti**, in un solo punto del codice. Lo spostamento di 15 px è già compreso: **non sommare** `MAT_OFFSET_X_PX`, che resta alla sola modalità centramento.
- Se si cambia il verso del pannello (rotazione di 180°), i margini opposti si scambiano.
- Ogni schermata disegna solo dentro la zona sicura, con coordinate relative al suo angolo in alto a sinistra. La fascia esterna resta bianca. È ammessa la sporgenza di 1 px di qualche lettera a sinistra.
- Il bordo di 2 px delle versioni precedenti si toglie. Le modalità di pulizia e di centramento non cambiano.
- Le misure del §6 valgono per una zona di 416×656 px. Se una correzione dei margini la riduce, l'impaginazione si adatta (altezze disponibili calcolate, non fisse); sotto 400×640 px, chiedere a Flavio.

## 4. Font e icone

### 4.1 Caratteri

Nel formato `GFXfont`, a 1 bit, generati con un programma nella cartella `tools/` del repository. I file generati si includono nel repository.

| Nome nel codice | Origine | Dimensione | Peso | Uso |
| --- | --- | --- | --- | --- |
| `titolo_36` | Archivo | 36 px | 700 | Data, titoli delle altre schermate |
| `grande_44` | Archivo | 44 px | 700 | Messaggi al posto degli eventi |
| `ora_24` | Archivo | 24 px | 700 | Ora principale |
| `fine_17` | Archivo | 17 px | 400 | Ora di fine |
| `evento_25` | Source Sans 3 | 25 px | 400 | Titoli degli eventi |
| `evento_forte_25` | Source Sans 3 | 25 px | 600 | Titolo dell'evento evidenziato |
| `testo_20` | Source Sans 3 | 20 px | 500 | Meteo, testi delle altre schermate |
| `testo_forte_20` | Source Sans 3 | 20 px | 700 | Condizioni del meteo |
| `piccolo_17` | Source Sans 3 | 17 px | 600 | Riga di aggiornamento, fonte del meteo |
| `piccolo_forte_17` | Source Sans 3 | 17 px | 700 | "Tutto il giorno", avvisi |

- La dimensione è il corpo in pixel (em), non in punti. Archivo a larghezza normale (100).
- Il peso 600 del testo piccolo è voluto: a 1 bit il peso normale risulta troppo sottile.
- `ora_24` e `fine_17` contengono solo cifre e due punti. `grande_44` contiene solo i caratteri dei messaggi fissi.

**Licenze**: SIL OFL 1.1 per tutti. I testi delle licenze vanno nel repository, in una cartella dedicata, e l'attribuzione nel README. Source Sans ha un nome riservato ("Source"), che una versione modificata non può usare: per questo i font generati hanno nomi neutri, come quelli della tabella.

### 4.2 Insieme dei caratteri

202 caratteri, codificati internamente in **un byte**: ASCII stampabile (95), Latin-1 da U+00A0 a U+00FF (96) e ‘ ’ “ ” – — … € • Œ œ (11).

Un solo modulo converte da UTF-8 a questa codifica:

| Ingresso | Uscita |
| --- | --- |
| Carattere dell'insieme | Il suo codice |
| Lettera latina estesa (U+0100-U+017F) fuori dall'insieme | Lettera base: `Jovanović` → `Jovanovic` |
| Accento separato (U+0300-U+036F) dopo una lettera | Unito alla lettera: `o` + accento grave → `ò`; se la lettera accentata non è nell'insieme, lettera base |
| Spazi speciali; trattino U+2011 | Spazio; `-` |
| Emoji, simboli grafici, selettori di variante, U+200D | Omessi, senza lasciare spazi doppi |
| Altro, compresi i byte UTF-8 non validi | `?`, uno per carattere |

Un titolo che resta vuoto diventa `(senza titolo)`.

### 4.3 Icone

Weather Icons di Erik Flowers, una sola dimensione: 42 px. Il codice indica il glifo nel font originale.

| Condizione | Icona | Codice |
| --- | --- | --- |
| temporale | `thunderstorm` | f01e |
| pioggia gelata | `sleet` | f0b5 |
| neve, ogni livello | `snow` | f01b |
| pioggia | `rain` | f019 |
| pioviggine | `sprinkle` | f01c |
| nebbia, ogni livello, e foschia | `fog` | f014 |
| coperto | `cloudy` | f013 |
| poco nuvoloso | `day-cloudy` | f002 |
| sereno | `day-sunny` | f00d |

L'icona è **una sola**: la prima della tabella, dall'alto, tra le condizioni mostrate. Sta sempre accanto al testo, mai al suo posto.

## 5. Eventi conservati

- Dopo ogni risposta valida la lista si salva in **memoria RTC**: data, `totale`, calendari non letti e fino a **20 eventi**, con inizio, fine, "tutto il giorno" e titolo nella codifica del §4.2.
- I titoli si tagliano a **60 caratteri**, con `…` compreso nel conto. Stima: circa 1,3 KB. Il marcatore di validità della memoria RTC cambia.
- La schermata si disegna **sempre dalla lista conservata**, anche dopo un aggiornamento riuscito: un solo percorso da provare.
- La lista vale solo se la sua data è quella dell'ora piena di riferimento. A mezzanotte quella del giorno prima non vale più.
- Un errore non modifica la lista. Gli eventi conclusi si nascondono comunque, con la regola della v0.4 (§6).
- Se il collegamento al calendario manca, la lista si ignora.
- Dopo un RESET la lista è vuota: è accettato.
- Nessun secondo tentativo dopo un errore. Il contatore dei falliti resta in seriale: serve a decidere nel rodaggio.

## 6. Schermata della giornata

Riferimento visivo: versione B e le sette immagini del §9.1. Solo bianco e nero. Dall'alto in basso:

### 6.1 Data

`Martedì 29 dicembre`, in `titolo_36`, riga alta 40 px, poi 8 px di spazio. È il giorno di riferimento, anche dopo un errore. Giorno della settimana con l'iniziale maiuscola, mese minuscolo, senza anno; il primo del mese è `1`.

Se l'ora non è mai stata sincronizzata si usa la data della risposta degli eventi; se manca anche quella, `Ora non disponibile`.

### 6.2 Meteo

Testo a sinistra, largo 348 px; icona centrata in una colonna di 56 px a destra.

1. **Condizioni**, in `testo_forte_20`, righe di 25 px, nell'ordine della v0.5 (cielo e pioggia, neve, nebbia). Tutte su una riga separate da virgola se ci stanno (`Pioggia alle 17, nebbia fitta alle 21`), altrimenti una per riga. Iniziale maiuscola a ogni riga.
2. **Temperature e pioggia**, in `testo_20`, riga di 25 px: `Min 3°, max 11°. Pioggia fino al 70%`. Se non ci sta, si divide in due righe dopo le temperature, senza il punto.
3. **Fonte**, in `piccolo_17`, riga di 20 px: `da Open-Meteo`, oppure `da Open-Meteo, dati delle HH:MM`.

Poi 12 px di spazio e un filetto di 3 px a tutta larghezza.

- Ore: `alle 17`; per 00 `a mezzanotte`, per 01 `all'1`. Senza zero iniziale: `alle 9`.
- Livello uguale fino a fine giornata: `Sereno fino a sera`, con le regole della v0.5 (§8.2).
- Probabilità 0: `Pioggia 0%`. Neve prevista: `Pioggia o neve fino al 60%`. Valori mancanti: la parte si omette.
- Nessun dato utilizzabile: solo `Meteo non disponibile` in `testo_20`, senza icona né fonte. Località assente: nessun blocco, il filetto segue la data.

### 6.3 Righe degli eventi

Ogni riga ha 7 px di spazio sopra e sotto e 8 px a sinistra e a destra. Due colonne: orario (68 px) e titolo, che comincia a 90 px e può essere largo 318 px.

- **Titolo**: al massimo **due righe** di 27 px, a capo tra le parole; una parola troppo lunga si spezza; se non basta, `…`. Centrato in verticale nella riga.
- **Altezza**: 62 px con il titolo su una riga, 68 px su due. Tra due righe, un filetto di 1 px, tranne accanto alla fascia nera.

| Evento | Prima riga dell'orario | Seconda riga |
| --- | --- | --- |
| Con inizio e fine | `09:00` in `ora_24` | `10:00` in `fine_17` |
| Durata zero | `09:00` | (vuota) |
| Cominciato in un giorno precedente | `fino alle` in `piccolo_17` | `11:00` in `ora_24` |
| Finisce in un giorno successivo | `22:00` in `ora_24` | `in poi` in `piccolo_17` |
| Tutto il giorno, o in corso per tutta la giornata | `Tutto il` in `piccolo_forte_17` | `giorno` |

### 6.4 Evento evidenziato

**Il primo evento con orario non ancora concluso all'ora di riferimento**, nell'ordine della lista, cioè quello in corso o il prossimo. Fascia nera a tutta larghezza, testo bianco, titolo in `evento_forte_25`. Gli eventi di tutto il giorno non si evidenziano mai. Se non ci sono eventi con orario, o l'ora di riferimento manca, nessuna fascia.

**Limiti accettati** (29/12/2026): un evento finito da poco resta evidenziato fino all'aggiornamento successivo; un evento lungo tiene la fascia finché non finisce.

### 6.5 Quanti eventi

- **Al massimo 7** (costante). Se gli eventi rimasti sono 7 o meno e ci stanno tutti nello spazio disponibile, si mostrano tutti.
- Altrimenti si riservano 32 px per la riga finale e si mostrano quanti eventi ci stanno, **al massimo 6**, seguiti da `e altri N impegni` oppure `e un altro impegno`, in `testo_20`, allineato ai titoli.
- N = `totale` meno i conclusi e i mostrati.
- Lo spazio disponibile va dal filetto del meteo fino a 8 px sopra le righe del §6.7.
- Un evento non si mostra mai a metà.

### 6.6 Messaggi al posto degli eventi

In `grande_44`, allineati a sinistra, righe di 48 px, centrati in verticale nello spazio disponibile:

| Caso | Testo |
| --- | --- |
| Nessun evento nella giornata | `Nessun evento oggi` |
| Tutti conclusi | `Nessun altro evento oggi` |
| Errore e nessuna lista valida per oggi | `Eventi non disponibili` |
| Collegamento assente | `Calendario non collegato` |

`Nessun evento oggi` sta su una riga sola (414 px su 416); gli altri messaggi su due.

Dopo un errore con una lista valida ma vuota si mostra il messaggio della lista, perché a quell'ora era vero, con la riga di aggiornamento che ne dice l'età.

### 6.7 Riga di aggiornamento e avvisi

In fondo alla zona sicura, in `piccolo_17`, riga di 20 px:

| Caso | Testo |
| --- | --- |
| Ultimo tentativo riuscito | `Aggiornato alle 08:00` |
| Fallito, ultimo successo oggi | `Non aggiornato dalle 14:00` |
| Fallito, ultimo successo ieri | `Non aggiornato da ieri alle 23:00` |
| Fallito, più vecchio | `Non aggiornato dal 27/12 alle 23:00` |
| Fallito, mai riuscito dal RESET | `Mai aggiornato` |
| Eventi ricevuti, ora mai sincronizzata | `Ora non disponibile` |

A destra, sulla stessa riga e nello stesso font, `Almanacco v0.6.0`: nome e versione del firmware, da una sola costante usata anche in seriale. I testi dopo un errore sono corti perché ci stiano entrambi.

"Riuscito" ha il significato della v0.4 (§5.3): un errore del solo meteo non conta.

**Avviso**, una riga sopra, in `piccolo_forte_17`, 24 px in tutto. Al massimo uno, il primo che vale:

1. dopo `chiave errata`, `accesso negato` o `HTTP 404`: `Codice del calendario rifiutato: premi RESET`;
2. `Attenzione: 1 calendario non letto`, oppure `Attenzione: N calendari non letti`.

Risvegli, radio, deriva, motivo dell'errore e prossimo aggiornamento **non** compaiono più sul display: restano in seriale.

## 7. Altre schermate

Schermate 1 "Istruzioni", 2 "Esito" e 3 "Configurazione non completata":

- stessi contenuti di oggi, dentro la zona sicura, con i font del §4;
- testi in italiano corretto, con gli accenti;
- titolo in `titolo_36`, a capo su più righe se serve; testo in `testo_20`;
- nella schermata 1, nome e password dell'hotspot in `titolo_36`, perché vanno ricopiati;
- nomi delle reti e delle località con la conversione del §4.2.

**Dopo la configurazione.** Se alla chiusura del portale la rete funziona, l'ora è sincronizzata e il calendario è collegato, la cornice mostra **subito la schermata della giornata** al posto della schermata 2: altrimenti il primo calendario si vedrebbe fino a un'ora dopo. Il telefono mostra già l'esito della configurazione.

- Con il WiFi ancora acceso, dopo l'NTP, richiede eventi (con la data di oggi) e meteo come in un aggiornamento orario.
- Riferimento per data, eventi conclusi, fascia e meteo: l'ultima ora piena.
- Se la richiesta degli eventi fallisce, si mostra la schermata 2 con l'errore, come oggi.
- In tutti gli altri casi, schermata 2 come oggi. Il sonno successivo non cambia.

## 8. Seriale

- Intestazione `Almanacco firmware v0.6.0 giornata`.
- Dopo il disegno: `Schermata: giornata, eventi mostrati 7 su 7, evidenziato 2, meteo 2 righe, fine lista a 585 su 628 px` (scena 1; posizioni relative alla zona sicura).
- Dopo un errore: `Eventi: lista in memoria del 2026-12-29, 8 eventi, ricevuta alle 14:00`, oppure `Eventi: nessuna lista valida in memoria`.
- Titoli in UTF-8, come arrivano. Regole sui segreti invariate.

## 9. Struttura del codice

- Moduli nuovi, nomi suggeriti: `text_encoding` (§4.2), `fonts/` (generati), `event_store` (§5), `day_layout` (calcoli del §6), `day_screen` (disegno).
- **I calcoli sono separati dal disegno**: una funzione pura riceve dati e ora di riferimento e restituisce testi, righe, posizioni ed evento evidenziato. È quella che le verifiche controllano.
- Costanti nuove nello stesso file di configurazione, con il motivo in commento.

### 9.1 Ambiente dimostrativo

`lolin_d32_demo`, con un flag di compilazione: **senza radio e senza toccare le impostazioni**, mostra a rotazione le scene seguenti, una ogni 3 minuti, usando la vera funzione di impaginazione. Serve a controllare i casi rari senza prepararli nel calendario.

| Scena | Data e ora di riferimento | Che cosa controlla | Riga in fondo |
| --- | --- | --- | --- |
| 1 | Mar 29/12/2026 08:00 | Giornata tipo, tutto il giorno, accenti | Aggiornato alle 08:00 |
| 2 | Lun 11/01/2027 08:00 | Sette eventi su due righe, titolo tagliato | Aggiornato alle 08:00 |
| 3 | Dom 31/01/2027 10:00 | Dodici eventi, tre condizioni, un calendario non letto, meteo vecchio, ultimo tentativo fallito | Non aggiornato dalle 09:00 |
| 4 | Mer 13/01/2027 10:00 | Evento cominciato ieri, durata zero, emoji, evento che finisce domani | Aggiornato alle 10:00 |
| 5 | Mer 30/12/2026 08:00 | Nessun evento, sereno | Aggiornato alle 08:00 |
| 6 | Mer 30/12/2026 00:00 | Mezzanotte senza rete | Non aggiornato da ieri alle 23:00 |
| 7 | Mar 29/12/2026 15:00 | Codice rifiutato, meteo non disponibile | Non aggiornato dalle 14:00 |
| 8 | Ven 15/01/2027 08:00 | Icona "poco nuvoloso", più larga della sua colonna | Aggiornato alle 08:00 |

**Dati**, da inserire nel codice della demo. Il meteo si legge nelle immagini.

- **Scena 1**: tutto il giorno `Compleanno di Niccolò`; 09:00-10:00 `Idraulico per la caldaia`; 11:30-12:15 `Colloquio con le maestre di Giulia`; 15:30-16:15 `Dentista`; 17:00-17:30 `Ritirare torta e regali in pasticceria`; 18:45-19:45 `Riunione di condominio`; 20:30-23:00 `Cena con zii e cugini`.
- **Scena 2**: 08:30-09:15 `Accompagnare Giulia alla visita dal pediatra`; 10:00-11:00 `Riunione con il commercialista per la dichiarazione`; 12:30-13:30 `Pranzo con i colleghi della vecchia azienda`; 15:00-15:45 `Colloquio con le maestre di Niccolò a scuola`; 16:30-17:30 `Ritirare la bicicletta riparata in officina`; 18:00-19:00 `Assemblea straordinaria di condominio in cortile`; 20:30-22:30 `Prove del coro nella chiesa di San Giovanni`.
- **Scena 3**: da ieri alle 11:00 `Trasferta a Milano`; gli ultimi sei eventi della scena 2; altri cinque eventi a scelta dopo le 21:00. `totale` 12, tutti ancora da concludere.
- **Scena 4**: da ieri alle 12:30 `Rientro da Torino`; 15:00-15:00 `Ritiro del pacco`; 17:00-19:30 `🎂 Festa di Niccolò 🎉`; dalle 22:00 a domani `Turno di notte in ospedale`.
- **Scena 7**: gli eventi della scena 1, letti dalla lista conservata.
- **Scena 8**: 09:30-10:30 `Spesa al mercato`; 16:00-17:00 `Lezione di nuoto di Giulia`; 20:00-22:00 `Pizza con i vicini di casa`. Meteo: `Poco nuvoloso fino a sera`, `Min 2°, max 9°. Pioggia fino al 5%`.

**Immagini di riferimento**: `almanacco-v0.6-scena-1.png` … `-7.png`, 480×800 px a 1 bit, cioè l'intera area attiva con i margini del §3. Sono disegnate con gli stessi font, un carattere alla volta e con avanzamenti interi, come Adafruit GFX. **Devono coincidere** testi, a capo, eventi mostrati, evento evidenziato e posizioni, con 2-3 px di tolleranza. **Possono differire** i singoli pixel delle lettere, che dipendono dal programma usato per generare i font. **Eccezioni**: la riga in fondo ha i testi nuovi e, a destra, nome e versione (§6.7); nella scena 5 il messaggio è su una riga sola (§6.6), diversamente dall'immagine; la scena 8 non ha un'immagine. `almanacco-v0.6-anteprima.png` mostra le sette scene con il passe-partout.

## 10. Verifiche automatiche

Solo `lolin_d32_fast`, all'avvio dal portale. Restano quelle della v0.5, aggiornate dove cambiano i testi del display. Casi nuovi:

| Caso | Atteso |
| --- | --- |
| `Perché Niccolò`; `L’ora`; `Jovanović` | Invariati i primi due; `Jovanovic` |
| `Niccolò` con l'accento separato; `ć` con l'accento separato | `Niccolò`; `c` |
| `Festa 🎉 di Anna`; `🎂`; testo cirillico di 3 lettere | `Festa di Anna`; `(senza titolo)`; `???` |
| Titolo di 60 e di 61 caratteri | Intero; 59 più `…` |
| Titolo corto; di due righe; molto lungo; una sola parola lunghissima | 1 riga; 2; 2 con `…`; 2, spezzata |
| Riferimento 15:00; eventi 15:30-16:15 e 17:00-17:30 | Evidenziato il primo |
| Riferimento 16:00, stessi eventi | Evidenziato il primo, in corso |
| Riferimento 17:00, stessi eventi | Il primo è nascosto, evidenziato il secondo |
| Solo eventi di tutto il giorno; ora di riferimento assente | Nessuna fascia |
| 7 eventi, titoli su due righe, una riga di condizioni | 7 mostrati |
| 8 eventi, stesse condizioni | 6 mostrati, `e altri 2 impegni` |
| 7 mostrabili ma spazio insufficiente | Riga finale presente, nessun evento a metà |
| 13 eventi rimasti, 3 righe di condizioni, temperature e pioggia su due righe, un avviso, titoli su due righe | 5 mostrati, `e altri 8 impegni` |
| `totale` 23, 20 ricevuti, 2 conclusi, 6 mostrati | `e altri 15 impegni` |
| Un solo evento non mostrato | `e un altro impegno` |
| Lista del 29/12, riferimento 29/12 23:00 e 30/12 00:00, in errore | Valida; non valida |
| Ultimo successo: oggi, ieri, tre giorni fa, mai | I quattro testi del §6.7 |
| Ultimo successo 31/12, riferimento 01/01 | `ieri` |
| Ore 17, 9, 1, 0 | `alle 17`, `alle 9`, `all'1`, `a mezzanotte` |
| Pioggia e nebbia; temporale e neve; solo nebbia; sereno | Icone `rain`; `thunderstorm`; `fog`; `day-sunny` |
| Data più larga dell'anno (per esempio `Domenica 27 settembre`) | Entro 416 px |

Riga finale `Verifiche: N OK, M ERRORE`. Chi implementa può aggiungere casi, non toglierne.

## 11. Criteri di accettazione

**Verificabili da chi implementa:**

- Tutti gli ambienti compilati senza errori né warning nel codice del progetto; flash, memoria RTC e memoria libera annotate.
- Nessuna libreria nuova; licenze OFL nel repository; README, `PROVENANCE.md` e versione aggiornati.
- Specifiche v0.6 (centramento e questa) in `docs/specs/`.

**Verificabili da Flavio al banco**, con il display già fissato al passe-partout:

1. **Dimostrazione** (`lolin_d32_demo`): le prime sette scene corrispondono alle immagini, tranne il messaggio della 5 e la riga in fondo; tutte e otto sono leggibili e senza nulla coperto dal cartoncino.
2. **Lettura a distanza**: scena 1 letta da circa un metro. Annotare che cosa si legge a fatica.
3. **Verifiche automatiche**: tutte `OK`.
4. **Aggiornamento senza perdite**: rete, calendario e località ancora salvati.
5. **Dopo la configurazione**: compare subito la giornata.
6. **Ciclo**: almeno 10 risvegli con eventi veri, compreso un titolo con accenti. La fascia passa all'evento successivo quando il primo finisce.
7. **Errore di rete**: con internet assente, gli eventi restano e la riga diventa `Non aggiornato dalle HH:MM`; al ritorno di internet torna `Aggiornato alle HH:MM`.
8. **Chiave cambiata** (`nuovaChiave`): gli eventi restano e compare l'avviso. Poi ripristinare il codice.
9. **Schermate 1, 2 e 3**: dentro la zona sicura, accenti corretti, password dell'hotspot facile da ricopiare.
10. **Segreti** assenti dalla seriale.
11. **Stacco dell'USB**: resta l'ultima schermata.

Il caso 7 copre anche la verifica "internet assente" rinviata dalla v0.3.1 e dalla v0.5 (task 4 di `claude/TASKS.md`).

## 12. Procedura di prova passo passo (per Flavio)

1. Cablaggio invariato, batteria scollegata, D32 via USB. Vetro e cavetto protetti.
2. `pio run -e lolin_d32_demo -t upload`: casi 1 e 2, circa 25 minuti. Fotografare ogni scena.
3. `pio run -e lolin_d32_fast -t upload`, **senza erase**, poi `pio device monitor --filter time --filter log2file` e RESET.
4. Casi nell'ordine: 3, 4, 5, 6, 7, 8, 9, 10, 11. Per il caso 7, spegnere i dati mobili dal pannello del router per due aggiornamenti.
5. Se il display resta inutilizzato a lungo: `pio run -e lolin_d32_clear -t upload`.

| Sintomo | Cause probabili |
| --- | --- |
| Accenti sostituiti da altri simboli | Codifica del §4.2 e font non allineati |
| Testo coperto dal cartoncino | Margini del §3 da correggere con le misure del centramento |
| Eventi spariti dopo un RESET senza rete | Previsto: la memoria RTC si azzera |

## 13. Scelte confermate da Flavio (29/12/2026)

1. **Giornata subito dopo la configurazione** (§7), al posto della schermata "Esito".
2. **Avviso** quando Google rifiuta il codice del calendario (§6.7): senza, la cornice resterebbe ferma senza dire che serve un intervento.
3. **Dicitura corta del meteo**: `Pioggia alle 17`, al posto di "condizioni peggiori previste per le ore 17". Il meteo è un'indicazione di massima.
4. **Ambiente dimostrativo** (§9.1).

## 14. Limiti noti

- Dopo un errore si può vedere un appuntamento spostato o cancellato, fino al primo aggiornamento riuscito.
- L'icona del sole compare anche la sera.
- Con 20 eventi ricevuti e molti conclusi, quelli oltre il ventesimo non si conoscono: entrano solo nel conto finale.

## 15. Collaudo al banco

**Concluso il 29/12/2026** con il ciclo di 2 minuti (`lolin_d32_fast`). Per decisione di Flavio i casi 2, 7, 9 (schermate 2 e 3) e 11 sono rinviati al collaudo finale, prima della 1.0. Resoconto: [docs/reports/almanacco-fw-v0.6-resoconto.md](../reports/almanacco-fw-v0.6-resoconto.md).

| Caso (§11) | Data | Esito |
| --- | --- | --- |
| 1. Dimostrazione | 29/12/2026 | Superato: otto scene corrette, nulla coperto dal cartoncino. Foto in [docs/reports/almanacco-v0.6-photos](../reports/almanacco-v0.6-photos) |
| 2. Lettura a distanza | | Rinviato al collaudo finale: scene giudicate a posto, ma lettura da un metro non annotata |
| 3. Verifiche automatiche | 29/12/2026 | Superato: 276 OK, 0 ERRORE; 277 OK, 0 ERRORE con la riga in fondo definitiva |
| 4. Aggiornamento senza perdite | 29/12/2026 | Superato: rete, calendario e località ancora salvati |
| 5. Dopo la configurazione | 29/12/2026 | Superato: giornata circa 10 s dopo la chiusura dell'hotspot |
| 6. Ciclo | 29/12/2026 | Superato: 14 risvegli su 14 riusciti, con `Cena da Niccolò` tra gli eventi; alle 18:30 la fascia è passata all'evento successivo |
| 7. Errore di rete | | Rinviato al collaudo finale: la rete serviva ad altri. Eventi conservati, ora ferma e ripresa da sola sono stati visti nel caso 8; manca la prova con internet davvero assente |
| 8. Chiave cambiata | 29/12/2026 | Superato: due aggiornamenti rifiutati (`chiave errata`), eventi rimasti con l'ora ferma alle 18:48. Rimessa la chiave precedente nelle proprietà dello script, la cornice si è ripresa da sola al risveglio dopo, senza RESET. Inserimento di un codice nuovo dal portale non riprovato: codice invariato dalla v0.5 |
| 9. Schermate 1, 2 e 3 | 29/12/2026 (schermata 1) | Schermata 1 a posto. Schermate 2 e 3 rinviate al collaudo finale: controllate solo sul computer, dentro la zona sicura |
| 10. Segreti | 29/12/2026 | Superato: nei registri del 29/12 nessun URL dello script, chiave o coordinata. La password dell'hotspot è stampata apposta |
| 11. Stacco dell'USB | | Rinviato al collaudo finale |

Nome e versione nella riga in fondo sono stati aggiunti dopo il caso 6: i casi 4 e 6 sono stati provati prima, i casi 3 e 5 ripetuti dopo, il caso 8 provato solo dopo.

**Misure del ciclo**, dalle ultime statistiche stampate in ciascuna delle due serie. I 2 risvegli falliti della seconda sono quelli voluti del caso 8.

| Misura | Prima serie, 12 risvegli | Seconda serie, 6 risvegli (2 falliti) |
| --- | --- | --- |
| Eventi, totale | 4628-5942 ms, media 5302 | 4946-5732 ms, media 5209 (4 misure) |
| Meteo | 1495-2010 ms, media 1644 (4 misure) | 1501-1801 ms, media 1651 (2 misure) |
| Radio accesa con il meteo | 8,8-9,8 s, media 9,3 | 8,7-9,8 s, media 9,3 |
| Radio accesa senza il meteo | 6,9-8,5 s, media 7,7 | 6,0-7,6 s, media 6,7 |
| Ritardo sull'ora | +1,7-2,5 s, media +2,2 | +0,3-2,7 s, media +2,1 |
| Deriva stimata finale | +1,22 % | +1,31 % |

Nessun risveglio in anticipo da correggere, memoria RTC sempre valida, refresh completo in 3,3 s.

Memoria libera minima: 48 KB con l'hotspot (limite 30 KB), 82 KB nel ciclo.

Misure della compilazione: flash 81,1 % (ambiente normale) e 85,1 % (rapido), con 47 KB di font e icone; stato in memoria RTC 1888 byte, di cui 1336 per gli eventi.

## 16. Revisioni

| Versione | Data | Modifica |
| --- | --- | --- |
| 0.6.0 | 29/12/2026 | Prima stesura |
| 0.6.0 | 29/12/2026 | Margini definitivi dalle misure del centramento: 47, 17, 72 e 72 px (§3) |
| 0.6.0 | 29/12/2026 | Nome e versione a destra nella riga in fondo; testi dopo un errore accorciati in `Non aggiornato dalle…` (§6.7) |
| 0.6.0 | 29/12/2026 | Correzioni durante l'implementazione, confermate da Flavio: accenti separati ricomposti (§4.2), `Nessun evento oggi` su una riga (§6.6), esempio della seriale (§8), scena 8 (§9.1) |
| 0.6.0 | 29/12/2026 | Confermate le quattro scelte (§13); scene della demo con dati e immagini di riferimento (§9.1) |
