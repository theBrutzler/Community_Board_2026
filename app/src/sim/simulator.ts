// Simulator: spricht das Protokoll aus SCHNITTSTELLEN 4 wie der Master, ohne Hardware.
import { CMD, FLAG, KEYS, FrameParser, T, decode, enc, labCaps, labMaxCurrent, pdoFixed, pdoPps } from '../protocol';
import type { Transport } from '../transport';
import { crc32 } from '../slaveupdate';

const CAPS = location.search.includes('nocaps') ? [] : [pdoFixed(5000, 3000), pdoFixed(9000, 3000), pdoFixed(15000, 3000), pdoFixed(20000, 3000), pdoPps(3300, 11000, 3000)];
const LAB = labCaps(CAPS) ?? { fixed: [], pps: [{ minMv: 5000, maxMv: 20000, ma: 5000 }] };
const hdr = (n: number, type: number, id: number) => ((n << 12) | (id << 9) | (1 << 6) | (1 << 8) | type) & 0xffff;

export class SimTransport implements Transport {
  readonly name = 'Simulator';
  onData: (c: Uint8Array) => void = () => {};
  onClose: () => void = () => {};
  private parser = new FrameParser();
  private timers: number[] = [];
  private t0 = 0;
  private msgId = 0;
  private lab = false;
  private out = true;
  private uSet = 9000;
  private iSet = 3000;
  private authorized = true;
  private keys = 0; // gedrückte Tasten am Board (Bit n = Taste n, SCHNITTSTELLEN 4.5)
  /** Simulator mit ?unauth in der Adresse: startet unautorisiert, nach 8 s "Tastendruck am Board". */
  private ph = 0;
  private upd: { len: number; crc: number; buf: Uint8Array; next: number } | null = null;
  private mboot = false; // USB-Bootloader des Masters aktiv (4.7)
  private mupd: { len: number; crc: number; buf: Uint8Array; next: number } | null = null;
  private delay(ms: number) { return new Promise((r) => setTimeout(r, ms)); }

  async connect() {
    this.t0 = performance.now();
    if (location.search.includes('unauth')) {
      this.authorized = false;
      this.timers.push(window.setTimeout(() => { this.keys = 1 << KEYS.V_DN; this.emit(enc.key(this.keys, 0)); }, 6000));
      this.timers.push(window.setTimeout(() => { this.keys = 0; this.emit(enc.key(0, 0)); this.authorized = true; this.emit(enc.logText('Taste V- gedrückt: autorisiert')); this.emitStatus(); }, 7500));
    }
    this.emitStatus(); this.emit(enc.caps(CAPS));
    this.emit(enc.logText('Simulator gestartet'));
    this.logSetup();
    this.timers.push(window.setInterval(() => this.tickMeas(), 100));
    this.timers.push(window.setInterval(() => this.emit(this.debugFrame()), 1000));
    this.timers.push(window.setInterval(() => this.emitDisplay(), 300));
  }
  async disconnect() { this.timers.forEach(clearInterval); this.timers = []; this.onClose(); }

  private emit(f: Uint8Array) { queueMicrotask(() => {
    // absichtlich in 20-Byte-Stücken wie bei BLE
    for (let o = 0; o < f.length; o += 20) this.onData(f.slice(o, o + 20));
  }); }

  private flags() {
    return FLAG.SOURCE | FLAG.DEVICE | FLAG.CABLE_5A | (this.out ? FLAG.OUTPUT_ON : 0) |
      (this.lab ? FLAG.LAB : 0) | (this.authorized ? FLAG.AUTHORIZED : 0);
  }
  private emitStatus() {
    this.emit(enc.status({ flags: this.flags(), contract: this.lab && !LAB.fixed.some((f) => f.mv === this.uSet) ? 1 : 0, cu: this.uSet, ci: this.iSet, rssi: -58 }));
  }
  private tickMeas() {
    if (this.mboot) return; // im Bootloader keine Messwerte
    this.ph += 0.1;
    const i = this.out ? Math.max(0, Math.round(this.iSet * 0.4 * (1 + 0.25 * Math.sin(this.ph)))) : 0;
    const u = this.out ? Math.round(this.uSet - i * 0.03 + (Math.random() - 0.5) * 6) : 0;
    this.lastU = u; this.lastI = i;
    this.emit(enc.meas({ u, i, uSet: this.lab ? this.uSet : 0, iSet: this.lab ? this.iSet : 0 }));
  }
  private debugFrame() {
    const mk = (free: number, load: number, up: number) => {
      const b = new Uint8Array(16), dv = new DataView(b.buffer);
      dv.setUint16(0, free, true); dv.setUint16(2, 380, true); b[4] = load;
      dv.setUint32(8, up, true); return b;
    };
    const up = Math.floor((performance.now() - this.t0) / 1000);
    return enc.debug(mk(5200, 12 + Math.round(Math.random() * 4), up), mk(2600, 30 + Math.round(Math.random() * 8), up));
  }
  private lastI = 0; private lastU = 0;
  /** DISPLAY Format 2 (Werte) wie der Master: alle 300 ms, nur bei Änderung (force: nach Verbinden/GET_FULL_STATE). */
  private lastDisp = '';
  private emitDisplay(force = false) {
    if (this.mboot) return;
    const ma = this.lastI, mv = this.lastU;
    const f = enc.displayValues({ inaOk: true, lab: this.lab, bleConn: false, bleAuth: false, usb: true, outOn: this.out,
      mv, ma, mw: Math.round(mv * ma / 1000), uSet: this.lab ? this.uSet : 0, iSet: this.lab ? this.iSet : 0, rssi: 0, inaErr: 0, i2cErr: 0,
      cv: CAPS.length ? this.uSet : 0, ca: CAPS.length ? this.iSet : 0, cType: !CAPS.length ? 0 : this.lab && !LAB.fixed.some((f) => f.mv === this.uSet) ? 2 : 1 });
    const k = f.join(',');
    if (!force && k === this.lastDisp) return;
    this.lastDisp = k; this.emit(f);
  }
  private logSetup() {
    const t = () => Math.round(performance.now() - this.t0);
    const e = (port: number, dir: number, h: number, objs: number[] = []) =>
      this.emit(enc.pdlog({ port, timeMs: t(), dir, sop: 0, header: h, objects: objs }));
    e(0, 0, hdr(CAPS.length, 1, this.msgId++), CAPS);
    e(0, 1, hdr(1, 2, 0), [0x1304b12c]);
    e(0, 0, hdr(0, 3, 1));
    e(0, 0, hdr(0, 6, 2));
    e(1, 1, hdr(CAPS.length, 1, 0), CAPS);
  }

  /** Wirkung einer Taste wie am Board (SCHNITTSTELLEN 4.5). Gibt das ACK-Ergebnis zurück. */
  private pressKey(key: number, art: number): number {
    switch (key) {
      case KEYS.V_UP: case KEYS.V_DN: {
        if (!this.lab) return 2;
        const v = this.uSet + (key === KEYS.V_UP ? 100 : -100);
        if (v < 5000 || v > 20000) return 1;
        this.uSet = v; return 0;
      }
      case KEYS.I_UP: case KEYS.I_DN: {
        if (!this.lab) return 2;
        const i = this.iSet + (key === KEYS.I_UP ? 100 : -100);
        if (i < 100 || i > 5000) return 1;
        this.iSet = i; return 0;
      }
      case KEYS.LAB:
        if (art === 1) { // Langdruck: Labormodus ein/aus, Ausgang bleibt aus
          this.lab = !this.lab; this.out = false;
          if (this.lab) { this.uSet = 5000; this.iSet = 1000; }
          return 0;
        }
        return 2; // kurzer Druck: Ausgang ein/aus, heute ohne Funktion (wie am echten Master)
      default: return 2;
    }
  }

  /** Eingabe der App (Bytes), beantwortet CMD wie der Master. */
  async send(data: Uint8Array) {
    for (const f of this.parser.push(data)) {
      if (f.type !== T.CMD || f.data.length < 2) continue;
      const seq = f.data[0], cmd = f.data[1], dv = new DataView(f.data.buffer, f.data.byteOffset);
      let res = 0;
      const query = cmd === CMD.GET_FULL_STATE || cmd === CMD.GET_DEBUG; // Abfragen auch ohne Autorisierung (4.4)
      if (!this.authorized && !query) res = 3;
      else switch (cmd) {
        case CMD.SET_V: { const v = dv.getUint16(2, true); if (!this.lab) res = 2; else { const m = labMaxCurrent(LAB, v); if (m === null) res = 1; else { this.uSet = v; this.iSet = Math.min(this.iSet, m); } } break; }
        case CMD.SET_I: { const i = dv.getUint16(2, true); if (!this.lab) res = 2; else if (i < 100 || i > (labMaxCurrent(LAB, this.uSet) ?? 0)) res = 1; else this.iSet = i; break; }
        case CMD.OUTPUT_ON: if (!this.lab) res = 2; else this.out = true; break;
        case CMD.OUTPUT_OFF: this.out = false; break;
        case CMD.LAB_ENTER: this.lab = true; break;
        case CMD.LAB_EXIT: this.lab = false; break;
        case CMD.GET_FULL_STATE: if (this.mboot) { this.emit(enc.bootInfo({ version: 1, base: 0x4000, maxLen: 0x38000, valid: !this.mupd, block: 128 })); break; }
          this.emitStatus(); this.emit(enc.caps(CAPS)); this.emit(enc.key(this.keys, 0)); this.emitDisplay(true); break;
        case CMD.KEY: res = this.pressKey(f.data[2], f.data[3]); break;
        case CMD.GET_DEBUG: this.emit(this.debugFrame()); break;
        // USB-Bootloader des Masters (4.7). Im echten Board meldet sich dabei der COM-Port neu an, hier nicht.
        case CMD.MASTER_BOOT: this.lab = false; this.out = false; this.mboot = true; break;
        case CMD.MASTER_ERASE: { const len = dv.getUint32(2, true);
          if (!this.mboot || len === 0 || len % 4 || len > 0x38000) { res = 2; break; }
          this.mupd = { len, crc: dv.getUint32(6, true), buf: new Uint8Array(len).fill(0xff), next: 0 }; await this.delay(1500); break; }
        case CMD.MASTER_WRITE: { const off = dv.getUint32(2, true), d = f.data.subarray(6);
          if (!this.mupd || d.length < 4 || d.length > 128 || d.length % 4 || off + d.length > this.mupd.len || off > this.mupd.next) { res = 2; break; }
          this.mupd.buf.set(d, off); this.mupd.next = Math.max(this.mupd.next, off + d.length); await this.delay(2); break; }
        case CMD.MASTER_FINISH: if (!this.mupd) res = 2; else if (crc32(this.mupd.buf) !== this.mupd.crc) { res = 7; this.emit(enc.logText('Master-Update: CRC falsch')); } else this.mupd.next = -1; break;
        case CMD.MASTER_RUN: if (!this.mupd || this.mupd.next !== -1) res = 2; else { this.mupd = null; this.mboot = false; } break;
        // Slave-Update über den Master (4.6): prüft Reihenfolge, Offsets und CRC wie der echte Master
        case CMD.SLAVE_BOOT: this.lab = false; this.out = false; this.upd = { len: 0, crc: 0, buf: new Uint8Array(0), next: 0 }; this.emit(enc.logText('Slave im I2C-Bootloader')); await this.delay(300); break;
        case CMD.SLAVE_ERASE: { const len = dv.getUint32(2, true);
          if (!this.upd || len === 0 || len % 4 || len > 0x3a000) { res = 2; break; }
          this.upd = { len, crc: dv.getUint32(6, true), buf: new Uint8Array(len).fill(0xff), next: 0 }; await this.delay(800); break; }
        case CMD.SLAVE_WRITE: { const off = dv.getUint32(2, true), d = f.data.subarray(6);
          if (!this.upd || d.length < 4 || d.length > 64 || d.length % 4 || off + d.length > this.upd.len || off > this.upd.next) { res = 2; break; }
          this.upd.buf.set(d, off); this.upd.next = Math.max(this.upd.next, off + d.length); await this.delay(3); break; }
        case CMD.SLAVE_FINISH: if (!this.upd) res = 2; else if (crc32(this.upd.buf) !== this.upd.crc) { res = 5; this.emit(enc.logText('Slave-Update: Fehler 0x83 (CRC)')); } break;
        case CMD.SLAVE_RUN: if (!this.upd) res = 2; else { this.upd = null; setTimeout(() => this.emit(enc.logText('Slave gefunden (0x30), FW-Version 1 (Simulator)')), 300); } break;
        default: res = 2;
      }
      this.emit(enc.ack(seq, res));
      if (res === 0 && !this.mboot) this.emitStatus();
      void decode;
    }
  }
}
