// Vergleicht das aus Werten gezeichnete Bild mit echten DISPLAY-Rohdaten (Format 1) des Masters vom 03.12.2026.
import assert from 'node:assert/strict';
import { renderValues, fmtMilli, type DisplayValues } from './oled';
import { FrameParser, decode, enc } from './protocol';

const hex = (s: string) => Uint8Array.from(s.match(/../g)!.map((x) => parseInt(x, 16)));
// Seite 6 aus dem Bluetooth-Log (553.50 s), Text "BT -41 USB an"
const page6 = hex('417f7f49497f36000007437f7f43070000000000000000000008080808080800181c16537f7f50000040427f7f40400000000000000000003f7f4040407f3f000022674d59732200417f7f49497f36000000000000000000207454543c784000047c7804047c7800000000000000000000000000000000000000000000000000');
const base: DisplayValues = { inaOk: true, lab: false, bleConn: true, bleAuth: true, usb: true, outOn: false,
  mv: 21, ma: 0, mw: 0, uSet: 0, iSet: 0, rssi: -41, inaErr: 0, i2cErr: 0, cv: 0, ca: 0, cType: 0 };
assert.deepEqual(renderValues(base).subarray(768, 896), page6);

// Seite 5 aus dem Log (559.24 s), Labormodus "LABOR 5.0V 1.0A"
assert.deepEqual(renderValues({ ...base, lab: true, uSet: 5000, iSet: 1000 }).subarray(640, 768), hex('417f7f41406070007c7e0b090b7e7c00417f7f49497f36003e7f4141417f3e00417f7f09197f660000000000000000002f6f4949497931000000006060000000003e7f41417f3e00071f3860381f070000000000000000000040427f7f4040000000006060000000003e7f41417f3e007c7e0b090b7e7c000000000000000000'));

assert.equal(fmtMilli(5000, 1), '5.0');
assert.equal(fmtMilli(12345, 2), '12.34'); // abgeschnitten, nicht gerundet
assert.equal(fmtMilli(-1234, 3), '-1.234');
assert.equal(fmtMilli(21, 2), '0.02');

// Format 2 kodieren und dekodieren
const v: DisplayValues = { ...base, lab: true, outOn: true, mv: 19876, ma: -1234, mw: 98765, uSet: 20000, iSet: 5000, rssi: -90, inaErr: -3, i2cErr: 7, cv: 9000, ca: 2000, cType: 2 };
const f = new FrameParser().push(enc.displayValues(v));
assert.equal(f[0].data.length, 23);
assert.deepEqual(decode(f[0]), { kind: 'display', v: { format: 2, v } });
console.log('oled ok');

// CRC-32 wie zlib, Auffüllen auf 4
import { crc32, pad4 } from './slaveupdate';
assert.equal(crc32(new TextEncoder().encode('123456789')), 0xcbf43926);
assert.deepEqual([...pad4(Uint8Array.of(1, 2, 3, 4, 5))], [1, 2, 3, 4, 5, 0xff, 0xff, 0xff]);
console.log('crc32 ok');

// Intel-HEX: master.hex muss genau master.bin ergeben (nur wenn der Firmware-Build vorliegt)
import { parseHex } from './ihex';
import { existsSync, readFileSync } from 'node:fs';
for (const n of ['master', 'slave']) {
  const h = `../firmware/build/${n}.hex`, b = `../firmware/build/${n}.bin`;
  if (!existsSync(h) || !existsSync(b)) continue;
  const img = parseHex(readFileSync(h, 'utf8'));
  assert.deepEqual(img.data, new Uint8Array(readFileSync(b)), `${n}.hex ≠ ${n}.bin`);
  console.log(`ihex ${n} ok (${img.data.length} B)`);
}
assert.throws(() => parseHex(':0400000000000000FF\n'), /Prüfsumme/);

// BOOT_INFO (4.7)
{
  const bi = { version: 1, base: 0x4000, maxLen: 0x38000, valid: true, block: 128 };
  const fr = new FrameParser().push(enc.bootInfo(bi));
  assert.equal(fr[0].data.length, 11);
  assert.deepEqual(decode(fr[0]), { kind: 'bootinfo', v: bi });
  console.log('bootinfo ok');
}

// Vertrag in Zeile 6 (11.12.2026), Texte wie renderPage() case 5 in master/src/ui.c
import { pageText } from './oled';
assert.equal(pageText({ ...base, cv: 9000, ca: 2000, cType: 1 }, 5), 'Fest 9.0V 2.0A');
assert.equal(pageText({ ...base, cv: 9050, ca: 3000, cType: 2 }, 5), 'PPS 9.0V 3.0A'); // abgeschnitten
assert.equal(pageText({ ...base, cType: 0 }, 5), 'Vertrag: --');
assert.equal(pageText({ ...base, lab: true, uSet: 5000, iSet: 1000, cv: 9000, ca: 2000, cType: 1 }, 5), 'LABOR 5.0V 1.0A'); // Labor hat Vorrang
// Alter 18-Byte-Rahmen bleibt lesbar: Vertrag 0
{
  const old = enc.displayValues(base).slice(0, 3 + 18); const raw = Uint8Array.from(old);
  raw[2] = 18; // Länge
  const crcFix = (await import('./protocol')).crc8;
  const body = raw.slice(1, 3 + 18); const fr = new FrameParser().push(Uint8Array.from([0xa5, ...body, crcFix(body)]));
  const m = decode(fr[0]); assert.equal(m.kind === 'display' && m.v.format === 2 && m.v.v.cType, 0);
}
console.log('vertrag ok');
