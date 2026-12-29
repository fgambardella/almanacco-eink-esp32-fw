# Almanacco firmware v0.3.0: resoconto dell'implementazione

*14 dicembre 2026 · Claude Code (Claude Opus 5.5) con Flavio Gambardella*

Comportamento, costanti, collaudo e decisioni aperte sono nella specifica: [docs/specs/almanacco-spec-fw-v0.3-ora-risveglio.md](../specs/almanacco-spec-fw-v0.3-ora-risveglio.md). Qui solo ciò che lì non c'è.

| Commit | Contenuto |
| --- | --- |
| `af44001` | Firmware v0.3.0, README, PROVENANCE |
| `9af6a06` | Collaudo (§11) e decisioni aperte (§10) |

## Scelte tecniche

- **SNTP**: chiamate `esp_sntp_*` di ESP-IDF invece di `configTzTime()`, per ignorare i server NTP proposti dal router (DHCP) e fermare il client prima di spegnere il WiFi. La riuscita è data dall'avviso di sincronizzazione, non dall'ora interna.
- **Scarto dell'ora interna**: misurato con il timer monotono `esp_timer`, che la sincronizzazione non tocca.
- **Deriva**: divisa per la somma dei sonni dall'ultima sincronizzazione riuscita, così resta corretta anche dopo una veglia senza NTP (verificato nei casi 4 e 5).
- **Memoria RTC**: struttura `RTC_DATA_ATTR` senza costruttori (un costruttore la azzererebbe a ogni risveglio) con marcatore di validità.
- **Sonno**: il prossimo risveglio si calcola prima del refresh, per scriverlo sul display; la durata si ricalcola subito prima del deep sleep.
- **Quarzo RTC**: assente, verificato sullo schema ufficiale LOLIN D32 REV 1.0.0 (dettagli nel README).

## Scostamenti dalla specifica

| Specifica | Implementazione |
| --- | --- |
| Testi di errore del §6 | Aggiunti `nessuna risposta dal router` e `associazione rifiutata, codice WiFi N` per i due casi del passo 1 non elencati |
| Schermata 2 | Riga in più: `Ora: HH:MM, Lun 14/12/2026` oppure `Ora: non ricevuta` |
| Seriale | Righe in più: `Causa del risveglio`, `Memoria RTC`, `Puntualita'` (risveglio reale contro previsto) e il motivo dello spegnimento dell'hotspot tra parentesi, `(senza attivita')` o `(tetto massimo)` |
| Verifiche del §5.4.1 | 5 casi aggiunti: ora piena esatta, mezzo secondo prima, tre con le costanti rapide |
| Attesa della seriale | I 2 s restano anche ai risvegli, per il monitor al banco |

## Verifiche fatte da Claude Code

- Compilazione dei tre ambienti senza errori né warning (`-Wall -Wextra`); flash al 68,9%.
- Funzione del sonno e casi del §5.4.1 provati sul computer prima del banco: 15 OK.
- Password di casa assente da seriale e display (lettura del codice e ricerca nei registri del collaudo).

## Imprevisti e correzioni

- `log2file` scrive in `logs/`, non nella radice: README e `.gitignore` corretti.
- Il primo avvio dopo il caricamento è sfuggito al monitor: le verifiche automatiche sono state viste dopo il RESET del caso 6.

## Non verificato

- Ciclo reale a 60 minuti e cambi d'ora reali (rinviati per decisione, §10 della specifica).
- Errori del display durante il ciclo, errore TLS isolato con NTP riuscito.

## Prossimi passi

Le tre decisioni nel §10 della specifica (ritardo casuale dell'NTP, NTP dopo un errore DNS, "Aggiornato alle 06:59"), da prendere prima della v0.4.
