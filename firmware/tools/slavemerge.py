"""Image zusammenbauen: Bootloader (ab 0) + Firmware (ab APP_BASE) -> out.bin und out.hex.
Fuer den Slave (I2C-Bootloader) und den Master (USB-Bootloader).

Aufruf: slavemerge.py boot.bin app.bin APP_BASE out.bin out.hex Name META_ADDR
Schreibt die Gueltigkeitsmarke {META_MAGIC, Laenge, CRC-32, ~Laenge} an META_ADDR mit ins Image (ohne sie bleibt der
Bootloader aktiv, siehe src/bootcfg.h). Prueft, dass Bootloader, Marke und Firmware sich nicht ueberschneiden. Die Firmware wird auf ein Vielfaches von 4 Byte mit 0xFF aufgefuellt
(Flash schreibt wortweise, die CRC im Bootloader rechnet ueber dieselbe Laenge).
"""
import struct
import sys
import zlib

META_MAGIC = 0x4B4F5746          # wie in master/src/bootcfg.h und slave/src/bootcfg.h


def ihex(segments):
    """segments: Liste (Adresse, Daten); Luecken werden in der HEX-Datei nicht belegt"""
    lines = []
    def rec(addr, typ, payload):
        b = [len(payload), (addr >> 8) & 0xFF, addr & 0xFF, typ] + list(payload)
        cs = (-sum(b)) & 0xFF
        lines.append(':' + ''.join('%02X' % x for x in b + [cs]))
    upper = -1
    for base, data in segments:
        off = 0
        while off < len(data):
            a = base + off
            n = min(16, len(data) - off, 0x10000 - (a & 0xFFFF))
            if (a >> 16) != upper:
                upper = a >> 16
                rec(0, 4, [(upper >> 8) & 0xFF, upper & 0xFF])
            rec(a & 0xFFFF, 0, data[off:off + n])
            off += n
    rec(0, 1, [])
    return '\n'.join(lines) + '\n'


def main():
    boot_p, app_p, base_s, out_bin, out_hex, label, meta_s = sys.argv[1:8]
    base, meta = int(base_s, 0), int(meta_s, 0)
    boot = open(boot_p, 'rb').read()
    app = open(app_p, 'rb').read()
    app += b'\xff' * ((-len(app)) % 4)
    open(app_p, 'wb').write(app)
    if len(boot) > min(base, meta):
        sys.exit('FEHLER: Bootloader %d B reicht in Marke oder Firmware' % len(boot))
    if meta < base and meta + 4096 > base:
        sys.exit('FEHLER: Marke ueberschneidet die Firmware')
    if meta >= base and base + len(app) > meta:
        sys.exit('FEHLER: Firmware %d B reicht in die Marke (0x%X)' % (len(app), meta))
    mark = struct.pack('<IIII', META_MAGIC, len(app), zlib.crc32(app) & 0xFFFFFFFF, len(app) ^ 0xFFFFFFFF)
    segs = sorted([(0, boot), (meta, mark), (base, app)])
    img = bytearray()
    for a, d in segs:
        img += b'\xff' * (a - len(img))
        img += d
    open(out_bin, 'wb').write(img)
    open(out_hex, 'w').write(ihex(segs))
    print(label + ': Bootloader %d B, Marke 0x%X, Firmware %d B ab 0x%X, gesamt %d B' % (len(boot), meta, len(app), base, len(img)))


if __name__ == '__main__':
    main()
