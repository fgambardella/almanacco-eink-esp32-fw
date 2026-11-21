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
//   salvata la pagina chiede alla cornice di usarla ("saved=1").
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
body { margin:0; padding:16px; font:17px/1.45 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
  color:var(--fg); background:var(--bg); }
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
</style>
</head>
<body>
<main>
<h1>Configura Almanacco</h1>

<section id="saved" class="box" hidden>
  <p>Rete salvata: <strong id="saved-name"></strong></p>
  <p class="muted">Puoi lasciarla così, oppure sceglierne un'altra qui sotto.</p>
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
  <p><button type="submit" id="save">Salva e collega</button></p>
</form>

<div id="status" class="box" role="status" aria-live="polite"></div>

<footer>
  <p id="countdown" class="muted"></p>
</footer>
</main>

<script>
"use strict";
const $ = (id) => document.getElementById(id);
const STEP_NAMES = { 1: "associazione alla rete", 2: "indirizzo IP", 3: "DNS", 4: "connessione sicura (HTTPS)" };

let cfg = null;            // ultimo /api/state ricevuto
let lastContact = 0;       // istante dell'ultima risposta della cornice (orologio del browser)
let stateAt = 0;           // istante in cui è arrivato cfg
let capLeftAtState = 0;    // secondi al tetto massimo, al momento di stateAt
let closeAtState = -1;     // secondi allo spegnimento dopo l'esito, -1 se non previsto
let checking = false;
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
}

function setBusy(busy) {
  checking = busy;
  for (const id of ["ssid", "pass", "save", "keep", "rescan"]) $(id).disabled = busy;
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
    b.disabled = checking;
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
  parts.push("totale " + c.total_ms + " ms");
  return "Tempi: " + parts.join(", ") + ".";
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
    case "none":
      setStatus("ok", "Fatto! Rete salvata e internet funziona.", ["Rete: " + ssid + ".", times(c)]);
      break;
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
        "non è stato risolto (DNS): controlla che il router sia collegato a internet.", times(c)]);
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

async function poll() {
  clearTimeout(pollTimer);
  try {
    const r = await api("/api/state");
    noteContact(r.data);
    showSaved();
    const c = r.data.check;
    showCheck(c);
    if (c.state === "running") {
      pollTimer = setTimeout(poll, cfg.poll_s * 1000);
      return;
    }
    if (c.state === "done" && c.saved) {
      // Esito definitivo: la cornice spegne l'hotspot tra poco. Si continua a
      // chiedere solo per aggiornare il conto alla rovescia.
      setBusy(true);
      pollTimer = setTimeout(poll, cfg.poll_s * 1000);
      return;
    }
    setBusy(false);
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

$("form").addEventListener("submit", (ev) => {
  ev.preventDefault();
  if (checking) return;
  const ssid = $("ssid").value;
  const pass = $("pass").value;
  const bytes = (s) => new TextEncoder().encode(s).length;
  if (ssid.length === 0) { setStatus("err", "Scrivi il nome della rete o sceglila dall'elenco.", []); return; }
  if (bytes(ssid) > 32) { setStatus("err", "Il nome della rete è troppo lungo (al massimo 32 byte).", []); return; }
  if (pass.length > 0 && (bytes(pass) < 8 || bytes(pass) > 63)) {
    setStatus("err", "La password deve avere da 8 a 63 caratteri, oppure essere vuota per le reti aperte.", []);
    return;
  }
  startConnect(new URLSearchParams({ ssid: ssid, pass: pass }));
});

$("keep").addEventListener("click", () => {
  if (!checking) startConnect(new URLSearchParams({ saved: "1" }));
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
  if (cfg.check.state === "running" || (cfg.check.state === "done" && cfg.check.saved)) {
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
