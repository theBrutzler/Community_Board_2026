import { FrameParser, enc, decode, crc8 } from './protocol';
import assert from 'node:assert/strict';

assert.equal(crc8([0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39]), 0xf4); // CRC-8 Check-Wert

const p = new FrameParser();
const a = enc.meas({ u: 9012, i: 1500, uSet: 9000, iSet: 3000 });
const b = enc.ack(7, 3);
const stream = new Uint8Array([0x00, 0xff, ...a, ...b]);
const out = [];
for (const byte of stream) out.push(...p.push(Uint8Array.of(byte))); // Byteweise zerteilt
assert.equal(out.length, 2);
assert.deepEqual(decode(out[0]), { kind: 'meas', v: { u: 9012, i: 1500, uSet: 9000, iSet: 3000 } });
assert.deepEqual(decode(out[1]), { kind: 'ack', v: { seq: 7, result: 3 } });

// Defekter CRC wird übersprungen, danach Resync
const bad = Uint8Array.from(a); bad[bad.length - 1] ^= 1;
const r = new FrameParser().push(new Uint8Array([...bad, ...b]));
assert.equal(r.length, 1);
// Unbekannter Typ stürzt nicht ab
assert.equal(decode({ type: 0x55, data: new Uint8Array() }).kind, 'unknown');
console.log('protocol ok');

// KEY-Rahmen und CMD KEY (SCHNITTSTELLEN 4.5)
{
  const p2 = new FrameParser();
  const k = p2.push(enc.key(0b00010, 0b00010));
  assert.deepEqual(decode(k[0]), { kind: 'key', v: { state: 2, long: 2 } });
  assert.deepEqual([...enc.cmdKey(9, 4, 1)].slice(0, 7), [0xa5, 0x80, 4, 9, 0x09, 4, 1]);
  console.log('key ok');
}
