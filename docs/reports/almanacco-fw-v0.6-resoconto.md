# Almanacco firmware v0.6.0: resoconto dell'implementazione

*29 dicembre 2026 · Claude Code (Claude Opus 5.6) con Flavio Gambardella*

Comportamento e costanti sono nella specifica: [docs/specs/almanacco-spec-fw-v0.6-giornata.md](../specs/almanacco-spec-fw-v0.6-giornata.md). Qui solo ciò che lì non c'è. **Collaudo al banco concluso il 29/12/2026**, con quattro casi rinviati al collaudo finale: esiti e misure nel §15 della specifica.

## Decisioni di Flavio durante l'implementazione

| Domanda | Scelta |
| --- | --- |
| `Nessun evento oggi`: due righe nelle immagini, ma su una ci sta | Una riga: era un errore di calcolo della specifica |
| Accenti scritti come lettera più segno separato (tipico dei testi copiati da Mac) | Si ricompongono: `Niccolò` resta `Niccolò`, non `Niccolo` |
| Icona "poco nuvoloso", assente dalle sette scene | Aggiunta la scena 8 alla dimostrazione |
| Nome e versione sul display | `Almanacco v0.6.0` a destra nella riga in fondo |
| Testi dopo un errore, troppo lunghi per starci accanto | `Non aggiornato dalle…` al posto di `Ultimo aggiornamento riuscito alle…` |
| Casi 2, 7, 9 (schermate 2 e 3) e 11 | Rinviati al collaudo finale |

## Scelte tecniche

- **Font a 1 bit** generati sul computer con Pillow ([tools/genera_font.py](../../tools/genera_font.py)). Gli avanzamenti sono quelli naturali arrotondati, non quelli adattati alla griglia: solo così le righe coincidono al pixel con le immagini di riferimento.
- **Un byte per carattere** all'interno del firmware: un sottoinsieme di Windows-1252, 202 caratteri. I titoli si convertono una volta sola, quando arrivano.
- **Calcolo separato dal disegno**: `day_layout` decide righe, tagli e posizioni senza toccare il display, `day_screen` disegna. La stessa impaginazione serve al ciclo, alla dimostrazione e alle prove sul computer.
- **Il display legge sempre dalla memoria RTC**, anche dopo un aggiornamento riuscito: la strada dopo un errore è la stessa di tutti i giorni.
- **Versione in un punto solo**: `FIRMWARE_VERSION` in [include/board_pins.h](../../include/board_pins.h), usata da seriale e display.

## Verifiche fatte da Claude Code

- Scene 1-4, 6 e 7 disegnate sul computer: **0 pixel di differenza** dalle immagini di riferimento, prima di aggiungere nome e versione. La 5 differiva solo per il messaggio su una riga.
- Nessun pixel fuori dalla zona sicura per le otto scene e le schermate 1, 2 e 3.
- Verifiche di eventi, meteo e giornata sul computer: **233 OK, 0 ERRORE**. Sulla scheda, con quelle dell'ora: **277 OK, 0 ERRORE**.
- Cinque ambienti compilati senza errori né warning. Nessuna libreria nuova.

| Misura | v0.5 | v0.6 |
| --- | --- | --- |
| Flash `lolin_d32` | 1 533 901 byte (78,0 %) | 1 593 845 byte (81,1 %) |
| Flash `lolin_d32_fast` | 1 598 257 byte (81,3 %) | 1 673 353 byte (85,1 %) |
| Memoria RTC, stato del ciclo | 576 byte | 1888 byte su 8 KB, di cui 1336 di eventi |
| Memoria libera minima nel ciclo | 80 KB | 82 KB |
| Memoria libera minima con l'hotspot | 47 KB | 48 KB (limite 30 KB) |

UndefinedBehaviorSanitizer attivo nelle prove sul computer; AddressSanitizer non parte su questa versione di macOS.

## Dal collaudo

- **Un errore non svuota più il display.** Con la chiave cambiata, alle 18:50 e alle 18:52 gli eventi sono rimasti, con l'ora dell'ultimo aggiornamento ferma alle 18:48. Era il limite principale emerso con la v0.5.
- **La cornice riprova anche dopo un codice rifiutato.** Rimessa la chiave precedente nelle proprietà dello script, alle 18:54 si è ripresa da sola, senza RESET. L'avviso `premi RESET` resta giusto nel caso normale, quando la chiave è cambiata davvero.
- **La giornata compare circa 10 secondi dopo la chiusura dell'hotspot**, invece di aspettare la prima ora piena.

## Rinviato al collaudo finale

| Caso | Che cosa manca | Che cosa si sa già |
| --- | --- | --- |
| 2. Lettura a distanza | Annotare che cosa si legge a fatica da un metro | Scene giudicate a posto da Flavio |
| 7. Errore di rete | Internet davvero assente per due aggiornamenti, poi il ritorno | La giornata si disegna con la stessa funzione del caso 8. Non è stato provato con la v0.6 un risveglio senza DNS né NTP, in cui l'ora viene dall'orologio interno; con la v0.5 due errori veri del WiFi sono stati superati |
| 9. Schermate 2 e 3 | Vederle sul display. La 3 richiede una scheda senza rete salvata | Controllate sul computer; la 1 vista al banco |
| 11. Stacco dell'USB | Verificare che resti l'ultima schermata | Il display conserva l'immagine senza alimentazione |

Restano da osservare anche il **ciclo vero da un'ora** e il **cambio di giorno a mezzanotte**, coperti finora solo dalle verifiche automatiche. Si vedranno da soli nell'uso normale.

## Foto

In [almanacco-v0.6-photos](almanacco-v0.6-photos): le otto scene della dimostrazione, con dati finti e scattate prima di aggiungere nome e versione, e la prima giornata vera dopo la configurazione. Sono ritagliate e senza posizione GPS.
