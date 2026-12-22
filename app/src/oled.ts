// Zeichnet das OLED-Bild (128x64, SSD1306-Seitenaufbau) aus den Werten des DISPLAY-Rahmens Format 2.
// Genaue Nachbildung von renderPage() in firmware/master/src/ui.c und Oled_Text/Oled_TextBig in oled.c.
// Ändert die Firmware ihre Anzeige, muss diese Datei mitgezogen werden (Änderungsanfrage 04.12.2026).
import { FONT8X8 } from './font8x8';

export interface DisplayValues {
  inaOk: boolean; lab: boolean; bleConn: boolean; bleAuth: boolean; usb: boolean; outOn: boolean;
  mv: number; ma: number; mw: number; uSet: number; iSet: number; rssi: number; inaErr: number; i2cErr: number;
  /** Vertrag am Eingang (Format 2, 23 Byte, seit 11.12.2026): mV, mA, Art 0 keiner / 1 Fest / 2 PPS. Fehlt bei 18-Byte-Rahmen. */
  cv: number; ca: number; cType: number;
}

const W = 128;

function glyph(c: string): readonly number[] {
  let u = c.charCodeAt(0);
  if (u < 0x20 || u > 0x7f) u = 0x3f; // '?'
  return FONT8X8[u - 0x20];
}

/** Text 8x8 ab Spalte x in eine Seite (wie Oled_Text). */
function text(buf: Uint8Array, x: number, s: string) {
  for (const ch of s) {
    if (x > W - 8) break;
    const g = glyph(ch);
    for (let i = 0; i < 8; i++) buf[x++] = g[i];
  }
}

function stretch(nib: number) {
  let r = 0;
  for (let i = 0; i < 4; i++) if (nib & (1 << i)) r |= 3 << (2 * i);
  return r;
}

/** Text 16x16, half 0 = obere, 1 = untere Hälfte (wie Oled_TextBig). */
function textBig(buf: Uint8Array, x: number, s: string, half: number) {
  for (const ch of s) {
    if (x > W - 16) break;
    const g = glyph(ch);
    for (let i = 0; i < 8; i++) {
      const v = stretch(half ? g[i] >> 4 : g[i] & 0x0f);
      buf[x++] = v; buf[x++] = v;
    }
  }
}

/** "12.34" aus Tausendsteln, dec Nachkommastellen, abgeschnitten (wie fmtMilli). */
export function fmtMilli(milli: number, dec: number) {
  const neg = milli < 0, a = Math.abs(Math.trunc(milli));
  const fp = a % 1000;
  let s = (neg ? '-' : '') + Math.floor(a / 1000) + '.';
  for (const d of [100, 10, 1].slice(0, dec)) s += Math.floor(fp / d) % 10;
  return s;
}

/** Text der Seite p (0..7), Seiten 0–3 sind große Schrift über zwei Seiten. */
export function pageText(v: DisplayValues, p: number): string {
  switch (p) {
    case 0: case 1: return v.inaOk ? fmtMilli(v.mv, 2) + 'V' : '--.--V';
    case 2: case 3: return v.inaOk ? fmtMilli(v.ma, 3) + 'A' : '-.---A';
    case 4: return 'P ' + (v.inaOk ? fmtMilli(v.mw, 2) + ' W' : '--');
    case 5:
      if (v.lab) return `LABOR ${fmtMilli(v.uSet, 1)}V ${fmtMilli(v.iSet, 1)}A`;
      return v.cType ? `${v.cType === 2 ? 'PPS ' : 'Fest '}${fmtMilli(v.cv, 1)}V ${fmtMilli(v.ca, 1)}A` : 'Vertrag: --';
    case 6: return v.bleConn && !v.bleAuth ? 'BT: U- druecken!' : `BT ${v.bleConn ? String(v.rssi) : 'aus'} USB ${v.usb ? 'an' : 'aus'}`;
    default:
      if (!v.inaOk) return 'INA Fehler ' + v.inaErr;
      if (v.i2cErr) return 'I2C-Fehler ' + v.i2cErr;
      return v.outOn ? 'AUSGANG AN' : 'bereit';
  }
}

/** Ganzes Bild (1024 Byte, 8 Seiten zu 128 Byte, Bit 0 oben). */
export function renderValues(v: DisplayValues): Uint8Array {
  const fb = new Uint8Array(1024);
  for (let p = 0; p < 8; p++) {
    const buf = fb.subarray(p * W, p * W + W);
    if (p < 4) textBig(buf, 0, pageText(v, p), p & 1);
    else text(buf, 0, pageText(v, p));
  }
  return fb;
}
