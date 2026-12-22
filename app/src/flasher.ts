// WCH-ISP über WebUSB, abgeleitet aus wchisp (ch32-rs/wchisp: protocol.rs, flashing.rs, transport/usb.rs).
// Ziel: CH572 (device_type 0x13, chip_id 0x72, 240 KiB Code-Flash).
// Sicherheitsregel (Projekt): WRITE_CONFIG (0xA8) wird hier bewusst NICHT implementiert.

export const ISP = {
  IDENTIFY: 0xa1, ISP_END: 0xa2, ISP_KEY: 0xa3, ERASE: 0xa4, PROGRAM: 0xa5, VERIFY: 0xa6, READ_CONFIG: 0xa7,
} as const;

export const CH572 = { chipId: 0x72, deviceType: 0x13, flashSize: 245760, sector: 1024, chunk: 56 };
export const VID_PID = [{ vendorId: 0x4348, productId: 0x55e0 }, { vendorId: 0x1a86, productId: 0x55e0 }];
const CFG_MASK_ALL = 0x1f;

const u32le = (n: number) => [n & 255, (n >>> 8) & 255, (n >>> 16) & 255, (n >>> 24) & 255];

// ---- Paketbau (rein, testbar) ----
export const pkt = {
  identify: () => Uint8Array.from([ISP.IDENTIFY, 0x12, 0, 0, 0, ...new TextEncoder().encode('MCU ISP & WCH.CN')]),
  readConfig: () => Uint8Array.from([ISP.READ_CONFIG, 0x02, 0x00, CFG_MASK_ALL, 0x00]),
  /** Schlüssel-Seed: wie wchisp 30 Nullbytes. */
  key: () => Uint8Array.from([ISP.ISP_KEY, 0x1e, 0x00, ...new Array(0x1e).fill(0)]),
  erase: (sectors: number) => Uint8Array.from([ISP.ERASE, 0x04, 0x00, ...u32le(sectors)]),
  ispEnd: (reason = 1) => Uint8Array.from([ISP.ISP_END, 0x01, 0x00, reason]),
  /** Program/Verify: CMD, Länge u16, Adresse u32, Padding, XOR-Daten. */
  data: (cmd: number, address: number, padding: number, data: Uint8Array) => {
    const b = new Uint8Array(8 + data.length);
    b[0] = cmd; b[1] = (5 + data.length) & 255; b[2] = (5 + data.length) >> 8;
    b.set(u32le(address), 3); b[7] = padding; b.set(data, 8);
    return b;
  },
};

/** XOR-Schlüssel für Seed 0: Summe der 8 UID-Bytes in alle 8 Stellen, letzte Stelle + chip_id. */
export function xorKey(uid8: Uint8Array, chipId: number): Uint8Array {
  const s = uid8.slice(0, 8).reduce((a, x) => (a + x) & 255, 0);
  const k = new Uint8Array(8).fill(s);
  k[7] = (k[7] + chipId) & 255;
  return k;
}
export const keyChecksum = (k: Uint8Array) => k.reduce((a, x) => (a + x) & 255, 0);
export const xorData = (d: Uint8Array, k: Uint8Array) => d.map((x, i) => x ^ k[i % 8]);

export function parseResponse(raw: Uint8Array, cmd: number): Uint8Array {
  if (raw.length < 4 || raw[0] !== cmd) throw new Error('Unerwartete Antwort vom Bootloader');
  const len = raw[2] | (raw[3] << 8);
  if (raw.length - 4 !== len) throw new Error('Antwortlänge passt nicht');
  return raw.slice(4);
}

/** Bildet das Image auf Sektorgrenze ab (wie wchisp, mit 0 aufgefüllt). */
export function padToSector(img: Uint8Array): Uint8Array {
  const n = Math.ceil(img.length / CH572.sector) * CH572.sector;
  const out = new Uint8Array(n); out.set(img); return out;
}

export type Progress = (phase: string, done: number, total: number) => void;

const sleep = (ms: number) => new Promise((r) => setTimeout(r, ms));

export class WchIsp {
  private dev!: USBDevice;
  private uid = new Uint8Array(8);
  chipInfo = '';

  async connect() {
    this.dev = await navigator.usb.requestDevice({ filters: VID_PID });
    await this.dev.open();
    if (this.dev.configuration === null) await this.dev.selectConfiguration(1);
    await this.dev.claimInterface(0);

    const id = await this.xfer(pkt.identify(), ISP.IDENTIFY);
    if (id[0] !== CH572.chipId || id[1] !== CH572.deviceType)
      throw new Error(`Falscher Chip (id 0x${id[0].toString(16)}, Typ 0x${id[1].toString(16)}), erwartet CH572.`);
    const cfg = await this.xfer(pkt.readConfig(), ISP.READ_CONFIG);
    if (cfg.length < 26) throw new Error('Konfiguration zu kurz');
    this.uid = cfg.slice(18, 26);
    const u = (o: number) => this.uid[o] | (this.uid[o + 1] << 8);
    if (((u(0) + u(2) + u(4)) & 0xffff) !== u(6)) throw new Error('UID-Prüfsumme falsch');
    this.chipInfo = `CH572, Bootloader ${cfg[15]}.${cfg[16]}, UID ${[...this.uid].map((b) => b.toString(16).padStart(2, '0')).join('')}`;
  }

  private async xfer(req: Uint8Array, cmd: number, timeoutMs = 1000): Promise<Uint8Array> {
    const out = await this.dev.transferOut(2, req as BufferSource);
    if (out.status !== 'ok') throw new Error('USB-Senden fehlgeschlagen');
    const inn = await Promise.race([
      this.dev.transferIn(2, 64),
      sleep(timeoutMs).then(() => { throw new Error('Zeitüberschreitung (Bootloader antwortet nicht)'); }),
    ]);
    if (inn.status !== 'ok' || !inn.data) throw new Error('USB-Empfang fehlgeschlagen');
    return parseResponse(new Uint8Array(inn.data.buffer, inn.data.byteOffset, inn.data.byteLength), cmd);
  }

  /** Löschen, Schreiben, Prüfen, Reset. Konfigurationsbits bleiben unberührt. */
  async flash(image: Uint8Array, progress: Progress) {
    if (image.length === 0 || image.length > CH572.flashSize) throw new Error('Image-Größe unzulässig');
    const bin = padToSector(image);
    const key = xorKey(this.uid, CH572.chipId);

    const kr = await this.xfer(pkt.key(), ISP.ISP_KEY);
    if (kr[0] !== keyChecksum(key)) throw new Error('ISP-Schlüssel-Prüfsumme falsch');

    progress('Löschen', 0, 1);
    await this.xfer(pkt.erase(Math.floor(bin.length / CH572.sector) + 1), ISP.ERASE, 5000);
    await sleep(1000);

    const run = async (cmd: number, phase: string, timeout: number) => {
      for (let a = 0; a < bin.length; a += CH572.chunk) {
        const part = bin.subarray(a, a + CH572.chunk);
        const r = await this.xfer(pkt.data(cmd, a, Math.floor(Math.random() * 256), xorData(part, key)), cmd, timeout);
        if (cmd === ISP.VERIFY && r[0] !== 0) throw new Error(`Prüfung fehlgeschlagen bei 0x${a.toString(16)}`);
        progress(phase, Math.min(a + CH572.chunk, bin.length), bin.length);
      }
    };
    await run(ISP.PROGRAM, 'Schreiben', 1000);
    await this.xfer(pkt.data(ISP.PROGRAM, bin.length, 0, new Uint8Array()), ISP.PROGRAM, 1000); // Abschluss: leerer Schreibvorgang
    await sleep(500);
    await run(ISP.VERIFY, 'Prüfen', 1000);

    progress('Neustart', 1, 1);
    try { await this.xfer(pkt.ispEnd(1), ISP.ISP_END); } catch { /* Verbindung bricht beim Reset ab */ }
    try { await this.dev.close(); } catch { /* ignorieren */ }
  }
}

export async function sha256Hex(b: Uint8Array): Promise<string> {
  const h = new Uint8Array(await crypto.subtle.digest('SHA-256', b as BufferSource));
  return [...h].map((x) => x.toString(16).padStart(2, '0')).join('');
}
