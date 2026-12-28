// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Flavio Gambardella

// Almanacco, script Google v0.5.0 "Meteo del giorno".
//
// Restituisce gli eventi di un giorno, da uno o più calendari, a chi conosce
// la chiave. Si pubblica come app web nel proprio account Google e la
// cornice lo interroga a ogni aggiornamento. Istruzioni: README.md nella
// stessa cartella.
//
// Funzioni da eseguire a mano dall'editor: configura, nuovaChiave,
// provaOggi, verifica. Quelle il cui nome finisce con "_" sono private: non
// compaiono nel menu dell'editor e nessuno può chiamarle da fuori.
//
// Questo file non contiene segreti: chiave, indirizzo pubblicato e calendari
// stanno nelle proprietà dello script.

const FUSO = 'Europe/Rome';
const VERSIONE_FORMATO = 1;
const MAX_EVENTI = 20;
const MAX_CARATTERI_TITOLO = 80;
const TITOLO_VUOTO = '(senza titolo)';

// --- App web -----------------------------------------------------------------

/** Richiesta della cornice. La chiave sta nel corpo: un indirizzo finisce nei registri. */
function doPost(e) {
  return rispondi_(gestisciRichiesta_(e, PropertiesService.getScriptProperties().getProperties(), eventiDaCalendari_));
}

/** Aprendo l'indirizzo dal browser si vede l'errore "metodo": l'app è pubblicata. */
function doGet() {
  return rispondi_(errore_('metodo'));
}

function rispondi_(risposta) {
  return ContentService.createTextOutput(JSON.stringify(risposta)).setMimeType(ContentService.MimeType.JSON);
}

function errore_(codice) {
  return { v: VERSIONE_FORMATO, ok: false, errore: codice };
}

/**
 * Dalla richiesta alla risposta. Proprietà e lettura dei calendari arrivano
 * come parametri, così verifica() può usare dati finti.
 */
function gestisciRichiesta_(e, proprieta, leggiEventi) {
  try {
    let richiesta;
    try {
      richiesta = JSON.parse(e.postData.contents);
    } catch (ignorato) {
      return errore_('richiesta');
    }
    if (richiesta === null || typeof richiesta !== 'object' || richiesta.v !== VERSIONE_FORMATO) {
      return errore_('richiesta');
    }
    // La chiave si controlla prima di tutto il resto: chi non la conosce non
    // deve ricavare nulla, nemmeno se una data è valida o se la chiave
    // esiste già. Per questo i tre casi hanno lo stesso codice.
    const chiave = proprieta.CHIAVE;
    if (!chiaveValida_(chiave) || richiesta.chiave !== chiave) {
      return errore_('chiave');
    }
    let data = richiesta.data;
    if (data === undefined) {
      data = oggi_();
    } else if (!dataValida_(data)) {
      return errore_('data');
    }
    return componiRisposta_(data, leggiEventi(data, elencoCalendari_(proprieta.CALENDARI)));
  } catch (err) {
    // Il dettaglio resta nel registro di Google; alla cornice arriva solo il
    // codice. Mai scrivere qui la richiesta: contiene la chiave.
    console.error('Errore interno: ' + (err && err.stack ? err.stack : err));
    return errore_('interno');
  }
}

// --- Funzioni da eseguire a mano ------------------------------------------------

/** Genera la chiave se manca, elenca i calendari e stampa il codice unico per la cornice. */
function configura() {
  const proprieta = PropertiesService.getScriptProperties();
  if (!proprieta.getProperty('CHIAVE')) {
    proprieta.setProperty('CHIAVE', generaChiave_());
    console.log('Chiave generata e salvata.');
  } else {
    console.log('La chiave esiste già e non è stata cambiata.');
  }
  if (typeof Calendar === 'undefined') {
    console.warn('ATTENZIONE: il servizio Calendar avanzato non è attivo e gli eventi non si possono leggere. ' +
      'Incolla di nuovo appsscript.json, salva ed esegui ancora configura.');
  }
  elencaCalendari_(proprieta.getProperty('CALENDARI'));
  stampaCodice_(proprieta);
}

/** Sostituisce la chiave: il codice precedente smette subito di funzionare. */
function nuovaChiave() {
  const proprieta = PropertiesService.getScriptProperties();
  proprieta.setProperty('CHIAVE', generaChiave_());
  console.log('Chiave sostituita. Il codice precedente NON vale più: la cornice non riceverà eventi ' +
    'finché non inserisci nella sua pagina il codice nuovo.');
  stampaCodice_(proprieta);
}

/** Stampa la risposta che la cornice riceverebbe per oggi, senza passare dalla rete. */
function provaOggi() {
  const proprieta = PropertiesService.getScriptProperties();
  const data = oggi_();
  const risposta = componiRisposta_(data, eventiDaCalendari_(data, elencoCalendari_(proprieta.getProperty('CALENDARI'))));
  console.log(JSON.stringify(risposta, null, 2));
}

function elencaCalendari_(testoCalendari) {
  const attivi = elencoCalendari_(testoCalendari);
  const calendari = CalendarApp.getAllCalendars();
  const idPrincipale = CalendarApp.getDefaultCalendar().getId();
  const righe = calendari.map((c) => {
    const id = c.getId();
    // CALENDARI vuota significa "solo il calendario principale".
    const attivo = attivi.length > 0 ? attivi.includes(id) : id === idPrincipale;
    return (attivo ? '[attivo] ' : '[ - ]    ') + c.getName() + '\n           ' + id;
  });
  console.log('Calendari del tuo account:\n' + righe.join('\n'));
  if (attivi.length === 0) {
    console.log('La proprietà CALENDARI è vuota: si usa solo il calendario principale.');
  }
  const presenti = calendari.map((c) => c.getId());
  attivi.filter((id) => !presenti.includes(id)).forEach((id) => {
    console.warn('ATTENZIONE: in CALENDARI c\'è un identificativo che non corrisponde a nessun calendario: ' + id);
  });
}

function stampaCodice_(proprieta) {
  // Dall'editor Google può restituire l'indirizzo di sviluppo (/dev), che
  // risponde solo al proprietario, oppure nulla: in questi casi un codice
  // sbagliato farebbe più danni di nessun codice.
  const manuale = (proprieta.getProperty('URL_APP') || '').trim();
  const url = manuale || ScriptApp.getService().getUrl() || '';
  if (!url.endsWith('/exec')) {
    console.warn((manuale
      ? 'La proprietà URL_APP non finisce con /exec.'
      : 'Google non ha fornito l\'indirizzo pubblicato dell\'app web.') +
      ' Nessun codice stampato. Che cosa fare:\n' +
      '1. se non l\'hai ancora fatto, pubblica lo script come app web;\n' +
      '2. apri Esegui il deployment > Gestisci deployment e copia l\'URL dell\'app web, che finisce con /exec;\n' +
      '3. in Impostazioni progetto > Proprietà script crea o correggi la proprietà URL_APP con quell\'URL;\n' +
      '4. esegui di nuovo configura.');
    return;
  }
  console.log('Codice unico da incollare nella pagina della cornice. Trattalo come una password: ' +
    'chi lo possiede legge i tuoi eventi.\n\n' + url + '#' + proprieta.getProperty('CHIAVE') + '\n');
}

// --- Chiave ----------------------------------------------------------------------

/**
 * 32 cifre esadecimali. Math.random non è adatto ai segreti perché è
 * prevedibile; getUuid() usa il generatore sicuro di Java. Due UUID contengono
 * 244 bit casuali, ma in posizioni fisse: SHA-256 li distribuisce su tutte le
 * cifre.
 */
function generaChiave_() {
  const byte = Utilities.computeDigest(Utilities.DigestAlgorithm.SHA_256, Utilities.getUuid() + Utilities.getUuid(),
    Utilities.Charset.UTF_8);
  // I byte di Google vanno da -128 a 127.
  return byte.map((b) => (b & 0xff).toString(16).padStart(2, '0')).join('').slice(0, 32);
}

function chiaveValida_(chiave) {
  return typeof chiave === 'string' && /^[0-9a-f]{32}$/.test(chiave);
}

// --- Date ------------------------------------------------------------------------

function oggi_() {
  return Utilities.formatDate(new Date(), FUSO, 'yyyy-MM-dd');
}

/** true per una data esistente nel formato AAAA-MM-GG. */
function dataValida_(data) {
  if (typeof data !== 'string' || !/^\d{4}-\d{2}-\d{2}$/.test(data)) {
    return false;
  }
  // JavaScript accetta il 30 febbraio e lo trasforma in 2 marzo: se la data
  // riscritta è diversa, quella di partenza non esisteva.
  const d = new Date(data + 'T00:00:00Z');
  return !isNaN(d.getTime()) && d.toISOString().slice(0, 10) === data;
}

/** Data AAAA-MM-GG spostata di un numero di giorni. Conta sul calendario, in UTC, dove non ci sono cambi d'ora. */
function spostaData_(data, giorni) {
  const d = new Date(data + 'T00:00:00Z');
  d.setUTCDate(d.getUTCDate() + giorni);
  return d.toISOString().slice(0, 10);
}

/** Istante della mezzanotte italiana con cui comincia la data. */
function mezzanotte_(data) {
  return Utilities.parseDate(data + ' 00:00', FUSO, 'yyyy-MM-dd HH:mm');
}

/**
 * Inizio e fine del giorno. La fine è la mezzanotte della data successiva, non
 * "inizio + 24 ore": nei giorni del cambio d'ora il giorno dura 23 o 25 ore.
 */
function confiniGiorno_(data) {
  return { inizio: mezzanotte_(data), fine: mezzanotte_(spostaData_(data, 1)) };
}

// --- Lettura dei calendari ---------------------------------------------------------

function elencoCalendari_(testo) {
  const id = (testo || '').split(',').map((s) => s.trim()).filter((s) => s !== '');
  return [...new Set(id)];
}

/**
 * Eventi grezzi intorno alla data, dal servizio Calendar avanzato: una sola
 * chiamata per calendario li restituisce già completi. CalendarApp ne fa molte
 * di più, e la cornice aspetta con la radio accesa: nella misura del 28/12/2026
 * impiegava 3,6 s contro 0,7. Il servizio si attiva in appsscript.json.
 */
function eventiDaCalendari_(data, id) {
  return leggiEventi_(data, id, (idCalendario, opzioni) => Calendar.Events.list(idCalendario, opzioni), indirizzoProprietario_);
}

/**
 * Indirizzo di chi esegue lo script: di norma è l'identificativo del suo
 * calendario principale. Session.getEffectiveUser() vorrebbe un'autorizzazione
 * in più.
 */
function indirizzoProprietario_() {
  return Calendar.Calendars.get('primary', { fields: 'id' }).id;
}

/** Le due chiamate a Google arrivano come parametri, così verifica() può usare risposte finte. */
function leggiEventi_(data, id, elenca, chiediIndirizzo) {
  const opzioni = {
    // Si legge un giorno in più per parte, poi decide componiRisposta_: gli
    // eventi di tutto il giorno di un calendario con un altro fuso hanno
    // confini diversi dai nostri.
    timeMin: mezzanotte_(spostaData_(data, -1)).toISOString(),
    timeMax: mezzanotte_(spostaData_(data, 2)).toISOString(),
    // Le ricorrenze arrivano già divise in singoli eventi.
    singleEvents: true,
    maxResults: 250,
    // Solo ciò che serve: descrizione e luogo non si chiedono nemmeno. Gli
    // indirizzi dei partecipanti servono a riconoscere il proprietario e non
    // escono dallo script.
    fields: 'nextPageToken,items(id,iCalUID,summary,start(date,dateTime),end(date,dateTime),' +
      'attendees(email,self,responseStatus))',
  };
  // L'indirizzo costa una chiamata in più (circa 0,2 s): si chiede solo quando
  // serve davvero, e una volta sola.
  let mio = null;
  const indirizzo = () => {
    if (mio === null) {
      mio = chiediIndirizzo().toLowerCase();
    }
    return mio;
  };
  const eventi = [];
  let letti = 0;
  let ignorati = 0;
  // null = calendario principale.
  (id.length > 0 ? id : [null]).forEach((idCalendario) => {
    try {
      const suoi = [];
      let pagina;
      // Una pagina può essere corta o vuota anche se ce ne sono altre: fa fede
      // solo nextPageToken.
      do {
        const risposta = elenca(idCalendario || 'primary', pagina ? Object.assign({ pageToken: pagina }, opzioni) : opzioni);
        suoi.push(...(risposta.items || []).map((ev) => estraiEvento_(ev, idCalendario, indirizzo)));
        pagina = risposta.nextPageToken;
      } while (pagina);
      eventi.push(...suoi);
      ++letti;
    } catch (err) {
      ++ignorati;
      console.error('Calendario non letto (' + (idCalendario || 'principale') + '): ' + err);
    }
  });
  if (letti === 0) {
    throw new Error('nessun calendario leggibile');
  }
  return { eventi: eventi, ignorati: ignorati };
}

/** Dall'evento di Google al formato usato dalle regole. */
function estraiEvento_(ev, idCalendario, indirizzo) {
  const estratto = {
    // iCalUID è uguale per tutte le ripetizioni e per le copie dell'evento in
    // calendari diversi; "id" invece cambia a ogni ripetizione.
    id: ev.iCalUID || ev.id,
    titolo: ev.summary,
    tuttoIlGiorno: Boolean(ev.start.date),
    rifiutato: rifiutatoDalProprietario_(ev.attendees || [], idCalendario, indirizzo),
  };
  if (estratto.tuttoIlGiorno) {
    // Sono già date AAAA-MM-GG, senza fuso.
    estratto.dal = ev.start.date;
    estratto.al = ev.end.date;  // esclusa
  } else {
    // L'orario comprende la differenza da UTC: l'istante è esatto anche se il
    // calendario ha un altro fuso.
    estratto.inizio = new Date(ev.start.dateTime);
    estratto.fine = new Date(ev.end.dateTime);
  }
  return estratto;
}

/**
 * true se ha rifiutato chi esegue lo script. "self" da solo non basta: indica il
 * titolare del calendario, che in un calendario condiviso è un'altra persona.
 */
function rifiutatoDalProprietario_(partecipanti, idCalendario, indirizzo) {
  return partecipanti.filter((p) => p.responseStatus === 'declined').some((p) =>
    (p.email || '').toLowerCase() === indirizzo() ||
    // Nel calendario principale "self" è il proprietario anche quando l'invito è
    // arrivato a un altro suo indirizzo.
    (p.self === true && (idCalendario === null || idCalendario.toLowerCase() === indirizzo())));
}

// --- Regole sugli eventi --------------------------------------------------------------

/** Applica le regole del §3.5 della specifica agli eventi grezzi di { eventi, ignorati }. */
function componiRisposta_(data, letti) {
  const giorno = confiniGiorno_(data);
  const visti = new Set();
  const scelti = [];
  letti.eventi.forEach((ev) => {
    if (ev.rifiutato || !nelGiorno_(ev, data, giorno)) {
      return;
    }
    // Tutte le ripetizioni di un evento hanno lo stesso identificativo:
    // l'inizio distingue due ripetizioni nello stesso giorno.
    const impronta = ev.id + '|' + (ev.tuttoIlGiorno ? ev.dal : ev.inizio.getTime());
    if (visti.has(impronta)) {
      return;
    }
    visti.add(impronta);
    scelti.push(prepara_(ev, giorno));
  });
  scelti.sort(confronta_);
  return {
    v: VERSIONE_FORMATO,
    ok: true,
    data: data,
    totale: scelti.length,
    ignorati: letti.ignorati,
    eventi: scelti.slice(0, MAX_EVENTI).map((s) => s.uscita),
  };
}

function nelGiorno_(ev, data, giorno) {
  if (ev.tuttoIlGiorno) {
    // Le date AAAA-MM-GG si confrontano bene anche come testo.
    return ev.dal <= data && data < ev.al;
  }
  const inizio = ev.inizio.getTime();
  const fine = ev.fine.getTime();
  const da = giorno.inizio.getTime();
  const a = giorno.fine.getTime();
  if (inizio === fine) {
    return inizio >= da && inizio < a;
  }
  // Un evento che finisce esattamente a mezzanotte appartiene al giorno prima.
  return inizio < a && fine > da;
}

/** Evento pronto per l'uscita, con gli istanti veri per l'ordinamento. */
function prepara_(ev, giorno) {
  const uscita = { t: titolo_(ev.titolo), g: ev.tuttoIlGiorno, i: null, f: null };
  let gruppo = 0;
  if (!ev.tuttoIlGiorno) {
    const primaDelGiorno = ev.inizio < giorno.inizio;
    gruppo = primaDelGiorno ? 1 : 2;
    if (!primaDelGiorno) {
      uscita.i = Utilities.formatDate(ev.inizio, FUSO, 'HH:mm');
    }
    if (ev.fine.getTime() === giorno.fine.getTime()) {
      uscita.f = '24:00';
    } else if (ev.fine < giorno.fine) {
      uscita.f = Utilities.formatDate(ev.fine, FUSO, 'HH:mm');
    }
  }
  return {
    gruppo: gruppo,
    // Dentro i primi due gruppi l'inizio non si vede, quindi non ordina.
    inizio: gruppo === 2 ? ev.inizio.getTime() : 0,
    fine: gruppo === 0 ? 0 : ev.fine.getTime(),
    uscita: uscita,
  };
}

function confronta_(a, b) {
  return a.gruppo - b.gruppo || a.inizio - b.inizio || a.fine - b.fine || a.uscita.t.localeCompare(b.uscita.t, 'it');
}

function titolo_(testo) {
  const pulito = (testo || '')
    // Metà isolate di un'emoji: non si possono scrivere in UTF-8.
    .replace(/\p{Surrogate}/gu, '\uFFFD')
    // A capo e caratteri di controllo, anche quelli Unicode di riga e paragrafo.
    .replace(/[\p{Cc}\u2028\u2029]+/gu, ' ')
    // NFC: "o" + accento diventa "ò", un solo carattere.
    .normalize('NFC')
    .trim();
  if (pulito === '') {
    return TITOLO_VUOTO;
  }
  // Array.from separa per caratteri Unicode: slice() sul testo potrebbe
  // tagliare a metà un'emoji.
  const caratteri = Array.from(pulito);
  return caratteri.length <= MAX_CARATTERI_TITOLO
    ? pulito
    : caratteri.slice(0, MAX_CARATTERI_TITOLO - 1).join('') + '…';
}

// --- Verifiche automatiche ---------------------------------------------------------------

/** Prova le regole con eventi finti: non legge i calendari e non cambia nulla. */
function verifica() {
  let ok = 0;
  let errori = 0;
  const controlla = (nome, ottenuto, atteso) => {
    const a = JSON.stringify(ottenuto);
    const b = JSON.stringify(atteso);
    if (a === b) {
      ++ok;
      console.log(nome + ': ' + a + ': OK');
    } else {
      ++errori;
      console.error(nome + ': ' + a + ', atteso ' + b + ': ERRORE');
    }
  };

  // Eventi finti. Gli istanti sono in ora italiana: "2026-12-28 15:30".
  let contatore = 0;
  const istante = (testo) => Utilities.parseDate(testo, FUSO, 'yyyy-MM-dd HH:mm');
  const conOrario = (titolo, inizio, fine, altro) => Object.assign({
    id: 'finto-' + (++contatore), titolo: titolo, tuttoIlGiorno: false,
    inizio: istante(inizio), fine: istante(fine), rifiutato: false,
  }, altro);
  const interoGiorno = (titolo, dal, al, altro) => Object.assign({
    id: 'finto-' + (++contatore), titolo: titolo, tuttoIlGiorno: true,
    inizio: mezzanotte_(dal), fine: mezzanotte_(al), dal: dal, al: al, rifiutato: false,
  }, altro);
  const giorno = (data, eventi) => componiRisposta_(data, { eventi: eventi, ignorati: 0 });
  const orari = (r) => r.eventi.map((e) => [e.i, e.f]);
  const titoli = (r) => r.eventi.map((e) => e.t);

  // Durata del giorno.
  [['2026-12-28', 24], ['2027-03-28', 23], ['2027-10-31', 25]].forEach(([data, ore]) => {
    const c = confiniGiorno_(data);
    controlla('Durata del ' + data + ' in ore', (c.fine - c.inizio) / 3600000, ore);
  });

  // Confini.
  const notte = [conOrario('Notte', '2026-12-28 22:00', '2026-12-29 02:00')];
  controlla('A cavallo della mezzanotte, primo giorno', orari(giorno('2026-12-28', notte)), [['22:00', null]]);
  controlla('A cavallo della mezzanotte, secondo giorno', orari(giorno('2026-12-29', notte)), [[null, '02:00']]);
  const finoAMezzanotte = [conOrario('Cena', '2026-12-28 20:00', '2026-12-29 00:00')];
  controlla('Finisce alle 00:00 del giorno', orari(giorno('2026-12-29', finoAMezzanotte)), []);
  controlla('Finisce alla mezzanotte successiva', orari(giorno('2026-12-28', finoAMezzanotte)), [['20:00', '24:00']]);
  controlla('Copre tutta la giornata', orari(giorno('2026-12-28',
    [conOrario('Viaggio', '2026-12-27 10:00', '2026-12-29 10:00')])), [[null, null]]);
  const istantanei = [conOrario('A', '2026-12-28 00:00', '2026-12-28 00:00'), conOrario('B', '2026-12-29 00:00', '2026-12-29 00:00')];
  controlla('Durata zero a mezzanotte', titoli(giorno('2026-12-28', istantanei)), ['A']);
  const tre = [interoGiorno('Fiera', '2026-12-28', '2026-12-31')];
  controlla('Tutto il giorno, tre giorni',
    ['2026-12-27', '2026-12-28', '2026-12-29', '2026-12-30', '2026-12-31'].map((d) => giorno(d, tre).totale), [0, 1, 1, 1, 0]);
  controlla('Tutto il giorno, senza orari', giorno('2026-12-28', tre).eventi, [{ t: 'Fiera', g: true, i: null, f: null }]);
  controlla('Tutto il giorno, cambio d\'ora', ['2027-03-27', '2027-03-28', '2027-03-29'].map(
    (d) => giorno(d, [interoGiorno('Festa', '2027-03-28', '2027-03-29')]).totale), [0, 1, 0]);

  // Selezione e ordine.
  controlla('Invito rifiutato', titoli(giorno('2026-12-28', [
    conOrario('Sì', '2026-12-28 09:00', '2026-12-28 10:00'),
    conOrario('No', '2026-12-28 09:00', '2026-12-28 10:00', { rifiutato: true })])), ['Sì']);
  controlla('Duplicato', giorno('2026-12-28', [
    conOrario('Doppio', '2026-12-28 09:00', '2026-12-28 10:00', { id: 'x' }),
    conOrario('Doppio', '2026-12-28 09:00', '2026-12-28 10:00', { id: 'x' })]).totale, 1);
  controlla('Due ripetizioni nello stesso giorno', giorno('2026-12-28', [
    conOrario('Medicina', '2026-12-28 09:00', '2026-12-28 09:15', { id: 'y' }),
    conOrario('Medicina', '2026-12-28 21:00', '2026-12-28 21:15', { id: 'y' })]).totale, 2);
  controlla('Ordine', titoli(giorno('2026-12-28', [
    conOrario('6 sera', '2026-12-28 20:00', '2026-12-28 21:00'),
    conOrario('5 zeta', '2026-12-28 09:00', '2026-12-28 11:00'),
    conOrario('4 alfa', '2026-12-28 09:00', '2026-12-28 11:00'),
    conOrario('3 breve', '2026-12-28 09:00', '2026-12-28 10:00'),
    conOrario('2 da ieri', '2026-12-27 23:00', '2026-12-28 12:00'),
    interoGiorno('1 festa', '2026-12-28', '2026-12-29')])),
  ['1 festa', '2 da ieri', '3 breve', '4 alfa', '5 zeta', '6 sera']);
  const molti = [];
  for (let n = 0; n < 23; ++n) {
    molti.push(conOrario('Evento ' + n, '2026-12-28 09:' + String(59 - n), '2026-12-28 11:00'));
  }
  const tagliata = giorno('2026-12-28', molti);
  controlla('Taglio dopo l\'ordinamento', [tagliata.totale, tagliata.eventi.length, tagliata.eventi[0].i, tagliata.eventi[19].i],
    [23, 20, '09:37', '09:56']);

  // Lettura, con risposte finte nel formato di Google. Ogni calendario è un
  // elenco di pagine; un calendario assente dà errore, come quello vero.
  const evento = (uid, inizio, fine, partecipanti) => ({
    id: uid + '_' + inizio, iCalUID: uid, summary: uid,
    start: { dateTime: inizio }, end: { dateTime: fine }, attendees: partecipanti,
  });
  const alle = (uid, ora, partecipanti) => evento(uid, '2026-12-28T' + ora + ':00+01:00', '2026-12-28T' + ora + ':30+01:00', partecipanti);
  const invitato = (email, risposta, self) => Object.assign({ email: email, responseStatus: risposta }, self ? { self: true } : {});
  let indirizziChiesti = 0;
  const leggi = (calendari, id) => componiRisposta_('2026-12-28', leggiEventi_('2026-12-28', id || Object.keys(calendari),
    (idCalendario, opzioni) => {
      if (!calendari[idCalendario]) {
        throw new Error('calendario finto assente, errore previsto');
      }
      const n = Number(opzioni.pageToken || 0);
      const pagina = { items: calendari[idCalendario][n] };
      return n + 1 < calendari[idCalendario].length ? Object.assign(pagina, { nextPageToken: String(n + 1) }) : pagina;
    },
    () => { ++indirizziChiesti; return 'Io@x.it'; }));
  controlla('Lettura: duplicato tra due calendari', titoli(leggi({ a: [[alle('cena', '20')]], b: [[alle('cena', '20')]] })), ['cena']);
  controlla('Lettura: due ripetizioni nel giorno', leggi({ a: [[alle('medicina', '09'), alle('medicina', '21')]] }).totale, 2);
  controlla('Lettura: pagine successive, la prima vuota', titoli(leggi({ a: [undefined, [alle('uno', '09')], [alle('due', '10')]] })),
    ['uno', 'due']);
  controlla('Lettura: tutto il giorno e altro fuso', leggi({ a: [[
    { iCalUID: 'festa', summary: 'festa', start: { date: '2026-12-28' }, end: { date: '2026-12-29' } },
    evento('volo', '2026-12-28T08:00:00-05:00', '2026-12-28T10:00:00-05:00')]] }).eventi,
  [{ t: 'festa', g: true, i: null, f: null }, { t: 'volo', g: false, i: '14:00', f: '16:00' }]);
  controlla('Lettura: un calendario illeggibile', leggi({ a: [[alle('uno', '09')]] }, ['a', 'manca']).ignorati, 1);
  controlla('Lettura: invito accettato, forse, senza risposta', leggi({ 'io@x.it': [[
    alle('uno', '09', [invitato('io@x.it', 'accepted', true)]), alle('due', '10', [invitato('io@x.it', 'tentative', true)]),
    alle('tre', '11', [invitato('io@x.it', 'needsAction', true)])]] }).totale, 3);
  controlla('Lettura: indirizzo mai chiesto senza rifiuti', indirizziChiesti, 0);
  controlla('Lettura: rifiutato da me', [
    leggi({ 'io@x.it': [[alle('uno', '09', [invitato('io@x.it', 'declined', true)])]] }).totale,
    leggi({ primary: [[alle('uno', '09', [invitato('alias@x.it', 'declined', true)])]] }, []).totale,
    leggi({ 'anna@x.it': [[alle('uno', '09', [invitato('anna@x.it', 'accepted', true), invitato('IO@x.it', 'declined')])]] }).totale,
  ], [0, 0, 0]);
  controlla('Lettura: rifiutato da altri', [
    leggi({ 'anna@x.it': [[alle('uno', '09', [invitato('anna@x.it', 'declined', true)])]] }).totale,
    leggi({ 'io@x.it': [[alle('uno', '09', [invitato('io@x.it', 'accepted', true), invitato('leo@x.it', 'declined')])]] }).totale,
  ], [1, 1]);

  // Titoli.
  controlla('Accento scomposto', titolo_('Niccolo\u0300'), 'Niccol\u00f2');
  controlla('A capo', titolo_('Prima\r\nseconda\triga'), 'Prima seconda riga');
  controlla('Emoji', titolo_('🎂 Torta'), '🎂 Torta');
  controlla('Vuoto', [titolo_(''), titolo_(' \n '), titolo_(null)], [TITOLO_VUOTO, TITOLO_VUOTO, TITOLO_VUOTO]);
  controlla('100 caratteri', titolo_('è'.repeat(100)), 'è'.repeat(79) + '…');
  controlla('100 emoji', Array.from(titolo_('🎂'.repeat(100))).length, 80);
  controlla('80 caratteri', titolo_('a'.repeat(80)), 'a'.repeat(80));
  controlla('Emoji spezzata', titolo_('a\ud83d'), 'a\ufffd');

  // Richieste. La lettura dei calendari è finta e conta le chiamate.
  const chiave = '0123456789abcdef0123456789abcdef';
  let letture = 0;
  const lettore = () => { ++letture; return { eventi: [], ignorati: 0 }; };
  const chiedi = (corpo, proprieta) => gestisciRichiesta_(
    corpo === null ? {} : { postData: { contents: typeof corpo === 'string' ? corpo : JSON.stringify(corpo) } },
    proprieta || { CHIAVE: chiave }, lettore);
  controlla('Chiave mancante', chiedi({ v: 1 }), errore_('chiave'));
  controlla('Chiave errata', chiedi({ v: 1, chiave: 'f'.repeat(32) }), errore_('chiave'));
  controlla('Chiave non generata', chiedi({ v: 1, chiave: '' }, {}), errore_('chiave'));
  controlla('Chiave non generata né inviata', chiedi({ v: 1 }, {}), errore_('chiave'));
  controlla('Chiave errata e data inesistente', chiedi({ v: 1, chiave: 'x', data: '2026-02-30' }), errore_('chiave'));
  controlla('Data inesistente', chiedi({ v: 1, chiave: chiave, data: '2026-02-30' }), errore_('data'));
  controlla('Data di un altro formato', chiedi({ v: 1, chiave: chiave, data: '28/12/2026' }), errore_('data'));
  controlla('Corpo assente', chiedi(null), errore_('richiesta'));
  controlla('JSON non valido', chiedi('{"v":1'), errore_('richiesta'));
  controlla('Versione sconosciuta', chiedi({ v: 2, chiave: chiave }), errore_('richiesta'));
  controlla('Calendari mai letti finora', letture, 0);
  controlla('Richiesta valida', chiedi({ v: 1, chiave: chiave, data: '2026-12-28' }),
    { v: 1, ok: true, data: '2026-12-28', totale: 0, ignorati: 0, eventi: [] });
  controlla('Richiesta senza data', chiedi({ v: 1, chiave: chiave }).data, oggi_());
  controlla('Elenco dei calendari', elencoCalendari_(' a@x , b@y,, a@x '), ['a@x', 'b@y']);
  controlla('Formato della chiave', chiaveValida_(generaChiave_()), true);

  console.log('Verifiche: ' + ok + ' OK, ' + errori + ' ERRORE');
}
