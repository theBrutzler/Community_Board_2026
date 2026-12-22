import assert from 'node:assert/strict';
import { ISP, keyChecksum, padToSector, parseResponse, pkt, xorData, xorKey } from './flasher';

// Paketaufbau gegen wchisp protocol.rs
assert.deepEqual([...pkt.erase(8)], [0xa4, 4, 0, 8, 0, 0, 0]);
assert.deepEqual([...pkt.readConfig()], [0xa7, 2, 0, 0x1f, 0]);
assert.deepEqual([...pkt.ispEnd()], [0xa2, 1, 0, 1]);
const id = pkt.identify();
assert.equal(id.length, 0x12 + 3 + 2 - 2 + 0); // 3 Kopf + 0x12 Daten = 21
assert.equal(id[1], 0x12); assert.equal(String.fromCharCode(...id.slice(5)), 'MCU ISP & WCH.CN');
const k = pkt.key(); assert.equal(k.length, 3 + 0x1e); assert.equal(k[1], 0x1e);
const p = pkt.data(ISP.PROGRAM, 0x38, 0x1c, new Uint8Array(56));
assert.deepEqual([...p.slice(0, 8)], [0xa5, 61, 0, 0x38, 0, 0, 0, 0x1c]);
assert.equal(p.length, 64);

// Schlüssel
const uid = Uint8Array.from([1, 2, 3, 4, 5, 6, 7, 8]);
const key = xorKey(uid, 0x72);
assert.equal(key[0], 36); assert.equal(key[7], 36 + 0x72);
assert.equal(keyChecksum(key), (36 * 8 + 0x72) & 255);
const d = Uint8Array.from([1, 2, 3, 4, 5, 6, 7, 8, 9]);
assert.deepEqual([...xorData(xorData(d, key), key)], [...d]);

// Antwort
assert.deepEqual([...parseResponse(Uint8Array.from([0xa1, 0, 2, 0, 0x72, 0x13]), 0xa1)], [0x72, 0x13]);
assert.throws(() => parseResponse(Uint8Array.from([0xa2, 0, 0, 0]), 0xa1));
assert.throws(() => parseResponse(Uint8Array.from([0xa1, 0, 5, 0, 1]), 0xa1));

// Sektor-Auffüllung
assert.equal(padToSector(new Uint8Array(1)).length, 1024);
assert.equal(padToSector(new Uint8Array(1024)).length, 1024);
console.log('flasher ok');
