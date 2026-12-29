# Almanacco firmware: specifica "Centramento del display"

*Primo passo della v0.6 · 29 dicembre 2026 · Autore della specifica: Flavio Gambardella con Claude · Licenza del firmware: GPL-3.0-or-later*

Questa specifica descrive **solo il comportamento** di una modalità di servizio che disegna cinque cornici concentriche, per centrare il display dietro il passe-partout prima di fissarlo. Parte dal firmware v0.5.0. Il firmware normale non cambia.

---

## 0. Regole per chi implementa

1. Valgono le regole clean room del §0 delle specifiche precedenti: non cercare, aprire, clonare né citare `kristiantm/eink-family-calendar-esp32` o altri progetti di "e-ink family calendar".
2. Nessuna libreria nuova. Nuove fonti, se servono, in `PROVENANCE.md`.
3. Se manca un dettaglio, chiedere a Flavio.
4. Commenti nel codice in italiano.
5. Commit e push solo dopo il sì di Flavio.

## 1. Obiettivo

Il passe-partout copre i bordi dell'area attiva. Le cornici, distanti circa 1 mm e con tratti diversi, fanno vedere di quanto e verso dove il display è spostato.

**Fuori dallo scopo**: zona sicura, font, icone e schermata della giornata (specifica v0.6 principale).

## 2. Attivazione

- Ambiente PlatformIO separato, `lolin_d32_center`, con il flag `ALMANACCO_CENTER_SCREEN`, sul modello di `lolin_d32_clear`. L'ambiente predefinito non cambia.
- **Niente radio, niente hotspot, nessuna lettura o scrittura delle impostazioni salvate**: rete, calendario e località restano intatti.
- La versione resta v0.5.0. In seriale, dopo l'intestazione: `Modalita' centramento: cinque cornici di prova`.

## 3. Sequenza

A ogni accensione o RESET, una volta sola: accensione della driver board, un refresh completo con il disegno del §4, ibernazione del pannello, PWR basso e bloccato, deep sleep senza risveglio. Stessa gestione dei tempi e degli errori della modalità pulizia (timeout di BUSY, refresh troppo breve).

L'immagine resta visibile **senza alimentazione**: il centramento si fa a USB scollegato.

## 4. Disegno

Verticale, 480×800, con la rotazione attuale. Sfondo bianco, solo nero, solo ASCII.

### 4.1 Cornici

Scala del pannello: 4,902 px/mm. Apertura misurata: 90×140 mm, cioè circa 441×686 px. I margini sono la distanza in px tra il bordo dell'area attiva e il lato **esterno** della linea, uguali a sinistra e destra e uguali sopra e sotto.

| N. | Posizione teorica | Margine sx/dx | Margine sopra/sotto | Tratto |
| --- | --- | --- | --- | --- |
| 1 | 1 mm fuori dall'apertura | 15 | 52 | Linea continua |
| 2 | Sul bordo | 20 | 57 | Solo punti |
| 3 | 1 mm dentro | 25 | 62 | Solo trattini lunghi |
| 4 | 2 mm dentro | 30 | 67 | Punto, trattino |
| 5 | 3 mm dentro | 35 | 72 | Punto, punto, trattino |

- Spessore 2 px, quindi 3 px bianchi tra una cornice e l'altra.
- Punto 2 px, trattino 12 px, spazio 4 px. Solo per la cornice 3: trattino 24 px e spazio 6 px, per distinguerla dalle vicine.
- Il motivo è **simmetrico rispetto al centro di ogni lato**: lati opposti identici. Negli angoli può interrompersi.
- Margini e misure del tratto sono costanti in un solo punto del codice.

### 4.2 Al centro

- Una croce di 40 px nel centro esatto dell'area attiva.
- Sopra la croce, `ALTO`, per non confondere il verso.
- Sotto la croce, la legenda: per ogni cornice il numero, un campione orizzontale del tratto lungo almeno 120 px e la posizione (`1 mm fuori`, `sul bordo`, `1 mm dentro`, `2 mm dentro`, `3 mm dentro`).
- Tutto entro 300×400 px centrati, lontano dalle cornici.

## 5. Criteri di accettazione

**Verificabili da chi implementa:**

- Tutti gli ambienti compilano senza errori né warning nel codice del progetto.
- Il firmware degli altri ambienti non cambia comportamento.
- README aggiornato con l'uso della modalità.

**Verificabili da Flavio al banco:**

1. In seriale: riga della modalità, `Refresh completo` di circa 3,3 s, driver board spenta, deep sleep.
2. Cinque cornici complete su tutti i lati, con tratti distinguibili a occhio.
3. Staccando l'USB l'immagine resta.
4. Dopo aver ricaricato il firmware normale **senza erase**, rete, calendario e località sono ancora salvati.

## 6. Procedura di montaggio (per Flavio)

### 6.1 Preparazione

1. Caricare: `pio run -e lolin_d32_center -t upload`. Controllare i criteri 1 e 2, poi **staccare l'USB**.
2. Se il pannello ha ancora la pellicola protettiva, toglierla adesso.
3. Tagliare due strisce di nastro in poliimmide larghe 25 mm, più lunghe del lato corto del pannello di circa 8 mm per parte.
4. Con il pannello a faccia in giù su un panno morbido, incollarle sul retro, di traverso, lontano dal cavetto piatto e dall'adattatore. Le estremità sporgono ai due lati con la **parte adesiva verso il davanti**.
5. Coprire le quattro estremità adesive con pezzetti di carta da forno, così il cartoncino può scorrere.

### 6.2 Centramento

1. Girare il pannello a faccia in su, in piano, e appoggiarci sopra il passe-partout con lo smusso in vista e la scritta `ALTO` in alto.
2. Guardare dall'alto, perpendicolarmente. Per ogni lato, individuare la **cornice più esterna che si vede**. Controllo rapido: **contare le linee** visibili; se l'apertura è esattamente 90×140 mm e tutto è centrato, sono quattro per lato.
3. **Spostamento**: sinistra e destra devono mostrare la stessa cornice; sopra e sotto devono mostrare la stessa cornice. Le due coppie possono essere diverse tra loro: vuol dire solo che l'apertura reale non è esattamente 90×140 mm.
4. **Rotazione**: lungo ogni lato la cornice più esterna deve restare la stessa da un'estremità all'altra. È il controllo più importante, perché una rotazione non si corregge nel firmware.
5. Per spostare, muovere il cartoncino e non il pannello, **verso il lato dove si vedono meno linee**. Non premere mai sul vetro.

### 6.3 Fissaggio

1. Tenendo fermo il cartoncino, sfilare la carta da forno da un'estremità alla volta e far aderire il nastro premendo **solo fuori dal pannello**.
2. Ricontrollare i quattro lati. Se qualcosa si è mosso, staccare e ripetere.
3. Girare tutto tenendo insieme cartoncino e pannello con due mani, e aggiungere nastro lungo i bordi sul retro, senza coprire né tirare il cavetto piatto.
4. Ricollegare l'USB, premere RESET e controllare che il disegno si aggiorni regolarmente.
5. Fotografare il risultato dall'alto e compilare la tabella del §7.

Se il display resta inutilizzato a lungo dopo la prova: `pio run -e lolin_d32_clear -t upload`.

## 7. Risultato da riportare

Misure del 29/12/2026, prima con il disegno centrato sull'area attiva, poi con il disegno spostato di 15 px a destra (§9):

| Lato | Disegno centrato | Disegno spostato |
| --- | --- | --- |
| Sinistra | 5 | 2 |
| Destra | 1, con del bianco oltre la linea | 2 |
| Sopra | 2 | 2 |
| Sotto | 2 | 2 |

Da questi valori si ricavano i quattro margini della zona sicura della v0.6, oggi 32 px ai lati e 72 px sopra e sotto. La lettura è precisa a circa 1 mm; uno spostamento residuo si compensa con margini diversi sui lati opposti.

| Cosa si vede | Significato |
| --- | --- |
| Continua a sinistra, trattini a destra | L'apertura è troppo a sinistra: spostare il cartoncino verso **destra** di circa 1 mm |
| Bianco oltre la linea continua su tutti i lati | Apertura più grande del previsto: nessun problema |
| Nessuna cornice visibile su un lato | Spostamento di oltre 3 mm, oppure apertura molto più piccola |
| Cornice diversa alle due estremità di un lato | Display ruotato: correggere prima di fissare |

## 8. Prompt per la sessione di Claude Code

> Implementa la specifica allegata "Centramento del display" nel repository `almanacco-eink-esp32-fw`, partendo dalla v0.5.0, e nient'altro. Rispetta le regole del §0. Riusa la struttura della modalità pulizia schermo. Verifica i criteri del §5 che puoi controllare da solo, poi guidami nella prova al banco un passo alla volta. Chiedimi conferma prima di caricare il firmware sulla scheda e prima di commit e push.

## 9. Esito del collaudo (29 dicembre 2026)

**Criteri del §5 tutti superati.** In seriale: riga della modalità, `Refresh completo: 3340 ms`, driver board spenta, deep sleep. Cinque cornici complete e distinguibili, immagine conservata a USB scollegato, rete, calendario e località ancora salvati dopo aver ricaricato il firmware normale senza erase.

**Scelta di Flavio: si sposta il disegno, non il cartoncino.** Con il passe-partout nella posizione adatta al cavetto, l'apertura è circa 3 mm a destra del centro dell'area attiva. Tutto il disegno (cornici, croce, `ALTO`, legenda) è quindi spostato di **15 px a destra**, con le costanti `MAT_OFFSET_X_PX = 15` e `MAT_OFFSET_Y_PX = 0` in `include/board_pins.h`. Di conseguenza:

- i margini sinistro e destro del §4.1 e il centro della croce del §4.2 valgono prima dello spostamento;
- 15 px è il massimo possibile: la cornice 1 a destra arriva all'ultimo pixel del pannello;
- lo spostamento vale solo per la modalità centramento. Le schermate del firmware normale non sono cambiate.

**Margini per la zona sicura della v0.6**, ricavati spostando di 15 px quelli attuali (precisione circa 1 mm):

| Lato | Bordo dell'apertura | Margine attuale | Margine proposto |
| --- | --- | --- | --- |
| Sinistra | 35 px | 32 px | 47 px |
| Destra | 5 px | 32 px | 17 px |
| Sopra | 57 px | 72 px | 72 px |
| Sotto | 57 px | 72 px | 72 px |
