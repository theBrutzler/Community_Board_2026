// Intel-HEX lesen (Datensätze 00, 01, 02, 03, 04, 05) und in ein Binärbild ab Adresse 0 umwandeln, Lücken mit 0xFF.
export interface HexImage { data: Uint8Array; min: number; max: number }

export function parseHex(text: string): HexImage {
  const parts: { addr: number; bytes: Uint8Array }[] = [];
  let base = 0, eof = false, min = Infinity, max = 0;
  text.split(/\r?\n/).forEach((raw, n) => {
    const line = raw.trim();
    if (!line || eof) return;
    if (line[0] !== ':' || line.length < 11 || line.length % 2 === 0) throw new Error(`HEX Zeile ${n + 1}: ungültig`);
    const b = Uint8Array.from(line.slice(1).match(/../g)!.map((h) => {
      const v = parseInt(h, 16); if (Number.isNaN(v)) throw new Error(`HEX Zeile ${n + 1}: kein Hex-Zeichen`); return v;
    }));
    const len = b[0];
    if (b.length !== len + 5) throw new Error(`HEX Zeile ${n + 1}: falsche Länge`);
    if (b.reduce((s, x) => (s + x) & 0xff, 0) !== 0) throw new Error(`HEX Zeile ${n + 1}: Prüfsumme falsch`);
    const type = b[3], d = b.subarray(4, 4 + len), off = (b[1] << 8) | b[2];
    switch (type) {
      case 0: { const a = base + off; parts.push({ addr: a, bytes: d.slice() }); min = Math.min(min, a); max = Math.max(max, a + len); break; }
      case 1: eof = true; break;
      case 2: base = ((d[0] << 8) | d[1]) * 16; break;
      case 4: base = ((d[0] << 8) | d[1]) * 0x10000; break;
      case 3: case 5: break; // Startadresse, für das Flashen ohne Bedeutung
      default: throw new Error(`HEX Zeile ${n + 1}: Satzart ${type} unbekannt`);
    }
  });
  if (!parts.length) throw new Error('HEX-Datei enthält keine Daten');
  if (max > 0x100000) throw new Error(`HEX-Adresse 0x${max.toString(16)} liegt außerhalb des Flashs`);
  const data = new Uint8Array(max).fill(0xff);
  for (const p of parts) data.set(p.bytes, p.addr);
  return { data, min, max };
}
