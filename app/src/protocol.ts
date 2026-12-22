// App-Protokoll nach docs/SCHNITTSTELLEN.md Abschnitt 4 (Entwurf).
// Rahmen: 0xA5 | Typ | Länge | Daten | CRC-8 (Poly 0x07, Init 0x00, über Typ, Länge, Daten)
import type { DisplayValues } from './oled';

export const SOF = 0xa5;

export const T = {
  MEAS: 0x01, STATUS: 0x02, SRC_CAPS: 0x03, PD_LOG: 0x04, DEBUG: 0x05,
  DISPLAY: 0x06, LOG_TEXT: 0x07, KEY: 0x08, BOOT_INFO: 0x09, CMD: 0x80, ACK: 0x81,
} as const;

export const CMD = {
  SET_V: 0x01, SET_I: 0x02, OUTPUT_ON: 0x03, OUTPUT_OFF: 0x04,
  LAB_ENTER: 0x05, LAB_EXIT: 0x06, GET_FULL_STATE: 0x07, GET_DEBUG: 0x08, KEY: 0x09,
  // Slave-Update über den Master, nur über USB (SCHNITTSTELLEN 4.6)
  SLAVE_BOOT: 0x0a, SLAVE_ERASE: 0x0b, SLAVE_WRITE: 0x0c, SLAVE_FINISH: 0x0d, SLAVE_RUN: 0x0e,
  // USB-Bootloader des Masters über Web Serial (4.7)
  MASTER_BOOT: 0x0f, MASTER_ERASE: 0x10, MASTER_WRITE: 0x11, MASTER_FINISH: 0x12, MASTER_RUN: 0x13,
} as const;

/** Tasten (Bit-Nummer, SCHNITTSTELLEN 4.5). */
export const KEYS = { V_UP: 0, V_DN: 1, I_UP: 2, I_DN: 3, LAB: 4 } as const;

export const ACK_TEXT = ['ok', 'Grenze erreicht/verletzt', 'nicht erlaubt', 'nicht autorisiert', 'Slave antwortet nicht', 'Slave meldet Fehler', 'Flash-Fehler', 'CRC falsch'];

// Flag-Reihenfolge laut Vertrag (Entwurf): Bit 0 .. 6
export const FLAG = {
  SOURCE: 1 << 0, DEVICE: 1 << 1, CABLE_5A: 1 << 2, OUTPUT_ON: 1 << 3,
  LAB: 1 << 4, CURRENT_LIMIT: 1 << 5, AUTHORIZED: 1 << 6,
} as const;

export function crc8(data: ArrayLike<number>): number {
  let c = 0;
  for (let i = 0; i < data.length; i++) {
    c ^= data[i];
    for (let b = 0; b < 8; b++) c = c & 0x80 ? ((c << 1) ^ 0x07) & 0xff : (c << 1) & 0xff;
  }
  return c;
}

export function encodeFrame(type: number, payload: ArrayLike<number> = []): Uint8Array {
  if (payload.length > 255) throw new Error('Nutzdaten zu lang');
  const out = new Uint8Array(4 + payload.length);
  out[0] = SOF; out[1] = type; out[2] = payload.length;
  out.set(payload as ArrayLike<number> as Uint8Array, 3);
  out[3 + payload.length] = crc8(out.subarray(1, 3 + payload.length));
  return out;
}

export interface Frame { type: number; data: Uint8Array }

/** Setzt Rahmen aus beliebig zerteilten Paketen zusammen. Toleriert Müll und unbekannte Typen. */
export class FrameParser {
  private buf: number[] = [];
  crcErrors = 0;
  /** Die letzten Rahmen mit falscher CRC (Hex, mit empfangener und berechneter CRC) zur Diagnose. */
  badFrames: string[] = [];
  /** Die letzten Rahmen mit gültiger CRC, aber unbekanntem Typ oder falscher Länge. */
  rolling: number[] = [];
  /** Wird für jeden Rahmen mit falscher CRC aufgerufen. */
  onBad: (text: string) => void = () => {};
  push(chunk: Uint8Array): Frame[] {
    for (const b of chunk) { this.buf.push(b); this.rolling.push(b); }
    if (this.rolling.length > 64) this.rolling.splice(0, this.rolling.length - 64);
    const frames: Frame[] = [];
    for (;;) {
      const s = this.buf.indexOf(SOF);
      if (s < 0) { this.buf.length = 0; break; }
      if (s > 0) this.buf.splice(0, s);
      if (this.buf.length < 3) break;
      const len = this.buf[2];
      if (this.buf.length < 4 + len) break;
      const body = this.buf.slice(1, 3 + len);
      if (crc8(body) === this.buf[3 + len]) {
        frames.push({ type: this.buf[1], data: Uint8Array.from(this.buf.slice(3, 3 + len)) });
        this.buf.splice(0, 4 + len);
      } else {
        this.crcErrors++;
        const hex = (a: number[]) => a.map((x) => x.toString(16).padStart(2, '0')).join(' ');
        this.badFrames.push(`${hex(this.buf.slice(0, 4 + len))} (CRC erwartet ${crc8(body).toString(16).padStart(2, '0')})`);
        if (this.badFrames.length > 6) this.badFrames.shift();
        this.onBad(this.badFrames[this.badFrames.length - 1]);
        this.buf.shift(); // Resync: nächstes SOF suchen
      }
    }
    return frames;
  }
}

// ---- Dekodierte Nachrichten ----
export interface Meas { u: number; i: number; uSet: number; iSet: number }
export interface Status {
  flags: number; contract: number; cu: number; ci: number; rssi: number;
}
export interface PdLogEntry {
  port: number; timeMs: number; dir: number; sop: number; header: number; objects: number[];
}
export type Msg =
  | { kind: 'meas'; v: Meas }
  | { kind: 'status'; v: Status }
  | { kind: 'caps'; v: number[] }
  | { kind: 'pdlog'; v: PdLogEntry }
  | { kind: 'debug'; v: { master: Uint8Array; slave: Uint8Array } }
  | { kind: 'display'; v: DisplayMsg }
  | { kind: 'text'; v: string }
  | { kind: 'key'; v: { state: number; long: number } }
  | { kind: 'ack'; v: { seq: number; result: number } }
  | { kind: 'bootinfo'; v: BootInfo }
  | { kind: 'unknown'; type: number };

/** BOOT_INFO (0x09), nur vom USB-Bootloader des Masters (4.7). */
export interface BootInfo { version: number; base: number; maxLen: number; valid: boolean; block: number }

export type DisplayMsg =
  | { format: 0; lines: string[] }
  | { format: 1; offset: number; data: Uint8Array }
  | { format: 2; v: DisplayValues };

export function decode(f: Frame): Msg {
  const d = f.data;
  const dv = new DataView(d.buffer, d.byteOffset, d.byteLength);
  try {
    switch (f.type) {
      case T.MEAS:
        if (d.length < 8) break;
        return { kind: 'meas', v: { u: dv.getUint16(0, true), i: dv.getUint16(2, true), uSet: dv.getUint16(4, true), iSet: dv.getUint16(6, true) } };
      case T.STATUS:
        if (d.length < 8) break;
        return { kind: 'status', v: { flags: dv.getUint16(0, true), contract: d[2], cu: dv.getUint16(3, true), ci: dv.getUint16(5, true), rssi: dv.getInt8(7) } };
      case T.SRC_CAPS: {
        const n = d[0], v: number[] = [];
        for (let k = 0; k < n && 1 + 4 * k + 4 <= d.length; k++) v.push(dv.getUint32(1 + 4 * k, true));
        return { kind: 'caps', v };
      }
      case T.PD_LOG: {
        if (d.length < 9) break;
        const n = d[6], objects: number[] = [];
        for (let k = 0; k < n && 9 + 4 * k + 4 <= d.length; k++) objects.push(dv.getUint32(9 + 4 * k, true));
        return { kind: 'pdlog', v: { port: d[0], timeMs: dv.getUint32(1, true), dir: d[5] >> 7, sop: d[5] & 0x7f, header: dv.getUint16(7, true), objects } };
      }
      case T.DEBUG:
        if (d.length < 32) break;
        return { kind: 'debug', v: { master: d.slice(0, 16), slave: d.slice(16, 32) } };
      case T.DISPLAY:
        if (d[0] === 0) return { kind: 'display', v: { format: 0, lines: new TextDecoder().decode(d.subarray(1)).split('\n') } };
        if (d[0] === 1 && d.length >= 3) return { kind: 'display', v: { format: 1, offset: dv.getUint16(1, true), data: d.slice(3) } };
        if (d[0] === 2 && d.length >= 18) { // Werte (04.12.2026), ab 11.12.2026 23 Byte mit Vertrag; 18 Byte bleiben lesbar
          const z = d[1];
          return { kind: 'display', v: { format: 2, v: {
            inaOk: !!(z & 1), lab: !!(z & 2), bleConn: !!(z & 4), bleAuth: !!(z & 8), usb: !!(z & 16), outOn: !!(z & 32),
            mv: dv.getUint16(2, true), ma: dv.getInt16(4, true), mw: dv.getUint32(6, true), uSet: dv.getUint16(10, true),
            iSet: dv.getUint16(12, true), rssi: dv.getInt8(14), inaErr: dv.getInt8(15), i2cErr: dv.getUint16(16, true),
            cv: d.length >= 23 ? dv.getUint16(18, true) : 0, ca: d.length >= 23 ? dv.getUint16(20, true) : 0, cType: d.length >= 23 ? d[22] : 0 } } };
        }
        break;
      case T.LOG_TEXT:
        return { kind: 'text', v: new TextDecoder().decode(d) };
      case T.KEY:
        if (d.length < 2) break;
        return { kind: 'key', v: { state: d[0], long: d[1] } };
      case T.BOOT_INFO:
        if (d.length < 11) break;
        return { kind: 'bootinfo', v: { version: d[0], base: dv.getUint32(1, true), maxLen: dv.getUint32(5, true), valid: d[9] !== 0, block: d[10] } };
      case T.ACK:
        if (d.length < 2) break;
        return { kind: 'ack', v: { seq: d[0], result: d[1] } };
    }
  } catch { /* fällt auf unknown */ }
  return { kind: 'unknown', type: f.type };
}

// ---- Encoder (für Simulator und Befehle) ----
const u16 = (n: number) => [n & 0xff, (n >> 8) & 0xff];
const u32 = (n: number) => [n & 0xff, (n >>> 8) & 0xff, (n >>> 16) & 0xff, (n >>> 24) & 0xff];

export const enc = {
  meas: (m: Meas) => encodeFrame(T.MEAS, [...u16(m.u), ...u16(m.i), ...u16(m.uSet), ...u16(m.iSet)]),
  status: (s: Status) => encodeFrame(T.STATUS, [...u16(s.flags), s.contract, ...u16(s.cu), ...u16(s.ci), s.rssi & 0xff]),
  caps: (p: number[]) => encodeFrame(T.SRC_CAPS, [p.length, ...p.flatMap(u32)]),
  pdlog: (e: PdLogEntry) => encodeFrame(T.PD_LOG, [e.port, ...u32(e.timeMs), (e.dir << 7) | e.sop, e.objects.length, ...u16(e.header), ...e.objects.flatMap(u32)]),
  debug: (m: Uint8Array, s: Uint8Array) => encodeFrame(T.DEBUG, [...m, ...s]),
  displayText: (lines: string[]) => encodeFrame(T.DISPLAY, [0, ...new TextEncoder().encode(lines.join('\n'))]),
  displayValues: (v: DisplayValues) => encodeFrame(T.DISPLAY, [2,
    (v.inaOk ? 1 : 0) | (v.lab ? 2 : 0) | (v.bleConn ? 4 : 0) | (v.bleAuth ? 8 : 0) | (v.usb ? 16 : 0) | (v.outOn ? 32 : 0),
    ...u16(v.mv), ...u16(v.ma), ...u32(v.mw), ...u16(v.uSet), ...u16(v.iSet), v.rssi & 0xff, v.inaErr & 0xff, ...u16(v.i2cErr),
    ...u16(v.cv), ...u16(v.ca), v.cType]),
  logText: (t: string) => encodeFrame(T.LOG_TEXT, new TextEncoder().encode(t)),
  key: (state: number, long: number) => encodeFrame(T.KEY, [state, long]),
  cmdKey: (seq: number, key: number, art: number) => encodeFrame(T.CMD, [seq, CMD.KEY, key, art]),
  bootInfo: (b: BootInfo) => encodeFrame(T.BOOT_INFO, [b.version, ...u32(b.base), ...u32(b.maxLen), b.valid ? 1 : 0, b.block]),
  ack: (seq: number, result: number) => encodeFrame(T.ACK, [seq, result]),
  cmd: (seq: number, cmd: number, param: number[] = []) => encodeFrame(T.CMD, [seq, cmd, ...param]),
};

/** PDO-Dekodierung (USB-PD 3.x, nur Quelle: Fest, PPS). */
export function describePdo(p: number): string {
  const type = p >>> 30;
  if (type === 0) return `Fest ${((p >> 10) & 0x3ff) * 50 / 1000} V / ${(p & 0x3ff) * 10 / 1000} A`;
  if (type === 3 && ((p >> 28) & 3) === 0)
    return `PPS ${(((p >> 8) & 0xff) / 10).toFixed(1)} – ${(((p >> 17) & 0xff) / 10).toFixed(1)} V / ${(p & 0x7f) * 50 / 1000} A`;
  return `Typ ${type} (0x${p.toString(16)})`;
}

export function pdoFixed(mv: number, ma: number): number { return ((mv / 50) << 10 | ma / 10) >>> 0; }
export function pdoPps(minMv: number, maxMv: number, ma: number): number {
  return ((0xc0000000 | ((maxMv / 100) << 17) | ((minMv / 100) << 8) | (ma / 50)) >>> 0);
}

const MSG_NAMES: Record<number, string> = {
  1: 'GoodCRC', 2: 'Goto_Min', 3: 'Accept', 4: 'Reject', 5: 'Ping', 6: 'PS_RDY', 7: 'Get_Source_Cap',
  8: 'Get_Sink_Cap', 9: 'DR_Swap', 10: 'PR_Swap', 11: 'VCONN_Swap', 12: 'Wait', 13: 'Soft_Reset',
};
const DATA_NAMES: Record<number, string> = { 1: 'Source_Capabilities', 2: 'Request', 3: 'BIST', 4: 'Sink_Capabilities', 15: 'Vendor_Defined' };
export function describeHeader(h: number): string {
  const n = (h >> 12) & 7, t = h & 0x1f;
  return (n ? DATA_NAMES[t] : MSG_NAMES[t]) ?? `${n ? 'Data' : 'Ctrl'} ${t}`;
}

/** Was der Labormodus aus den Netzteil-Angeboten nutzen kann: Festspannungen und PPS-Bereiche, Untergrenze 5 V (Software). */
export interface LabCaps {
  fixed: { mv: number; ma: number }[];
  pps: { minMv: number; maxMv: number; ma: number }[];
}
export function labCaps(caps: number[]): LabCaps | null {
  const c: LabCaps = { fixed: [], pps: [] };
  for (const p of caps) {
    const type = p >>> 30;
    if (type === 0) {
      const mv = ((p >> 10) & 0x3ff) * 50;
      if (mv >= 5000) c.fixed.push({ mv, ma: (p & 0x3ff) * 10 });
    } else if (type === 3 && ((p >> 28) & 3) === 0) {
      const minMv = Math.max(((p >> 8) & 0xff) * 100, 5000), maxMv = ((p >> 17) & 0xff) * 100;
      if (maxMv >= minMv) c.pps.push({ minMv, maxMv, ma: (p & 0x7f) * 50 });
    }
  }
  return c.fixed.length || c.pps.length ? c : null;
}
/** Größter Strom (mA), den das Netzteil bei dieser Spannung anbietet, oder null wenn die Spannung nicht möglich ist. */
export function labMaxCurrent(c: LabCaps, mv: number): number | null {
  let best: number | null = null;
  for (const f of c.fixed) if (f.mv === mv) best = Math.max(best ?? 0, f.ma);
  for (const r of c.pps) if (mv >= r.minMv && mv <= r.maxMv) best = Math.max(best ?? 0, r.ma);
  return best;
}
export function labDescribe(c: LabCaps): string {
  const parts = [
    ...(c.fixed.length ? [`fest: ${c.fixed.map((f) => f.mv / 1000).join(', ')} V`] : []),
    ...c.pps.map((r) => `PPS: ${r.minMv / 1000} – ${r.maxMv / 1000} V`),
  ];
  return `Möglich laut Netzteil: ${parts.join(' · ')}`;
}
