// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Pagina di configurazione servita dall'hotspot (§5.2 della specifica).
//
// Tutto in un'unica stringa costante, senza risorse esterne: il telefono
// collegato all'hotspot non ha internet, quindi niente CDN, font o script
// scaricati. I testi sono in italiano UTF-8 (nel browser le lettere
// accentate funzionano, a differenza del display).
//
// Regole di sicurezza della pagina:
// - i nomi delle reti arrivano da chiunque abbia un router nei paraggi:
//   si inseriscono SEMPRE con textContent, mai come HTML;
// - la password salvata non arriva mai alla pagina: per riusare la rete
//   salvata la pagina chiede alla cornice di usarla ("saved=1");
// - lo stesso vale per il codice del calendario: la pagina sa solo se è
//   collegato, mai con quale indirizzo o chiave;
// - la località si sceglie da un elenco preparato dalla cornice: la pagina
//   rimanda solo la posizione scelta, mai le coordinate.
//
// Durate e intervalli arrivano da /api/state, quindi restano definiti solo
// in board_pins.h.

#pragma once

namespace portal_page {

constexpr const char kHtml[] = R"rawliteral(<!DOCTYPE html>
<html lang="it">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Configura Almanacco</title>
<style>
:root { color-scheme: light dark; --fg:#1b1b1b; --bg:#fafaf7; --muted:#5d5d5d; --line:#d0d0c8;
  --accent:#1f4e8c; --ok:#1d6b35; --err:#a3221b; --box:#ffffff; }
@media (prefers-color-scheme: dark) {
  :root { --fg:#eeeeea; --bg:#151515; --muted:#a8a8a0; --line:#3a3a36; --accent:#8db4ec;
    --ok:#7fd198; --err:#ff9a90; --box:#1f1f1f; }
}
* { box-sizing: border-box; }
[hidden] { display:none !important; }
body { margin:0; padding:16px; font:17px/1.45 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
  color:var(--fg); background:var(--bg); }
ol { margin:.4rem 0; padding-left:1.4rem; }
.mono { font-family:ui-monospace, Menlo, Consolas, monospace; overflow-wrap:anywhere; }
main { max-width:32rem; margin:0 auto; }
h1 { font-size:1.6rem; margin:.2rem 0 1rem; }
h2 { font-size:1.1rem; margin:1.4rem 0 .5rem; }
p { margin:.4rem 0; }
.muted { color:var(--muted); font-size:.93rem; }
.box { background:var(--box); border:1px solid var(--line); border-radius:10px; padding:12px 14px; }
button { font:inherit; border-radius:8px; border:1px solid var(--accent); padding:.65rem 1rem;
  background:var(--accent); color:var(--bg); cursor:pointer; }
button.secondary { background:transparent; color:var(--accent); }
button:disabled { opacity:.5; cursor:default; }
label { display:block; font-weight:600; margin:.9rem 0 .3rem; }
input[type=text], input[type=password] { width:100%; font:inherit; padding:.6rem .7rem;
  border:1px solid var(--line); border-radius:8px; background:var(--box); color:var(--fg); }
.check { display:flex; gap:.5rem; align-items:center; font-weight:400; margin-top:.5rem; }
ul { list-style:none; padding:0; margin:.5rem 0; }
li button { width:100%; text-align:left; display:flex; justify-content:space-between; gap:.8rem;
  background:var(--box); color:var(--fg); border-color:var(--line); margin-bottom:6px; }
li button[aria-pressed=true] { border-color:var(--accent); outline:2px solid var(--accent); }
.net-name { overflow-wrap:anywhere; font-weight:600; }
.net-info { color:var(--muted); white-space:nowrap; font-size:.9rem; }
.row { display:flex; gap:.6rem; flex-wrap:wrap; align-items:center; }
#status:empty { display:none; }
#status { margin-top:1rem; }
#status.ok { border-color:var(--ok); }
#status.err { border-color:var(--err); }
#status .title { font-weight:700; }
#status.ok .title { color:var(--ok); }
#status.err .title { color:var(--err); }
footer { margin-top:1.5rem; }
#place-box { margin-top:1rem; }
#place-box .title { font-weight:700; }
#place-box.ok { border-color:var(--ok); }
#place-box.err { border-color:var(--err); }
#place-box.ok .title { color:var(--ok); }
#place-box.err .title { color:var(--err); }
fieldset { border:0; margin:0; padding:0; min-width:0; }
.choice { border:1px solid var(--line); border-radius:8px; padding:.6rem .7rem; }
</style>
</head>
<body>
<main>
<h1>Configura Almanacco</h1>

<section id="saved" class="box" hidden>
  <p>Rete salvata: <strong id="saved-name"></strong></p>
  <p class="muted">Puoi lasciarla così, oppure sceglierne un'altra qui sotto. Per cambiare solo il
    calendario o la località non serve riscrivere la password: lascia vuoto il nome della rete.</p>
  <p><button type="button" id="keep" class="secondary">Mantieni questa rete</button></p>
</section>

<h2>Reti trovate</h2>
<p id="scan-msg" class="muted">Ricerca delle reti…</p>
<ul id="nets"></ul>
<button type="button" id="rescan" class="secondary">Aggiorna elenco</button>

<form id="form" autocomplete="off">
  <label for="ssid">Nome della rete</label>
  <input type="text" id="ssid" name="ssid" autocapitalize="none" autocorrect="off" spellcheck="false">
  <p class="muted">Scegli una rete dall'elenco oppure scrivi il nome a mano (per le reti nascoste).
    La cornice usa solo reti a 2,4 GHz.</p>
  <label for="pass">Password</label>
  <input type="password" id="pass" name="pass" autocapitalize="none" autocorrect="off" spellcheck="false">
  <label class="check"><input type="checkbox" id="show"> Mostra la password</label>
  <p class="muted">Lascia vuoto solo per le reti aperte, senza password.</p>

  <h2>Calendario</h2>
  <p id="cal-state"></p>
  <label for="code">Codice di collegamento</label>
  <input type="text" id="code" name="code" autocapitalize="none" autocorrect="off" spellcheck="false">
  <p id="code-hint" class="muted">Facoltativo: se lo lasci vuoto, il collegamento resta com'è.</p>
  <label class="check" id="unlink-row" hidden><input type="checkbox" id="unlink"> Rimuovi il collegamento al calendario</label>
  <p class="muted">Il codice si prepara prima, dal computer:</p>
  <ol class="muted">
    <li>crea lo script di Almanacco nel tuo account Google;</li>
    <li>pubblicalo come app web;</li>
    <li>esegui la funzione <span class="mono">configura</span>;</li>
    <li>copia qui tutto il codice stampato nel registro.</li>
  </ol>
  <p class="muted">Guida completa, da aprire quando hai internet:<br><span id="guide" class="mono"></span></p>

  <h2>Meteo</h2>
  <p id="place-state"></p>
  <label for="place">Comune</label>
  <input type="text" id="place" name="place" autocorrect="off" spellcheck="false" maxlength="80">
  <p class="muted">Facoltativo: se lo lasci vuoto, la località resta com'è. Dopo il collegamento scegli
    quella giusta da un elenco.</p>
  <label class="check" id="unplace-row" hidden><input type="checkbox" id="unplace"> Rimuovi la località</label>
  <p><button type="submit" id="save">Salva e collega</button></p>
</form>

<div id="status" class="box" role="status" aria-live="polite"></div>

<section id="place-box" class="box" aria-labelledby="place-title" hidden>
  <p id="place-title" class="title" role="status" aria-live="polite"></p>
  <p id="place-text"></p>
  <form id="choose-form">
    <fieldset id="place-choices" aria-labelledby="place-title"></fieldset>
    <p><button type="submit" id="place-use">Usa questa località</button></p>
  </form>
  <form id="search-form">
    <label for="place-again">Comune</label>
    <input type="text" id="place-again" autocorrect="off" spellcheck="false" maxlength="80">
    <p class="row"><button type="submit" id="place-search" class="secondary">Cerca di nuovo</button>
      <button type="button" id="place-skip" class="secondary">Salta</button></p>
  </form>
</section>

<footer>
  <p id="countdown" class="muted"></p>
</footer>
</main>

<script>
"use strict";
const $ = (id) => document.getElementById(id);
const STEP_NAMES = { 1: "associazione alla rete", 2: "indirizzo IP", 3: "DNS", 4: "connessione a Google" };

let cfg = null;            // ultimo /api/state ricevuto
let lastContact = 0;       // istante dell'ultima risposta della cornice (orologio del browser)
let stateAt = 0;           // istante in cui è arrivato cfg
let capLeftAtState = 0;    // secondi al tetto massimo, al momento di stateAt
let closeAtState = -1;     // secondi allo spegnimento dopo l'esito, -1 se non previsto
let checking = false;      // la cornice sta lavorando: la pagina chiede spesso lo stato
let locked = false;        // modulo principale bloccato, anche mentre si sceglie la località
let pollTimer = null;
let scanTimer = null;

// Ogni richiesta riuscita alla cornice conta come attività: il conto alla
// rovescia del browser riparte da lì.
async function api(path, options) {
  const res = await fetch(path, Object.assign({ cache: "no-store" }, options || {}));
  const data = await res.json();
  return { status: res.status, data: data };
}

function noteContact(state) {
  cfg = state;
  lastContact = stateAt = Date.now();
  capLeftAtState = state.left_s;
  closeAtState = (state.check && state.check.close_s !== undefined) ? state.check.close_s : -1;
}

function fmt(seconds) {
  const s = Math.max(0, Math.ceil(seconds));
  return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
}

function updateCountdown() {
  if (!cfg) return;
  const now = Date.now();
  const sinceState = (now - stateAt) / 1000;
  const el = $("countdown");
  if (closeAtState >= 0) {
    el.textContent = "L'hotspot si spegne tra " + fmt(closeAtState - sinceState) +
      ". Poi trovi l'esito sul display della cornice.";
    return;
  }
  // Il conto dell'inattività riparte a ogni risposta della cornice; quello
  // del tetto massimo no.
  const idleLeft = cfg.idle_s - (now - lastContact) / 1000;
  const capLeft = capLeftAtState - sinceState;
  if (capLeft <= idleLeft) {
    el.textContent = "L'hotspot si spegne tra " + fmt(capLeft) + " (durata massima raggiunta).";
  } else {
    el.textContent = "L'hotspot si spegne tra " + fmt(idleLeft) +
      " se non usi questa pagina (al massimo tra " + fmt(capLeft) + ").";
  }
}

// Il riquadro dell'esito è in fondo alla pagina, ma "Mantieni questa rete" è
// in cima: senza scorrere fin lì, chi preme quel pulsante non vedrebbe né
// l'attesa né l'errore. Si scorre solo quando il messaggio cambia, non a ogni
// aggiornamento dello stato, così chi sta leggendo altrove non viene spostato.
let shownTitle = "";
function revealStatus(title) {
  if (title === shownTitle) return;
  shownTitle = title;
  const calm = matchMedia("(prefers-reduced-motion: reduce)").matches;
  $("status").scrollIntoView({ behavior: calm ? "auto" : "smooth", block: "center" });
}

function setStatus(kind, title, lines) {
  const box = $("status");
  box.className = "box " + (kind || "");
  box.replaceChildren();
  const t = document.createElement("p");
  t.className = "title";
  t.textContent = title;
  box.appendChild(t);
  for (const line of lines || []) {
    const p = document.createElement("p");
    p.textContent = line;
    box.appendChild(p);
  }
  revealStatus(title);
}

function setBusy(busy, lock) {
  checking = busy;
  locked = busy || lock === true;
  busy = locked;
  for (const id of ["ssid", "pass", "save", "keep", "rescan", "code", "unlink", "place", "unplace"]) $(id).disabled = busy;
  for (const b of document.querySelectorAll("#nets button")) b.disabled = busy;
}

function signalWords(rssi) {
  if (rssi >= cfg.rssi_excellent) return "ottimo";
  if (rssi >= cfg.rssi_good) return "buono";
  return "debole";
}

function showSaved() {
  const has = cfg.saved !== null;
  $("saved").hidden = !has;
  if (has) $("saved-name").textContent = cfg.saved;
  $("cal-state").textContent = cfg.linked ? "Calendario collegato" : "Calendario non collegato";
  $("unlink-row").hidden = !cfg.linked;
  if (!cfg.linked) $("unlink").checked = false;
  $("guide").textContent = cfg.guide;
  const hasPlace = cfg.place_saved !== null;
  $("place-state").textContent = hasPlace ? "Località: " + cfg.place_saved : "Località non impostata";
  $("unplace-row").hidden = !hasPlace;
  if (!hasPlace) $("unplace").checked = false;
}

// --- Elenco delle reti -----------------------------------------------------

function renderNetworks(list) {
  const ul = $("nets");
  ul.replaceChildren();
  for (const net of list) {
    const li = document.createElement("li");
    const b = document.createElement("button");
    b.type = "button";
    b.setAttribute("aria-pressed", net.ssid === $("ssid").value ? "true" : "false");
    const name = document.createElement("span");
    name.className = "net-name";
    name.textContent = net.ssid;
    const info = document.createElement("span");
    info.className = "net-info";
    info.textContent = "segnale " + signalWords(net.rssi) + " (" + net.rssi + " dBm)" +
      (net.open ? ", aperta" : "");
    b.append(name, info);
    b.addEventListener("click", () => {
      $("ssid").value = net.ssid;
      for (const other of ul.querySelectorAll("button")) other.setAttribute("aria-pressed", "false");
      b.setAttribute("aria-pressed", "true");
      $("pass").value = "";
      if (net.open) { $("save").focus(); } else { $("pass").focus(); }
    });
    b.disabled = locked;
    li.appendChild(b);
    ul.appendChild(li);
  }
  $("scan-msg").textContent = list.length ? "Ordinate dal segnale più forte." :
    "Nessuna rete trovata. Prova ad aggiornare l'elenco, oppure scrivi il nome a mano.";
}

async function loadScan(refresh) {
  clearTimeout(scanTimer);
  try {
    const r = await api("/api/scan" + (refresh ? "?refresh=1" : ""));
    lastContact = Date.now();
    if (r.data.scanning) {
      $("scan-msg").textContent = "Ricerca delle reti…";
      scanTimer = setTimeout(() => loadScan(false), cfg.poll_s * 1000);
      return;
    }
    renderNetworks(r.data.networks);
  } catch (e) {
    $("scan-msg").textContent = "Elenco non disponibile. Riprova tra poco.";
  }
}

// --- Collegamento e prova ---------------------------------------------------

function times(c) {
  const parts = ["associazione " + c.assoc_ms + " ms"];
  if (c.ip_ms) parts.push("IP " + c.ip_ms + " ms");
  if (c.dns_ms) parts.push("DNS " + c.dns_ms + " ms");
  if (c.https_ms) parts.push("HTTPS " + c.https_ms + " ms");
  if (c.calendar.tried) parts.push("eventi " + c.calendar.ms + " ms");
  parts.push("totale " + (c.total_ms + c.calendar.ms) + " ms");
  return "Tempi: " + parts.join(", ") + ".";
}

// Perché gli eventi non sono arrivati, in italiano chiaro.
function calendarError(cal) {
  switch (cal.error) {
    case "connection": return "La connessione sicura a Google non è riuscita.";
    case "timeout": return "Google non ha risposto in tempo.";
    case "access": return "Google chiede di accedere: pubblica lo script con accesso \"Chiunque\".";
    case "key": return "La chiave non è quella giusta. Esegui di nuovo configura e copia tutto il codice.";
    case "http":
      if (cal.http_status === 404) return "Google non trova lo script (HTTP 404): il codice è incompleto oppure la pubblicazione è stata eliminata.";
      return "Google ha risposto con un errore (HTTP " + cal.http_status + ").";
    case "internal": return "Lo script ha avuto un errore. Guarda le esecuzioni nell'editor di Google.";
    case "script": return "Lo script non ha accettato la richiesta: controlla di avere l'ultima versione.";
    default: return "La risposta non è valida: controlla che lo script sia pubblicato correttamente.";
  }
}

// Esito del calendario: { ok, title, lines }.
function calendarResult(cal) {
  const rejected = "Il codice non è stato salvato" + (cfg.linked ? ": resta il collegamento precedente." : ".") +
    " Correggilo e riprova.";
  if (cal.outcome === "save_failed") {
    return { ok: false, title: "Rete salvata, calendario no.",
      lines: ["La cornice non è riuscita a scrivere nella sua memoria. Riprova."] };
  }
  if (cal.outcome === "rejected") {
    return { ok: false, title: "Rete salvata, calendario non collegato.", lines: [calendarError(cal), rejected] };
  }
  if (!cal.linked) {
    return { ok: true, title: "Fatto! Rete salvata e internet funziona.",
      lines: [cal.outcome === "removed" ? "Collegamento al calendario rimosso." : "Calendario non collegato."] };
  }
  if (cal.error === "none") {
    const lines = ["Calendario collegato. Eventi di oggi: " + cal.total + "."];
    if (cal.ignored > 0) lines.push("Attenzione: calendari non letti: " + cal.ignored + ".");
    return { ok: true, title: "Fatto! Rete salvata.", lines: lines };
  }
  const lines = [calendarError(cal)];
  lines.push(cal.outcome === "saved" ?
    "Il codice è stato salvato lo stesso, perché può essere giusto: la cornice riproverà da sola." :
    !cal.rejected ? "Il collegamento salvato non è cambiato: la cornice riproverà da sola." :
    "Il codice salvato non funziona più: incolla quello nuovo in \"Codice di collegamento\" e premi \"Salva e collega\".");
  return { ok: false, title: "Rete salvata, ma gli eventi non sono arrivati.", lines: lines };
}

function showCheck(c) {
  if (c.state === "running") {
    setStatus("", "Collegamento in corso…",
      ["Passo " + c.step + " di 4: " + STEP_NAMES[c.step] + ".",
       "Se il telefono si stacca per un momento dall'hotspot, ricollegalo: la pagina riprende da sola."]);
    return;
  }
  if (c.state !== "done") return;
  const ssid = c.ssid;
  const nothingSaved = "Niente è stato salvato" + (cfg.saved !== null ? ": resta la rete " + cfg.saved + "." : ".");
  switch (c.error) {
    case "none": {
      const res = calendarResult(c.calendar);
      setStatus(res.ok ? "ok" : "err", res.title, res.lines.concat(["Rete: " + ssid + ".", times(c)]));
      break;
    }
    case "save_failed":
      setStatus("err", "Rete non salvata.", [
        "Nome e password sono giusti, ma la cornice non è riuscita a scriverli nella sua memoria. Riprova."]);
      break;
    case "not_found":
      setStatus("err", "Rete non trovata.", [
        "Controlla il nome, maiuscole comprese. La cornice vede solo le reti a 2,4 GHz, non quelle a 5 GHz; " +
        "se la rete è lontana, avvicina la cornice al router.", nothingSaved]);
      break;
    case "wrong_password":
      setStatus("err", "Password errata.", ["Il router ha rifiutato la password. Correggila e riprova.", nothingSaved]);
      break;
    case "assoc_timeout":
      setStatus("err", "Il router non ha risposto.", [
        "Nessuna risposta entro " + cfg.wifi_timeout_s + " secondi. Controlla nome e password e riprova.", nothingSaved]);
      break;
    case "assoc_other":
      setStatus("err", "Collegamento non riuscito (codice WiFi " + c.wifi_reason + ").", [
        "Controlla nome e password e riprova.", nothingSaved]);
      break;
    case "no_ip":
      setStatus("err", "Nessun indirizzo dal router.", [
        "La cornice si è collegata, ma il router non le ha assegnato un indirizzo (DHCP). " +
        "Riprova; se succede ancora, riavvia il router.", nothingSaved]);
      break;
    case "dns":
      setStatus("err", "Rete salvata, ma internet non risponde.", [
        "Nome e password sono giusti, quindi la rete è stata salvata. Però il nome www.google.com " +
        "non è stato risolto (DNS): controlla che il router sia collegato a internet."].concat(
        c.calendar.outcome === "saved" ? ["Il codice del calendario è stato salvato, ma non è stato provato."] : [],
        [times(c)]));
      break;
    case "tls":
      setStatus("err", "Rete salvata, ma la connessione sicura non è riuscita.", [
        "Nome e password sono giusti, quindi la rete è stata salvata. La connessione sicura a Google " +
        "non è riuscita (errore TLS " + c.tls_error + "): può dipendere da un filtro del router.", times(c)]);
      break;
    case "http_status":
      setStatus("err", "Rete salvata, ma internet risponde in modo strano.", [
        "Nome e password sono giusti, quindi la rete è stata salvata. Google ha risposto con il codice " +
        c.http_status + " invece di " + cfg.expected_status + ": la rete potrebbe chiedere un accesso " +
        "da browser o filtrare il traffico.", times(c)]);
      break;
  }
}

// --- Località del meteo ------------------------------------------------------

function weatherError(p) {
  switch (p.error) {
    case "connection": return "la connessione sicura a Open-Meteo non è riuscita";
    case "timeout": return "Open-Meteo non ha risposto in tempo";
    case "quota": return "troppe richieste da questa linea, riprova più tardi";
    case "http": return "Open-Meteo ha risposto con un errore (HTTP " + p.http_status + ")";
    default: return "la risposta di Open-Meteo non è valida";
  }
}

function renderChoices(results) {
  const box = $("place-choices");
  box.replaceChildren();
  results.forEach((r, i) => {
    const label = document.createElement("label");
    label.className = "check choice";
    const radio = document.createElement("input");
    radio.type = "radio";
    radio.name = "place-choice";
    radio.value = String(i);
    const text = document.createElement("span");
    const name = document.createElement("span");
    name.className = "net-name";
    name.textContent = r.name;
    const where = [r.province, r.region].filter((s) => s.length > 0).join(", ");
    text.append(name, where ? " (" + where + ")" : "");
    label.append(radio, text);
    box.appendChild(label);
  });
}

// Si ridisegna solo quando cambia qualcosa: altrimenti l'aggiornamento
// periodico cancellerebbe la scelta o il testo che l'utente sta scrivendo.
let shownPlace = "";
function showPlace(p) {
  const key = p.phase + "/" + p.id;
  if (key === shownPlace) return;
  shownPlace = key;
  const box = $("place-box");
  let kind = "";
  let title = "";
  let text = "";
  const choosing = p.phase === "choosing";
  const found = choosing && p.error === "none" && p.results.length > 0;
  switch (p.phase) {
    case "searching": title = "Ricerca della località…"; break;
    case "testing": title = "Località salvata. Prova del meteo…"; break;
    case "tested":
      kind = p.error === "none" ? "ok" : "err";
      title = p.error === "none" ? "Meteo: OK" : "Meteo: errore, " + weatherError(p) + ".";
      text = "Località salvata: " + cfg.place_saved + "." +
        (p.error === "none" ? "" : " La cornice riproverà da sola.");
      break;
    case "skipped":
      title = "Scelta saltata.";
      text = cfg.place_saved !== null ? "Resta la località " + cfg.place_saved + "." : "Località non impostata.";
      break;
    case "removed": title = "Località rimossa."; break;
    case "save_failed":
      kind = "err";
      title = "Località non modificata.";
      text = "La cornice non è riuscita a scrivere nella sua memoria. Riprova.";
      break;
    case "choosing":
      if (p.error !== "none") {
        kind = "err";
        title = "La ricerca non è riuscita: " + weatherError(p) + ".";
        text = "Rete e calendario non cambiano.";
      } else if (found) {
        title = p.suggestions ? "Nessun comune trovato per \"" + p.query + "\". Forse cercavi:" : "Scegli la località";
      } else {
        kind = "err";
        title = p.postcode ? "Nessun comune trovato per \"" + p.query + "\". Scrivi il nome del comune." :
          "Nessun comune trovato. Controlla le prime lettere e riprova.";
      }
      break;
  }
  box.hidden = title === "";
  box.className = "box " + kind;
  $("place-title").textContent = title;
  $("place-text").textContent = text;
  $("choose-form").hidden = !found;
  $("search-form").hidden = !choosing;
  if (choosing) {
    renderChoices(p.results);
    $("place-again").value = p.query;
    $("place-search").textContent = p.error !== "none" ? "Riprova" : "Cerca di nuovo";
    if (!found) $("place-again").focus({ preventScroll: true });
  }
  setPlaceBusy(false);
  if (title !== "") {
    const calm = matchMedia("(prefers-reduced-motion: reduce)").matches;
    box.scrollIntoView({ behavior: calm ? "auto" : "smooth", block: "nearest" });
  }
}

function setPlaceBusy(busy) {
  for (const el of $("place-box").querySelectorAll("input, button")) el.disabled = busy;
}

async function sendPlace(path, fields) {
  setPlaceBusy(true);
  try {
    const r = await api("/api/place/" + path, { method: "POST", body: new URLSearchParams(fields) });
    lastContact = Date.now();
    if (r.status !== 202) {
      setPlaceBusy(false);
      const messages = {
        place_short: "Scrivi almeno 3 caratteri.",
        place_long: "Il testo è troppo lungo.",
        place_index: "L'elenco è cambiato: scegli di nuovo."
      };
      $("place-text").textContent = messages[r.data.error] || "";
      if (r.data.error === "place_index") shownPlace = "";
      if (messages[r.data.error] && r.data.error !== "place_index") return;
    }
  } catch (e) { /* lo stato dirà se la richiesta è arrivata */ }
  // Se la richiesta si è persa l'elenco non cambia: si riabilitano i pulsanti.
  await poll();
  setPlaceBusy(false);
}

$("choose-form").addEventListener("submit", (ev) => {
  ev.preventDefault();
  const chosen = document.querySelector("input[name=place-choice]:checked");
  if (!chosen) { $("place-text").textContent = "Scegli prima una località dall'elenco."; return; }
  sendPlace("choose", { i: chosen.value, id: String(cfg.place.id) });
});
$("search-form").addEventListener("submit", (ev) => {
  ev.preventDefault();
  sendPlace("search", { q: $("place-again").value });
});
$("place-skip").addEventListener("click", () => sendPlace("skip", {}));

async function poll() {
  clearTimeout(pollTimer);
  try {
    const r = await api("/api/state");
    noteContact(r.data);
    showSaved();
    const c = r.data.check;
    showCheck(c);
    showPlace(r.data.place);
    const phase = r.data.place.phase;
    if (c.state === "running" || phase === "searching" || phase === "testing") {
      setBusy(true);
      pollTimer = setTimeout(poll, cfg.poll_s * 1000);
      return;
    }
    if (c.state === "done" && c.closing) {
      // Esito definitivo: la cornice spegne l'hotspot tra poco. Si continua a
      // chiedere solo per aggiornare il conto alla rovescia.
      setBusy(true);
      pollTimer = setTimeout(poll, cfg.poll_s * 1000);
      return;
    }
    // Collegamento cambiato: il codice scritto nel campo non serve più.
    if (c.state === "done" && c.calendar.outcome === "saved") $("code").value = "";
    if (phase !== "none" && phase !== "save_failed") $("place").value = "";
    // Mentre si sceglie la località il resto del modulo resta bloccato, ma il
    // segnale di presenza continua a tenere acceso l'hotspot.
    setBusy(false, phase === "choosing");
  } catch (e) {
    // Durante il collegamento la cornice può cambiare canale radio e il
    // telefono si stacca per un momento: si riprova finché torna.
    if (checking) {
      setStatus("", "Collegamento in corso…", [
        "La pagina ha perso il contatto con la cornice, riprovo… Se non riprende, ricollega il telefono " +
        "alla rete Almanacco oppure leggi l'esito sul display."]);
      pollTimer = setTimeout(poll, cfg.poll_s * 1000);
    }
  }
}

async function startConnect(body) {
  setBusy(true);
  setStatus("", "Collegamento in corso…", []);
  try {
    const r = await api("/api/connect", { method: "POST", body: body });
    lastContact = Date.now();
    if (r.status !== 202) {
      setBusy(false);
      const messages = {
        ssid_empty: "Scrivi il nome della rete o sceglila dall'elenco.",
        ssid_long: "Il nome della rete è troppo lungo (al massimo 32 byte).",
        pass_length: "La password deve avere da 8 a 63 caratteri, oppure essere vuota per le reti aperte.",
        code_no_key: "Manca la chiave. Copia tutto il codice stampato da configura.",
        code_dev: "Questo è l'indirizzo di prova. Serve quello che finisce con /exec.",
        code_invalid: "Codice non valido. Copialo di nuovo dal registro di Google.",
        code_and_remove: "Hai scritto un codice nuovo e anche chiesto di rimuovere il collegamento: scegli una delle due cose.",
        place_short: "Per la località scrivi almeno 3 caratteri, oppure lascia vuoto.",
        place_long: "Il nome della località è troppo lungo.",
        place_and_remove: "Hai scritto una località nuova e anche chiesto di rimuovere quella salvata: scegli una delle due cose.",
        no_saved: "Non c'è nessuna rete salvata.",
        busy: "La cornice sta già provando un collegamento: attendi l'esito."
      };
      setStatus("err", messages[r.data.error] || "Richiesta non valida.", []);
      return;
    }
  } catch (e) {
    // La risposta può perdersi se la radio cambia canale proprio ora: lo
    // stato dirà se la prova è partita.
  }
  pollTimer = setTimeout(poll, cfg.poll_s * 1000);
}

// Aggiunge i dati di calendario e località, se ci sono. Il controllo lo fa la
// cornice, prima di provare la rete.
function withOptions(fields) {
  const code = $("code").value.trim();
  if (code.length > 0) fields.cal_code = code;
  if ($("unlink").checked) fields.cal_remove = "1";
  const place = $("place").value.trim();
  if (place.length > 0) fields.place = place;
  if ($("unplace").checked) fields.place_remove = "1";
  return new URLSearchParams(fields);
}

$("form").addEventListener("submit", (ev) => {
  ev.preventDefault();
  if (locked) return;
  const ssid = $("ssid").value;
  const pass = $("pass").value;
  const bytes = (s) => new TextEncoder().encode(s).length;
  // Nome vuoto con una rete già salvata: si usa quella (per esempio per
  // cambiare solo il codice del calendario o la località).
  if (ssid.length === 0 && pass.length === 0 && cfg.saved !== null) {
    startConnect(withOptions({ saved: "1" }));
    return;
  }
  if (ssid.length === 0) { setStatus("err", "Scrivi il nome della rete o sceglila dall'elenco.", []); return; }
  if (bytes(ssid) > 32) { setStatus("err", "Il nome della rete è troppo lungo (al massimo 32 byte).", []); return; }
  if (pass.length > 0 && (bytes(pass) < 8 || bytes(pass) > 63)) {
    setStatus("err", "La password deve avere da 8 a 63 caratteri, oppure essere vuota per le reti aperte.", []);
    return;
  }
  startConnect(withOptions({ ssid: ssid, pass: pass }));
});

$("keep").addEventListener("click", () => {
  if (!locked) startConnect(withOptions({ saved: "1" }));
});
$("rescan").addEventListener("click", () => loadScan(true));
$("show").addEventListener("change", () => { $("pass").type = $("show").checked ? "text" : "password"; });
$("ssid").addEventListener("input", () => {
  for (const b of document.querySelectorAll("#nets button")) {
    b.setAttribute("aria-pressed", b.querySelector(".net-name").textContent === $("ssid").value ? "true" : "false");
  }
});

// Segnale di presenza: finché la pagina è aperta l'hotspot resta acceso
// (fino al tetto massimo), così chi sta scrivendo la password non viene
// interrotto.
async function heartbeat() {
  if (!checking) {
    try {
      const r = await api("/api/state");
      noteContact(r.data);
      showSaved();
      showPlace(r.data.place);
    } catch (e) { /* si riprova al prossimo giro */ }
  }
  setTimeout(heartbeat, (cfg ? cfg.heartbeat_s : 20) * 1000);
}

async function start() {
  try {
    const r = await api("/api/state");
    noteContact(r.data);
  } catch (e) {
    setStatus("err", "La cornice non risponde.", ["Controlla di essere collegato alla rete Almanacco e ricarica la pagina."]);
    return;
  }
  showSaved();
  showCheck(cfg.check);
  showPlace(cfg.place);
  if (cfg.check.state !== "idle") {
    setBusy(true);
    poll();
  }
  loadScan(false);
  setInterval(updateCountdown, 1000);
  updateCountdown();
  setTimeout(heartbeat, cfg.heartbeat_s * 1000);
}

start();
</script>
</body>
</html>
)rawliteral";

}  // namespace portal_page
