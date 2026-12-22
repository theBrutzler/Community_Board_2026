// Holt die Firmware-Images aus firmware/build/ (nur lesend) nach app/public/firmware/ (SCHNITTSTELLEN 5).
// Übernimmt manifest.json der Firmware und alle darin genannten Dateien (bin und hex), ergänzt je Image das Baudatum
// (Änderungszeit der Datei). Prüft Größe und SHA-256, damit die App nie ein Image anbietet, das nicht zum Manifest passt.
// Aufruf: npm run fw  (läuft auch automatisch bei npm run dev/build, siehe vite.config.ts)
import { createHash } from 'node:crypto';
import { copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
export const SRC = resolve(here, '../../firmware/build');
export const DST = resolve(here, '../public/firmware');

/** Kopiert, wenn sich etwas geändert hat. Gibt eine kurze Meldung zurück. */
export function copyFirmware() {
  const mf = join(SRC, 'manifest.json');
  if (!existsSync(mf)) return `kein ${mf}`;
  const src = JSON.parse(readFileSync(mf, 'utf8'));
  mkdirSync(DST, { recursive: true });
  const images = [], keep = new Set(['manifest.json']), notes = [];
  for (const img of src.images ?? []) {
    const bin = join(SRC, img.file);
    if (!existsSync(bin)) { notes.push(`${img.file} fehlt`); continue; }
    const data = readFileSync(bin);
    const sha = createHash('sha256').update(data).digest('hex');
    if (data.length !== img.size || sha !== img.sha256) { notes.push(`${img.file} passt nicht zum Manifest (Größe/SHA-256), übersprungen`); continue; }
    const out = { ...img, date: statSync(bin).mtime.toISOString() };
    for (const f of [img.file, img.hex]) {
      if (!f || !existsSync(join(SRC, f))) { if (f === img.hex) out.hex = null; continue; }
      const d = join(DST, f);
      if (!existsSync(d) || statSync(d).size !== statSync(join(SRC, f)).size || !readFileSync(d).equals(readFileSync(join(SRC, f)))) copyFileSync(join(SRC, f), d);
      keep.add(f);
    }
    images.push(out);
  }
  for (const f of readdirSync(DST)) if (!keep.has(f)) rmSync(join(DST, f)); // alte Images entfernen
  const text = JSON.stringify({ images, notes }, null, 2) + '\n';
  const dm = join(DST, 'manifest.json');
  if (!existsSync(dm) || readFileSync(dm, 'utf8') !== text) writeFileSync(dm, text);
  return `${images.length} Images` + (notes.length ? ` (${notes.join('; ')})` : '');
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) console.log('Firmware:', copyFirmware());
