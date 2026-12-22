// Firmware-Update über CMD-Befehle des App-Protokolls (Web Serial an der Eingangsbuchse):
// - Slave über den Master (SCHNITTSTELLEN 4.6), Vorbild firmware/tools/slaveflash.py
// - Master über seinen USB-Bootloader (SCHNITTSTELLEN 4.7), Vorbild firmware/tools/masterflash.py
// Gemeinsamer Ablauf: ERASE(Länge, CRC-32) → WRITE(Offset, Block)* → FINISH → RUN. Das Umschalten in den
// Bootloader (SLAVE_BOOT bzw. MASTER_BOOT mit Neuanmeldung des COM-Ports) macht der Aufrufer bzw. slaveUpdate().
import { ACK_TEXT, CMD } from './protocol';

/** CRC-32 wie zlib.crc32 (Polynom 0xEDB88320, Init/Ende 0xFFFFFFFF). */
export function crc32(b: Uint8Array): number {
  let c = 0xffffffff;
  for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xedb88320 : c >>> 1; }
  return (c ^ 0xffffffff) >>> 0;
}

/** Image mit 0xFF auf ein Vielfaches von 4 auffüllen. */
export function pad4(b: Uint8Array): Uint8Array {
  const n = (b.length + 3) & ~3;
  if (n === b.length) return b;
  const o = new Uint8Array(n).fill(0xff); o.set(b); return o;
}

const le32 = (n: number) => [n & 0xff, (n >>> 8) & 0xff, (n >>> 16) & 0xff, (n >>> 24) & 0xff];

/** Sendet einen Befehl und wartet auf sein ACK. null = keine Antwort im Zeitlimit. */
export type CmdWait = (cmd: number, params: number[], timeoutMs: number) => Promise<number | null>;
export type FlashProgress = (step: string, done: number, total: number) => void;

export function need(r: number | null, what: string) {
  if (r !== 0) throw new Error(`${what}: ${r === null ? 'keine Antwort' : ACK_TEXT[r] ?? `Code ${r}`}`);
}

interface Plan {
  erase: number; write: number; finish: number; run: number; name: string;
  block: number; tErase: number; tWrite: number; tFinish: number; tRun: number; first: number; steps: number;
}

/** ERASE → WRITE* → FINISH → RUN (Schritte first … first+3 von steps). */
export async function cmdFlash(image: Uint8Array, cmd: CmdWait, p: Plan, progress: FlashProgress) {
  const img = pad4(image), n = (k: number) => `${p.first + k}/${p.steps}`;
  progress(`${n(0)} Löschen`, 0, img.length);
  need(await cmd(p.erase, [...le32(img.length), ...le32(crc32(img))], p.tErase), `${p.name}_ERASE`);
  for (let off = 0; off < img.length; off += p.block) {
    const part = [...le32(off), ...img.subarray(off, off + p.block)];
    let r: number | null = null;
    for (let t = 0; t < 3 && r !== 0; t++) r = await cmd(p.write, part, p.tWrite); // gleicher Block darf wiederholt werden
    need(r, `${p.name}_WRITE Offset ${off}`);
    progress(`${n(1)} Schreiben`, Math.min(off + p.block, img.length), img.length);
  }
  progress(`${n(2)} Prüfen (CRC)`, img.length, img.length);
  need(await cmd(p.finish, [], p.tFinish), `${p.name}_FINISH`);
  progress(`${n(3)} Starten`, img.length, img.length);
  need(await cmd(p.run, [], p.tRun), `${p.name}_RUN`);
}

export const SLAVE_CHUNK = 64;

/** Slave über den Master (4.6), 5 Schritte. */
export async function slaveUpdate(image: Uint8Array, cmd: CmdWait, progress: FlashProgress) {
  progress('1/5 Slave in den Bootloader', 0, image.length);
  need(await cmd(CMD.SLAVE_BOOT, [], 4000), 'SLAVE_BOOT');
  await cmdFlash(image, cmd, { name: 'SLAVE', erase: CMD.SLAVE_ERASE, write: CMD.SLAVE_WRITE, finish: CMD.SLAVE_FINISH, run: CMD.SLAVE_RUN,
    block: SLAVE_CHUNK, tErase: 15000, tWrite: 2000, tFinish: 3000, tRun: 3000, first: 2, steps: 5 }, progress);
}

/** Master über seinen USB-Bootloader (4.7), Schritte 2–5; Schritt 1 (Bootloader) macht der Aufrufer. */
export async function masterUpdate(image: Uint8Array, block: number, cmd: CmdWait, progress: FlashProgress) {
  await cmdFlash(image, cmd, { name: 'MASTER', erase: CMD.MASTER_ERASE, write: CMD.MASTER_WRITE, finish: CMD.MASTER_FINISH, run: CMD.MASTER_RUN,
    block, tErase: 20000, tWrite: 2000, tFinish: 5000, tRun: 3000, first: 2, steps: 5 }, progress);
}
