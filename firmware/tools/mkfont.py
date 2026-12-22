# Erzeugt master/src/font8x8.h aus ch32fun/extralibs/font_8x8.h. Aufruf aus firmware/: python tools/mkfont.py
import re
src=open('ch32fun/extralibs/font_8x8.h',encoding='latin-1').read()
vals=[int(x,16) for x in re.findall(r'0x([0-9a-fA-F]{2}),',src)]
assert len(vals)>=256*8, len(vals)
out=['// 8x8-Schrift, Zeichen 0x20..0x7F, spaltenweise fuer SSD1306 (Bit 0 = oberste Zeile).',
     '// Erzeugt aus ch32fun/extralibs/font_8x8.h (cpi2fnt, VGA-Zeichensatz) durch Transponieren.',
     '#ifndef FONT8X8_H','#define FONT8X8_H','// Geaendert: V (0x56) spitzer als im VGA-Original (sonst wie U), 0 (0x30) ohne Mittelpunkt und schmaler als O.','#include <stdint.h>','static const uint8_t font8x8[96][8] = {']
OVR={ord('V'):[0xC6,0xC6,0xC6,0x6C,0x6C,0x38,0x10,0x00],  # VGA-V sieht auf dem OLED wie U aus
     ord('0'):[0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00]}  # Null ohne Mittelpunkt (wirkte in 0.000 wie ein Streifen), schmaler als O
for c in range(32,128):
    rows=OVR.get(c, vals[c*8:c*8+8])
    cols=[]
    for x in range(8):
        b=0
        for r in range(8):
            if rows[r]>>(7-x)&1: b|=1<<r
        cols.append(b)
    out.append('    {'+', '.join('0x%02X'%b for b in cols)+'},  // 0x%02X'%c)
out+=['};','#endif','']
open('master/src/font8x8.h','w').write('\n'.join(out))
print('ok')
