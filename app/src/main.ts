import { renderValues } from './oled';
import { ACK_TEXT, CMD, FLAG, KEYS, labCaps, labDescribe, labMaxCurrent, type LabCaps, FrameParser, decode, describeHeader, describePdo, enc, type Msg, type PdLogEntry, type Status, type BootInfo } from './protocol';
import { BleTransport, SerialTransport, type Transport } from './transport';
import { SimTransport } from './sim/simulator';
import { WchIsp, sha256Hex } from './flasher';
import { masterUpdate, need, slaveUpdate } from './slaveupdate';
import { parseHex } from './ihex';

const $ = <T extends HTMLElement>(id: string) => document.getElementById(id) as T;

/** Eigener Bestätigungsdialog (native confirm() wird in manchen Browsern/Einbettungen unterdrückt). */
function ask(msg: string): Promise<boolean> {
  return new Promise((res) => {
    const d = document.createElement('dialog');
    d.innerHTML = '<p></p><div class="row"><button value="ok">OK</button><button value="no">Abbrechen</button></div>';
    d.querySelector('p')!.textContent = msg;
    d.querySelectorAll('button').forEach((b) => b.onclick = () => { d.close(); d.remove(); res(b.value === 'ok'); });
    d.oncancel = () => { d.remove(); res(false); };
    document.body.appendChild(d); d.showModal();
  });
}

let tr: Transport | null = null;
let parser = new FrameParser();
let seq = 0;
let bootInfo: BootInfo | null = null; // gesetzt, solange der USB-Bootloader des Masters antwortet (4.7)
let status: Status | null = null;
let lastData = 0;
const rx = { bytes: 0, frames: 0, unknown: 0, last: '', unkn: [] as string[] };
let range: LabCaps | null = null;
/** Ohne Netzteil-Angebote (noch kein PD-Stack) prüft der Master nur gegen die Board-Grenzen (SCHNITTSTELLEN 4.5). */
const BOARD_RANGE: LabCaps = { fixed: [], pps: [{ minMv: 5000, maxMv: 20000, ma: 5000 }] };
let keyState = 0, keyLong = 0; // Tasten am Board (KEY-Rahmen)
let authDenied = false; // Master hat einen Steuerbefehl mit ACK 3 abgelehnt

/** Zeigt Banner und Statusanzeige zur Autorisierung (SCHNITTSTELLEN 4.4). */
function showButtons() {
  const ok = !!tr && !!status && (status.flags & FLAG.AUTHORIZED) !== 0 && !authDenied;
  $('btns').querySelectorAll<HTMLButtonElement>('button[data-key]').forEach((el) => {
    const bit = 1 << +el.dataset.key!;
    el.classList.toggle('on', (keyState & bit) !== 0 && (keyLong & bit) === 0);
    el.classList.toggle('long', (keyLong & bit) !== 0);
    el.disabled = !ok;
  });
}
function showAuth() {
  showButtons();
  const connected = !!tr;
  const authorized = !!status && (status.flags & FLAG.AUTHORIZED) !== 0 && !authDenied;
  const unknown = connected && !status && !authDenied;
  const banner = $('authBanner');
  banner.hidden = !connected || authorized;
  banner.textContent = unknown
    ? 'Noch kein STATUS vom Board. Bei Bluetooth muss die Verbindung am Board per Tastendruck bestätigt werden. Bedienelemente sind gesperrt.'
    : 'Warte auf Bestätigung: Am Board die Taste „Spannung −“ drücken, dann wird diese Bluetooth-Verbindung freigegeben. Messwerte sind sichtbar, Bedienelemente sind gesperrt.';
  $('connState').textContent = !connected ? 'getrennt' : authorized ? `verbunden (${tr!.name})` : `verbunden (${tr!.name}) · Bestätigung am Board nötig`;
  $('connState').classList.toggle('ok', connected && authorized);
  $('connState').classList.toggle('wait', connected && !authorized);
}
const hist: { t: number; u: number; i: number }[] = [];
const log: string[] = [];

// ---- Verbindung ----
async function connect(t: Transport) {
  if (tr) await tr.disconnect();
  parser = new FrameParser();
  parser.onBad = (x) => addDiag(`CRC-FEHLER ${x}`);
  tLog0 = performance.now();
  addDiag(`Verbindung: ${t.name}`);
  t.onData = (c) => {
    lastData = performance.now(); rx.bytes += c.length;
    rx.last = hexOf(c.slice(0, 24));
    if ($<HTMLInputElement>('logRaw').checked) addDiag(`RX ${c.length} B: ${hexOf(c.slice(0, 40))}`);
    for (const f of parser.push(c)) { rx.frames++; const m = decode(f); if (m.kind === 'unknown') { rx.unknown++; addDiag(`UNBEKANNT Typ 0x${f.type.toString(16)} Länge ${f.data.length}: ${hexOf(f.data.slice(0, 40))}`); } handle(m); }
    showDiag();
  };
  t.onClose = () => {
    if (tr !== t) return;
    tr = null; setConn(false); drawDisplay({ format: 0, lines: ['(keine Verbindung)'] });
    $('lostBanner').hidden = t.name === 'Simulator';
  };
  try { await t.connect(); } catch (e) {
    const err = e as Error;
    const cancelled = err.name === 'NotFoundError' || /cancel/i.test(err.message);
    $('ackMsg').textContent = cancelled
      ? 'Kein Gerät gewählt. Erscheint im Auswahlfenster nichts: Board an? Nicht gleichzeitig mit nRF Connect oder dem Handy verbunden? Bluetooth am PC an?'
      : `Verbindung fehlgeschlagen: ${err.message}`;
    $('connState').textContent = cancelled ? 'kein Gerät gewählt' : 'Verbindung fehlgeschlagen';
    return;
  }
  drawDisplay({ format: 0, lines: ['Warte auf', 'Display-Daten', 'vom Board ...'] });
  tr = t; status = null; bootInfo = null; hist.length = 0; keyState = keyLong = 0; authDenied = false; rx.bytes = rx.frames = rx.unknown = 0; rx.last = ''; rx.unkn = []; $('ackMsg').textContent = ''; showDiag(); setConn(true); $('lostBanner').hidden = true;
  await send(enc.cmd(++seq, CMD.GET_FULL_STATE));
  setTimeout(() => {
    if (tr === t && !status) { $('flags').textContent = 'Noch kein STATUS vom Board empfangen (siehe Debug-Protokoll).'; showAuth(); }
  }, 3000);
  const retry = setInterval(() => { if (tr !== t) clearInterval(retry); else if (!status && !fwBusy && !bootInfo) void send(enc.cmd(++seq, CMD.GET_FULL_STATE)); else if (status) clearInterval(retry); }, 3000);
}
function setConn(on: boolean) {
  showAuth();
  $('btnDisc').hidden = !on;
  for (const id of ['btnBle', 'btnSerial', 'btnSim']) $(id).toggleAttribute('hidden', on);
  updateControls();
}
const send = async (b: Uint8Array, quiet = false) => {
  if (!quiet) addDiag(`TX ${b.length} B: ${hexOf(b.slice(0, 40))}`);
  try { await tr?.send(b); } catch (e) { $('ackMsg').textContent = `Senden fehlgeschlagen: ${(e as Error).message}`; }
};
// ---- Diagnose-Protokoll: wird fortlaufend gesammelt, nie überschrieben (letzte MAX_LOG Zeilen) ----
const MAX_LOG = 500;
const dlog: string[] = [];
let tLog0 = performance.now();
const hexOf = (a: ArrayLike<number>) => Array.from(a).map((b) => b.toString(16).padStart(2, '0')).join(' ');
function addDiag(line: string) {
  dlog.push(`${((performance.now() - tLog0) / 1000).toFixed(2)} s  ${line}`);
  if (dlog.length > MAX_LOG) dlog.splice(0, dlog.length - MAX_LOG);
  const ta = $<HTMLTextAreaElement>('diagLog');
  const atEnd = ta.scrollTop + ta.clientHeight >= ta.scrollHeight - 8;
  ta.value = dlog.join('\n');
  if (atEnd) ta.scrollTop = ta.scrollHeight;
}
function showDiag() {
  $('diag').textContent = `Empfang: ${rx.bytes} Byte, ${rx.frames} Rahmen (${rx.unknown} unbekannt), ${parser.crcErrors} CRC-Fehler · Protokoll: ${dlog.length} Zeilen (max. ${MAX_LOG})`;
  $('diagLive').textContent = `Empfang: ${rx.bytes} Byte, ${rx.frames} Rahmen`;
}
$('logRaw').onchange = () => addDiag(`Rohdaten-Mitschnitt ${$<HTMLInputElement>('logRaw').checked ? 'an' : 'aus'}`);
$('diagClear').onclick = () => { dlog.length = 0; $<HTMLTextAreaElement>('diagLog').value = ''; showDiag(); };
$('diagCopy').onclick = async () => {
  const ta = $<HTMLTextAreaElement>('diagLog');
  try { await navigator.clipboard.writeText(ta.value); $('diagCopy').textContent = 'Kopiert'; }
  catch { ta.select(); document.execCommand('copy'); $('diagCopy').textContent = 'Kopiert'; }
  setTimeout(() => ($('diagCopy').textContent = 'Alles kopieren'), 1500);
};
$('btnBle').onclick = () => navigator.bluetooth ? connect(new BleTransport()) : alert('Web Bluetooth nicht verfügbar (Chrome/Edge, HTTPS).');
$('btnSerial').onclick = () => navigator.serial ? connect(new SerialTransport()) : alert('Web Serial nicht verfügbar (Chrome/Edge am PC).');
$('btnSim').onclick = () => connect(new SimTransport());
$('btnDisc').onclick = () => tr?.disconnect();

// ---- Nachrichten ----
function handle(m: Msg) {
  switch (m.kind) {
    case 'meas': hist.push({ t: performance.now(), u: m.v.u, i: m.v.i }); if (hist.length > 600) hist.shift(); showMeas(m.v.u, m.v.i); break;
    case 'key': keyState = m.v.state; keyLong = m.v.long; addDiag(`KEY Zustand 0x${m.v.state.toString(16)} Langdruck 0x${m.v.long.toString(16)}`); showButtons(); break;
    case 'status': addDiag(`STATUS Flags 0x${m.v.flags.toString(16)}`); status = m.v; showStatus(); break;
    case 'caps': addDiag(`SRC_CAPS ${m.v.length} PDOs`); range = labCaps(m.v) ?? (m.v.length === 0 ? BOARD_RANGE : null); applyRange(); $('capsList').innerHTML = m.v.map((p, k) => `<li>${k + 1}: ${describePdo(p)} <span class="muted">0x${p.toString(16).padStart(8, '0')}</span></li>`).join('') || '<li class="muted">Keine</li>'; break;
    case 'pdlog': addLog(m.v); break;
    case 'debug': showDebug(m.v.master, m.v.slave); break;
    case 'display': drawDisplay(m.v); break;
    case 'text': $('logText').textContent += m.v + '\n'; addDiag(`FW: ${m.v}`); if (fwBusy || performance.now() < fwLogUntil) fwLog(`Board: ${m.v}`); break;
    case 'bootinfo':
      bootInfo = m.v;
      addDiag(`BOOT_INFO V${m.v.version}, Firmware ab 0x${m.v.base.toString(16)}, max. ${m.v.maxLen} B, Block ${m.v.block} B, Firmware gültig: ${m.v.valid ? 'ja' : 'nein'}`);
      if (!fwBusy) {
        $('connState').textContent = 'Master im Bootloader';
        $('ackMsg').textContent = `Der Master läuft im USB-Bootloader (Firmware ${m.v.valid ? 'gültig' : 'fehlt oder unvollständig'}). Reiter Firmware → Master → „Master aktualisieren“, oder Board aus- und einstecken.`;
      }
      break;
    case 'ack': { const w = ackWait.get(m.v.seq); if (w) { ackWait.delete(m.v.seq); w(m.v.result); if (fwBusy) break; } }
      addDiag(`ACK Folge ${m.v.seq} Ergebnis ${m.v.result}`); if (m.v.result === 3) { authDenied = true; showAuth(); updateControls(); } $('ackMsg').textContent = m.v.result ? `Befehl abgelehnt: ${ACK_TEXT[m.v.result] ?? m.v.result}` : 'Befehl ok'; break;
    case 'unknown': break; // tolerant: überspringen
  }
}
function showMeas(u: number, i: number) {
  $('rU').textContent = (u / 1000).toFixed(2);
  $('rI').textContent = (i / 1000).toFixed(3);
  $('rP').textContent = ((u * i) / 1e6).toFixed(2);
}
function showStatus() {
  const s = status!;
  const f = (b: number) => (s.flags & b) !== 0;
  $('flags').textContent = [f(FLAG.SOURCE) && 'Netzteil', f(FLAG.DEVICE) && 'Gerät', f(FLAG.CABLE_5A) && 'Kabel 5 A', f(FLAG.OUTPUT_ON) && 'Ausgang an', f(FLAG.LAB) && 'Labor', f(FLAG.CURRENT_LIMIT) && 'Strombegrenzung'].filter(Boolean).join(' · ') || '–';
  $('rssi').textContent = `Empfang: ${s.rssi} dBm`;
  $('contract').textContent = `${s.contract === 1 ? 'PPS' : 'Fest'} ${(s.cu / 1000).toFixed(2)} V / ${(s.ci / 1000).toFixed(2)} A`;
  if (f(FLAG.AUTHORIZED)) authDenied = false;
  showAuth();
  $('labToggle').textContent = f(FLAG.LAB) ? 'Labormodus beenden' : 'Labormodus aktivieren';
  $('outToggle').textContent = f(FLAG.OUTPUT_ON) ? 'Ausgang aus' : 'Ausgang ein';
  updateControls();
}
function applyRange() {
  const v = $<HTMLInputElement>('setV'), i = $<HTMLInputElement>('setI');
  const fb = $('fixedBtns'); fb.innerHTML = '';
  if (range) {
    const mvs = [...range.fixed.map((f) => f.mv), ...range.pps.flatMap((r) => [r.minMv, r.maxMv])];
    v.min = String(Math.min(...mvs) / 1000); v.max = String(Math.max(...mvs) / 1000);
    i.min = '0.1'; i.max = String(Math.max(...range.fixed.map((f) => f.ma), ...range.pps.map((r) => r.ma)) / 1000);
    for (const f of range.fixed) {
      const b = document.createElement('button');
      b.textContent = `${f.mv / 1000} V`; b.title = `Festspannung, bis ${f.ma / 1000} A`;
      b.onclick = () => { v.value = String(f.mv / 1000); setValue('setV', CMD.SET_V); };
      fb.appendChild(b);
    }
  }
  $('rangeInfo').textContent = range === BOARD_RANGE
    ? 'Keine Netzteil-Angebote (noch kein PD-Stack): Board-Grenzen 5 – 20 V, 0,1 – 5 A. Der Master prüft.'
    : range ? labDescribe(range) : 'Netzteil bietet keine nutzbaren Spannungen (min. 5 V): Labormodus nicht möglich.';
  updateControls();
}
function updateControls() {
  const ok = !!tr && !!status && (status.flags & FLAG.AUTHORIZED) !== 0 && !authDenied;
  const lab = ok && (status!.flags & FLAG.LAB) !== 0 && !!range;
  $<HTMLButtonElement>('labToggle').disabled = !ok;
  $<HTMLButtonElement>('outToggle').disabled = !lab;
  for (const id of ['applyV', 'applyI', 'setV', 'setI']) $<HTMLButtonElement>(id).disabled = !lab;
  $('fixedBtns').querySelectorAll('button').forEach((b) => (b.disabled = !lab));
}

// ---- Befehle ----
$('labToggle').onclick = async () => {
  const on = (status!.flags & FLAG.LAB) !== 0;
  if (!on && !await ask('Labormodus aktivieren? Das Board wirkt dann als einstellbares Netzteil.')) return;
  void send(enc.cmd(++seq, on ? CMD.LAB_EXIT : CMD.LAB_ENTER));
};
$('outToggle').onclick = async () => {
  if (status!.flags & FLAG.OUTPUT_ON) return void send(enc.cmd(++seq, CMD.OUTPUT_OFF));
  const v = (status!.cu / 1000).toFixed(2);
  if (await ask(`Ausgang mit ${v} V einschalten? Angeschlossene Geräte werden versorgt.`)) void send(enc.cmd(++seq, CMD.OUTPUT_ON));
};
const u16 = (n: number) => [n & 255, n >> 8];
function setValue(id: 'setV' | 'setI', cmd: number) {
  if (!range) return;
  const val = Math.round(+$<HTMLInputElement>(id).value * 1000);
  const msg = $('ackMsg');
  if (!Number.isFinite(val)) { msg.textContent = 'Ungültiger Wert'; return; }
  if (id === 'setV') {
    if (labMaxCurrent(range, val) === null) { msg.textContent = range === BOARD_RANGE ? `${val / 1000} V liegt außerhalb der Board-Grenzen 5 – 20 V.` : `${val / 1000} V bietet das Netzteil nicht an. ${labDescribe(range)}`; return; }
  } else {
    const max = labMaxCurrent(range, status?.cu ?? 0) ?? 0;
    if (val < 100 || val > max) { msg.textContent = `Strom außerhalb 0,1 – ${max / 1000} A (bei ${(status?.cu ?? 0) / 1000} V)`; return; }
  }
  void send(enc.cmd(++seq, cmd, u16(val)));
}
$('applyV').onclick = () => setValue('setV', CMD.SET_V);
$('applyI').onclick = () => setValue('setI', CMD.SET_I);
// ---- Tasten bedienen (SCHNITTSTELLEN 4.5): wie die echte Taste, gehalten = Auto-Repeat ----
const keyName = ['V+', 'V−', 'I+', 'I−', 'LABOR'];
function sendKey(key: number, art: number) { void send(enc.cmdKey(++seq, key, art)); }
$('btns').querySelectorAll<HTMLButtonElement>('button[data-key]').forEach((btn) => {
  const key = +btn.dataset.key!;
  let t0 = 0, repeat = 0, longTimer = 0, longSent = false, active = false;
  const stop = () => { clearTimeout(repeat); clearInterval(repeat); clearTimeout(longTimer); };
  btn.onpointerdown = (e) => {
    if (btn.disabled || active) return;
    active = true; longSent = false; t0 = performance.now(); btn.setPointerCapture(e.pointerId);
    if (key === KEYS.LAB) {
      longTimer = window.setTimeout(() => { longSent = true; sendKey(key, 1); }, 1000); // Langdruck: Labormodus ein/aus
    } else {
      sendKey(key, 0); // ein Schritt, nach 500 ms Auto-Repeat (10 Schritte pro Sekunde)
      repeat = window.setTimeout(() => { repeat = window.setInterval(() => sendKey(key, 0), 100); }, 500);
    }
  };
  const release = async () => {
    if (!active) return;
    active = false; stop();
    if (key === KEYS.LAB && !longSent && performance.now() - t0 < 1000) {
      // kurzer Druck: Ausgang ein/aus. Einschalten nur nach Bestätigung (SCHNITTSTELLEN 4.4).
      const outOn = !!status && (status.flags & FLAG.OUTPUT_ON) !== 0;
      if (!outOn && !(await ask('Ausgang einschalten? Angeschlossene Geräte werden versorgt.'))) return;
      sendKey(key, 0);
    }
  };
  btn.onpointerup = release; btn.onpointercancel = release; btn.onlostpointercapture = release;
  btn.title += ` (${keyName[key]})`;
});
$('debugReq').onclick = () => void send(enc.cmd(++seq, CMD.GET_DEBUG));

// ---- Display-Emulator (128x64, SSD1306) ----
const oled = $<HTMLCanvasElement>('oled'), octx = oled.getContext('2d')!;
const fb = new Uint8Array(1024);
function drawDisplay(d: Extract<Msg, { kind: 'display' }>['v']) {
  octx.fillStyle = '#000'; octx.fillRect(0, 0, 128, 64);
  octx.fillStyle = '#7fd7ff';
  if (d.format === 0) {
    octx.font = '10px monospace'; octx.textBaseline = 'top';
    d.lines.slice(0, 5).forEach((l, k) => octx.fillText(l, 2, 2 + k * 12));
  } else {
    if (d.format === 1) fb.set(d.data.subarray(0, Math.max(0, 1024 - d.offset)), d.offset);
    else fb.set(renderValues(d.v)); // Format 2: Bild aus Werten, wie renderPage() im Master
    for (let p = 0; p < 8; p++) for (let x = 0; x < 128; x++) {
      const b = fb[p * 128 + x];
      for (let y = 0; y < 8; y++) if (b & (1 << y)) octx.fillRect(x, p * 8 + y, 1, 1);
    }
  }
}
drawDisplay({ format: 0, lines: ['(keine Verbindung)'] });

// ---- Chart ----
const cv = $<HTMLCanvasElement>('chart'), cx = cv.getContext('2d')!;
function drawChart() {
  const css = getComputedStyle(document.body);
  cx.clearRect(0, 0, cv.width, cv.height);
  cx.strokeStyle = css.getPropertyValue('--bd'); cx.lineWidth = 1;
  for (let k = 1; k < 4; k++) { cx.beginPath(); cx.moveTo(0, k * 55); cx.lineTo(cv.width, k * 55); cx.stroke(); }
  if (hist.length > 1) {
    const t1 = hist[hist.length - 1].t, span = 60000;
    const line = (key: 'u' | 'i', max: number, color: string) => {
      cx.strokeStyle = color; cx.lineWidth = 2; cx.beginPath();
      hist.forEach((h, k) => { const x = cv.width - ((t1 - h.t) / span) * cv.width, y = cv.height - (h[key] / max) * cv.height; k ? cx.lineTo(x, y) : cx.moveTo(x, y); });
      cx.stroke();
    };
    line('u', 22000, '#0b6bcb'); line('i', 5000, '#d9480f');
    cx.fillStyle = css.getPropertyValue('--mut'); cx.font = '12px sans-serif';
    cx.fillText('blau: Spannung (0–22 V)   orange: Strom (0–5 A)   ca. 60 s', 8, 14);
  }
  requestAnimationFrame(drawChart);
}
drawChart();

// ---- Mitschnitt ----
function addLog(e: PdLogEntry) {
  const row = `${e.timeMs}\t${e.port ? 'Ausgang' : 'Eingang'}\t${e.dir ? 'TX' : 'RX'}\t${describeHeader(e.header)}\t${e.objects.map(describePdo).join('; ')}`;
  log.push(row);
  const tr_ = document.createElement('tr');
  tr_.innerHTML = row.split('\t').map((c) => `<td>${c}</td>`).join('');
  $('logBody').prepend(tr_);
}
$('logClear').onclick = () => { log.length = 0; $('logBody').innerHTML = ''; };
$('logSave').onclick = () => {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([log.join('\n')], { type: 'text/plain' }));
  a.download = 'pd-mitschnitt.txt'; a.click();
};

// ---- Debug ----
function showDebug(m: Uint8Array, s: Uint8Array) {
  const fmt = (n: string, b: Uint8Array) => {
    const dv = new DataView(b.buffer, b.byteOffset);
    return `${n}\n  freier RAM   ${dv.getUint16(0, true)} B\n  max. Stack   ${dv.getUint16(2, true)} B\n  CPU-Last     ${b[4]} %\n  Laufzeit     ${dv.getUint32(8, true)} s\n  Retries      ${dv.getUint16(12, true)}`;
  };
  $('debugOut').textContent = fmt('Master', m) + '\n\n' + fmt('Slave', s);
}

// ---- Firmware-Reiter (SCHNITTSTELLEN 4.6 und 5) ----
// Images kommen aus firmware/build/ (Kopierskript scripts/copy-firmware.mjs, läuft bei npm run dev/build und bei jedem Laden des Manifests).
// full   = komplettes Image über den USB-Werks-Bootloader (WebUSB, Boot-Taste): Master an der Eingangsbuchse, Slave an der Ausgangsbuchse.
// update = nur Slave-Firmware über den Master (USB-Verbindung der App an der Eingangsbuchse, ohne Boot-Taste).
interface Img { name: string; target: 'master' | 'slave'; kind?: 'full' | 'update'; version: string; size: number; sha256: string; file: string; hex?: string | null; date?: string; data?: Uint8Array }
const ackWait = new Map<number, (r: number) => void>();
let fwBusy = false;
let fwLogUntil = 0; // Board-Meldungen noch kurz nach dem Ablauf mitschreiben ("Slave gefunden …")
let fwImgs: Img[] = [];
let fwNotes: string[] = [];
function fwLog(t: string) { const el = $('fwLog'); el.textContent = (el.textContent ? el.textContent + '\n' : '') + t; el.scrollTop = el.scrollHeight; }

/** CMD senden und auf das ACK mit derselben Folgenummer warten (null = Zeitlimit). */
function cmdWait(cmd: number, params: number[], timeoutMs: number): Promise<number | null> {
  const s = (seq = (seq + 1) & 0xff);
  return new Promise((res) => {
    const t = setTimeout(() => { ackWait.delete(s); res(null); }, timeoutMs);
    ackWait.set(s, (r) => { clearTimeout(t); res(r); });
    void send(enc.cmd(s, cmd, params), fwBusy);
  });
}

const usbLinked = () => !!tr && (tr.name.startsWith('USB') || tr.name === 'Simulator');
const fmtDate = (d?: string) => d ? new Date(d).toLocaleString('de-DE', { dateStyle: 'short', timeStyle: 'short' }) : '';

async function loadImage(img: Img) {
  if (img.data) return img.data; // temporär hochgeladen, nur im Speicher
  const bin = new Uint8Array(await (await fetch(`./firmware/${img.file}?${Date.now()}`)).arrayBuffer());
  if (bin.length !== img.size || (await sha256Hex(bin)) !== img.sha256) throw new Error('Image passt nicht zum Manifest (Größe oder SHA-256). Seite neu laden.');
  return bin;
}

async function loadFw() {
  const card = $('fwCard');
  try { const m = await (await fetch(`./firmware/manifest.json?${Date.now()}`)).json(); fwImgs = m.images ?? []; fwNotes = m.notes ?? []; } catch { fwImgs = []; fwNotes = []; }
  const row = (i: Img, label: string, kind: string) =>
    `<div class="fwrow"><div><b>${i.name}</b><div class="muted">${i.file} · ${i.size} B · Version ${i.version}${i.date ? ' · gebaut ' + fmtDate(i.date) : ''} · SHA-256 ${i.sha256.slice(0, 12)}…</div></div>` +
    `<button data-fw="${fwImgs.indexOf(i)}" data-how="${kind}">${label}</button></div>`;
  const master = fwImgs.filter((i) => i.target === 'master' && (i.kind ?? 'full') === 'full');
  const mupd = fwImgs.filter((i) => i.target === 'master' && i.kind === 'update');
  const upd = fwImgs.filter((i) => i.target === 'slave' && i.kind === 'update');
  const sfull = fwImgs.filter((i) => i.target === 'slave' && (i.kind ?? 'full') === 'full');
  const none = '<p class="muted">Kein Image in firmware/build/.</p>';
  card.innerHTML = `
    <div class="row"><button id="fwReload">Images neu laden</button><span class="muted">Quelle: firmware/build/ (wird beim Laden automatisch übernommen)</span></div>
    ${fwNotes.length ? `<div class="banner warn" style="margin:0 0 8px">Nicht übernommen: ${fwNotes.join('; ')}. Meist baut die Firmware gerade neu: kurz warten, dann „Images neu laden“.</div>` : ''}
    <div class="subtabs"><button data-sub="master" class="on">Master</button><button data-sub="slave">Slave</button></div>
    <div id="fwSub-master">
      ${uploadBox('master')}
      <h2>Update über den USB-Bootloader (üblicher Weg)</h2>
      ${mupd.map((i) => row(i, 'Master aktualisieren', 'mupd')).join('') || none}
      <p class="muted"><b>So geht's:</b> Board über die <b>Eingangsbuchse</b> am PC, oben mit <b>USB</b> verbinden, dann „Master aktualisieren“. Keine Boot-Taste, kein Zadig. Der Master startet in seinen Bootloader, der COM-Port meldet sich dabei neu an (die App verbindet sich selbst wieder). Danach <b>Board neu starten</b> (kurz abziehen und wieder einstecken). Bricht es ab, bleibt der Master im Bootloader und wird mit einem neuen Durchlauf beschrieben.</p>
      <h2>Erstinstallation / Rettung über den Werks-Bootloader</h2>
      ${master.map((i) => row(i, 'Flashen (WebUSB)', 'isp')).join('') || none}
      <p class="muted">Nur einmalig nötig (USB-Bootloader + Firmware) oder wenn sich der Bootloader ändert. App-Verbindung trennen, Boot-Taste des Masters halten, Board über die <b>Eingangsbuchse</b> einstecken, dann „Flashen“. Windows: WinUSB-Treiber per Zadig (WCHISPStudio-Treiber CH375 geht nicht). Konfigurationsbits werden nie geschrieben.</p>
    </div>
    <div id="fwSub-slave" hidden>
      ${uploadBox('slave')}
      <h2>Update über den Master (üblicher Weg)</h2>
      ${upd.map((i) => row(i, 'Slave aktualisieren', 'master')).join('') || none}
      <p class="muted"><b>So geht's:</b> Board über die <b>Eingangsbuchse</b> am PC, oben mit <b>USB</b> verbinden, dann „Slave aktualisieren“. Keine Boot-Taste, kein Zadig. Nur über USB, nicht über Bluetooth. Labormodus und Ausgang gehen dabei aus. Bricht es ab, bleibt der Slave im I2C-Bootloader (zwei hohe Pieptöne) und wird mit einem neuen Durchlauf beschrieben.</p>
      <h2>Erstinstallation / Rettung über USB-Bootloader</h2>
      ${sfull.map((i) => row(i, 'Flashen (WebUSB)', 'isp')).join('') || none}
      <p class="muted">Nur einmalig nötig (I2C-Bootloader + Firmware) oder wenn sich der Bootloader ändert. App-Verbindung trennen, Boot-Taste des Slaves halten, Board über die <b>Ausgangsbuchse</b> einstecken (der PC braucht Rd an CC, siehe SCHNITTSTELLEN 1.5), dann „Flashen“. Windows: Zadig.</p>
    </div>
    <div id="fwRestart" class="banner warn restart" hidden></div>
    <progress id="fwProg" value="0" max="1" hidden></progress><div id="fwMsg" class="muted"></div>
    <pre id="fwLog" class="fwlog"></pre>`;
  card.querySelectorAll<HTMLButtonElement>('[data-sub]').forEach((b) => b.onclick = () => {
    card.querySelectorAll('[data-sub]').forEach((x) => x.classList.toggle('on', x === b));
    for (const t of ['master', 'slave']) $(`fwSub-${t}`).hidden = t !== b.dataset.sub;
  });
  $('fwReload').onclick = () => void loadFw();
  for (const t of ['master', 'slave'] as const) {
    const inp = $<HTMLInputElement>(`up-${t}`), how = document.getElementById(`upHow-${t}`) as HTMLSelectElement | null;
    const go = () => void pickUpload(t, inp.files?.[0], how?.value ?? 'isp');
    inp.onchange = go; if (how) how.onchange = go;
  }
  card.querySelectorAll<HTMLButtonElement>('[data-fw]').forEach((b) => b.onclick = () => {
    const img = fwImgs[+b.dataset.fw!];
    void (b.dataset.how === 'master' ? updateSlave(img) : b.dataset.how === 'mupd' ? updateMaster(img) : flashImage(img));
  });
}

// ---- Temporäre Images: Datei (.hex oder .bin) vom PC, nur im Speicher, verschwindet beim Neuladen ----
function uploadBox(t: 'master' | 'slave') {
  const how = t === 'master' ? `<label>Weg <select id="upHow-master"><option value="mupd">Update über den USB-Bootloader (nur Firmware, ab 0x4000)</option><option value="isp">Werks-Bootloader per WebUSB (komplettes Image ab 0x0000)</option></select></label>` : t === 'slave' ? `<label>Weg <select id="upHow-slave"><option value="master">Update über den Master (nur Slave-Firmware, ab 0x2000)</option><option value="isp">USB-Bootloader, Ausgangsbuchse (komplettes Image ab 0x0000)</option></select></label>` : '';
  return `<div class="upbox"><h2>Eigene Datei (temporär)</h2>
    <label><input type="file" id="up-${t}" accept=".hex,.ihex,.bin"></label>${how}
    <div id="upInfo-${t}" class="muted">Intel-HEX oder BIN wählen. Die Datei bleibt nur im Browser, bis die Seite neu geladen wird, und wird nirgends gespeichert.</div></div>`;
}
const FLASH_MAX = 245760, SLAVE_APP_BASE = 0x2000, SLAVE_APP_MAX = 0x3a000, MASTER_APP_BASE = 0x4000, MASTER_APP_MAX = 0x38000;
async function pickUpload(t: 'master' | 'slave', f: File | undefined, how: string) {
  const info = $(`upInfo-${t}`);
  if (!f) return;
  try {
    const isHex = !/\.bin$/i.test(f.name);
    let data: Uint8Array, range = '';
    if (isHex) {
      const h = parseHex(await f.text());
      data = h.data; range = ` · Adressen 0x${h.min.toString(16).padStart(5, '0')}–0x${(h.max - 1).toString(16).padStart(5, '0')}`;
      const base = t === 'slave' ? SLAVE_APP_BASE : MASTER_APP_BASE, hb = `0x${base.toString(16)}`;
      if (how === 'master' || how === 'mupd') {
        if (h.min < base) throw new Error(`Die HEX-Datei enthält Daten unter ${hb} (Bootloader). Für das Update nur die Firmware (ab ${hb}) nehmen, z. B. ${t}_app, oder den Weg über den Werks-/USB-Bootloader wählen.`);
        data = data.slice(base);
      } else if (h.min >= base) {
        throw new Error(`Die HEX-Datei beginnt erst bei ${hb} (nur Firmware, ohne Bootloader). Dafür den Weg „Update …“ wählen.`);
      }
    } else data = new Uint8Array(await f.arrayBuffer());
    const upd = how === 'master' || how === 'mupd';
    const lim = how === 'master' ? SLAVE_APP_MAX : how === 'mupd' ? MASTER_APP_MAX : FLASH_MAX;
    if (!data.length) throw new Error('Datei ist leer.');
    if (data.length > lim) throw new Error(`Image zu groß: ${data.length} B, erlaubt ${lim} B.`);
    const sha = await sha256Hex(data);
    const img: Img = { name: `Temporär: ${f.name}`, target: t, kind: upd ? 'update' : 'full', version: '–', size: data.length, sha256: sha, file: f.name, data };
    info.innerHTML = `<div class="fwrow"><div><b>${f.name}</b><div class="muted">${isHex ? 'Intel-HEX' : 'BIN'} · ${data.length} B${range}${upd && !isHex ? ` · BIN gilt ab Adresse 0x${(t === 'slave' ? SLAVE_APP_BASE : MASTER_APP_BASE).toString(16)}` : ''} · SHA-256 ${sha.slice(0, 12)}… · nur bis zum Neuladen</div></div><button id="upGo-${t}">${!upd ? 'Flashen (WebUSB)' : t === 'slave' ? 'Slave aktualisieren' : 'Master aktualisieren'}</button></div>`;
    const btn = $<HTMLButtonElement>(`upGo-${t}`);
    btn.dataset.fw = ''; // wird von fwStart/fwEnd mit gesperrt
    btn.onclick = () => void (!upd ? flashImage(img) : t === 'slave' ? updateSlave(img) : updateMaster(img));
  } catch (e) {
    info.innerHTML = `<span class="err">Fehler: ${(e as Error).message}</span>`;
  }
}

function fwStart() {
  fwBusy = true; $('fwLog').textContent = '';
  document.querySelectorAll<HTMLButtonElement>('[data-fw]').forEach((b) => b.disabled = true);
  $<HTMLProgressElement>('fwProg').hidden = false;
}
function fwEnd() {
  fwBusy = false; fwLogUntil = performance.now() + 3000;
  document.querySelectorAll<HTMLButtonElement>('[data-fw]').forEach((b) => b.disabled = false);
}
const fwProgress = (step: string, done: number, total: number) => {
  const prog = $<HTMLProgressElement>('fwProg');
  prog.max = total || 1; prog.value = done;
  $('fwMsg').textContent = `${step} … ${total ? Math.round((done / total) * 100) : 0} %`;
};

async function updateSlave(img: Img) {
  const msg = $('fwMsg');
  if (!usbLinked()) return void (msg.textContent = 'Erst oben mit „USB“ verbinden (Board an der Eingangsbuchse). Über Bluetooth geht das Slave-Update nicht.');
  if (!await ask(`${img.name} (${img.size} B) über den Master auf den Slave schreiben? Labormodus und Ausgang gehen aus, die alte Slave-Firmware wird gelöscht.`)) return;
  fwStart();
  const t0 = performance.now();
  try {
    const bin = await loadImage(img);
    fwLog(`Image ${img.file}: ${bin.length} B`);
    let last = '';
    await slaveUpdate(bin, cmdWait, (step, done, total) => { if (step !== last) { fwLog(step); last = step; } fwProgress(step, done, total); });
    msg.textContent = `Fertig: Slave aktualisiert in ${((performance.now() - t0) / 1000).toFixed(1)} s. Der Master meldet „Slave gefunden … FW-Version“.`;
    fwLog('Fertig.');
  } catch (e) {
    msg.textContent = `Fehler: ${(e as Error).message}. Einfach erneut starten, der Slave bleibt im I2C-Bootloader.`;
    fwLog(`FEHLER: ${(e as Error).message}`);
  } finally { fwEnd(); }
}

const sleep = (ms: number) => new Promise((r) => setTimeout(r, ms));

/** GET_FULL_STATE senden und kurz auf BOOT_INFO warten. null = es läuft die Firmware (oder keine Antwort). */
async function askBootInfo(timeoutMs: number): Promise<BootInfo | null> {
  bootInfo = null;
  const r = await cmdWait(CMD.GET_FULL_STATE, [], timeoutMs);
  if (r !== null) await sleep(300); // BOOT_INFO kommt nach dem ACK
  return bootInfo;
}

/** Nach dem Neustart des Masters (Firmware ↔ Bootloader) den COM-Port wieder öffnen, ohne Auswahldialog (4.7). */
async function reopenSerial(ms = 8000): Promise<boolean> {
  if (tr) await tr.disconnect().catch(() => {});
  await sleep(1000); // alter COM-Port verschwindet
  const end = performance.now() + ms;
  while (performance.now() < end) {
    for (const p of await SerialTransport.knownPorts()) {
      await connect(new SerialTransport(p));
      if (tr) return true;
    }
    await sleep(300);
  }
  return false;
}

function restartHint(text: string) {
  const el = $('fwRestart'); el.hidden = false; el.textContent = text;
}

async function updateMaster(img: Img) {
  const msg = $('fwMsg');
  if (!usbLinked()) return void (msg.textContent = 'Erst oben mit „USB“ verbinden (Board an der Eingangsbuchse). Über Bluetooth geht das Master-Update nicht.');
  if (!await ask(`${img.name} (${img.size} B) auf den Master schreiben? Labormodus und Ausgang gehen aus, der Master startet dafür in seinen Bootloader. Danach das Board neu starten.`)) return;
  fwStart(); $('fwRestart').hidden = true;
  const t0 = performance.now();
  try {
    const bin = await loadImage(img);
    fwLog(`Image ${img.file}: ${bin.length} B`);
    fwLog('1/5 Bootloader'); fwProgress('1/5 Bootloader', 0, bin.length);
    let info = await askBootInfo(1500);
    if (!info) {
      need(await cmdWait(CMD.MASTER_BOOT, [], 2000), 'MASTER_BOOT');
      if (tr?.name !== 'Simulator') {
        fwLog('Master startet in den Bootloader neu, COM-Port meldet sich neu an …');
        if (!await reopenSerial()) throw new Error('COM-Port des Bootloaders nicht wieder gefunden. Oben mit „USB“ neu verbinden („PD-Board Bootloader“ wählen) und „Master aktualisieren“ erneut drücken.');
      }
      info = await askBootInfo(2000);
      if (!info) throw new Error('Bootloader meldet sich nicht (kein BOOT_INFO).');
    }
    fwLog(`Bootloader V${info.version}, Firmware ab 0x${info.base.toString(16)}, max. ${info.maxLen} B, Block ${info.block} B, alte Firmware gültig: ${info.valid ? 'ja' : 'nein'}`);
    if (bin.length > info.maxLen) throw new Error(`Image zu groß (${bin.length} B, Bootloader erlaubt ${info.maxLen} B).`);
    let last = '';
    await masterUpdate(bin, info.block || 128, cmdWait, (step, done, total) => { if (step !== last) { fwLog(step); last = step; } fwProgress(step, done, total); });
    fwLog(`Fertig in ${((performance.now() - t0) / 1000).toFixed(1)} s.`);
    msg.textContent = 'Fertig: Master-Firmware geschrieben und per CRC geprüft.';
    restartHint('Bitte das Board jetzt neu starten: an der Eingangsbuchse kurz abziehen und wieder einstecken (Aus/Ein). Danach oben wieder mit „USB“ verbinden.');
    if (tr && tr.name !== 'Simulator') await tr.disconnect().catch(() => {}); // Port verschwindet beim Neustart ohnehin
  } catch (e) {
    msg.textContent = `Fehler: ${(e as Error).message}`;
    fwLog(`FEHLER: ${(e as Error).message}`);
    fwLog('Der Master bleibt im Bootloader, falls schon gelöscht wurde. „Master aktualisieren“ einfach erneut drücken. Rettung: Werks-Bootloader mit Boot-Taste.');
  } finally { fwEnd(); }
}

async function flashImage(img: Img) {
  const msg = $('fwMsg');
  if (!navigator.usb) return void (msg.textContent = 'WebUSB nicht verfügbar (Chrome/Edge, HTTPS oder localhost).');
  const port = img.target === 'master' ? 'Master (Eingangsbuchse)' : 'Slave (Ausgangsbuchse)';
  if (!await ask(`${img.name} auf den ${port} flashen? Boot-Taste gedrückt halten beim Einstecken. Der Flash-Inhalt wird gelöscht.`)) return;
  fwStart(); $('fwRestart').hidden = true;
  try {
    msg.textContent = 'Image laden …';
    const bin = await loadImage(img);
    if (tr) { fwLog('App-Verbindung wird getrennt.'); await tr.disconnect().catch(() => {}); }
    const isp = new WchIsp();
    msg.textContent = 'Gerät wählen …';
    await isp.connect();
    fwLog(`Verbunden: ${isp.chipInfo}`);
    let last = '';
    await isp.flash(bin, (phase, done, total) => { if (phase !== last) { fwLog(phase); last = phase; } fwProgress(phase, done, total); });
    msg.textContent = 'Fertig: geflasht und geprüft.';
    restartHint('Bitte das Board jetzt neu starten: kurz abziehen und ohne Boot-Taste wieder einstecken.');
    fwLog('Fertig.');
  } catch (e) {
    const m = (e as Error).message;
    msg.textContent = `Fehler: ${m}`;
    fwLog(`FEHLER: ${m}`);
    if (/access denied|unable to claim|claimInterface/i.test(m)) fwLog(
      'Hinweis: Windows lässt den Browser nicht an das Gerät. Ursache fast immer der Treiber: Der Bootloader (USB 1A86:55E0 bzw. 4348:55E0) ' +
      'hängt noch am WCH-Treiber von WCHISPStudio (CH375/WCHISP) statt an WinUSB, oder WCHISPStudio/wchisp hat das Gerät gerade offen.\n' +
      'Abhilfe: WCHISPStudio und wchisp schließen. Zadig starten, Options → List All Devices, im Bootloader-Modus (Boot-Taste) das Gerät „USB Module“ bzw. 55E0 wählen, ' +
      'Treiber WinUSB → Replace Driver. Danach Board neu einstecken (Boot-Taste) und erneut flashen. Achtung: WCHISPStudio braucht dann wieder seinen eigenen Treiber.');
  } finally { fwEnd(); }
}
void loadFw();

// ---- Reiter ----
document.querySelectorAll<HTMLButtonElement>('#tabs button').forEach((b) => b.onclick = () => {
  document.querySelectorAll('#tabs button').forEach((x) => x.classList.toggle('on', x === b));
  document.querySelectorAll('main > section').forEach((s) => ((s as HTMLElement).hidden = s.id !== `tab-${b.dataset.tab}`));
});
setInterval(() => { if (tr && !fwBusy && !bootInfo && performance.now() - lastData > 3000 && tr.name !== 'Simulator') $('lostBanner').hidden = false; }, 1000);
setConn(false);
