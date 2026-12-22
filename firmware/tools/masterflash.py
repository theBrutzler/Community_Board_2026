"""Master-Firmware ueber den USB-Bootloader flashen (virtueller COM-Port an der Eingangsbuchse, SCHNITTSTELLEN 4.7).
Dasselbe macht spaeter die Web-App per Web Serial.

Aufruf:  python tools/masterflash.py [COMx] [build/master_app.bin]
Voraussetzung: Auf dem Master ist einmal master.hex (USB-Bootloader + Firmware) ueber den Werks-Bootloader (Boot-Taste)
geflasht. logview.py darf nicht gleichzeitig laufen (COM-Port belegt).

Ablauf: GET_FULL_STATE (antwortet BOOT_INFO -> schon im Bootloader) | sonst MASTER_BOOT, COM-Port verschwindet und kommt
als "PD-Board Bootloader" mit gleicher VID/PID wieder -> MASTER_ERASE(len, crc) -> MASTER_WRITE(offset, 128 B)* ->
MASTER_FINISH -> MASTER_RUN. Faellt etwas aus, bleibt der Master im Bootloader (alte Firmware geloescht); einfach
neu starten. Die Rettung ueber den USB-Werks-Bootloader (Boot-Taste) bleibt immer.
"""
import os
import struct
import sys
import time
import zlib

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("pyserial fehlt: python -m pip install pyserial")

VID, PID = 0x1209, 0x0001
T_LOG, T_BOOT_INFO, T_CMD, T_ACK = 0x07, 0x09, 0x80, 0x81
C_GET_FULL_STATE, C_BOOT, C_ERASE, C_WRITE, C_FINISH, C_RUN = 0x07, 0x0F, 0x10, 0x11, 0x12, 0x13
ACK_TEXT = {0: "ok", 1: "Grenze", 2: "nicht erlaubt", 3: "nicht autorisiert", 6: "Flash-Fehler", 7: "CRC falsch"}


def crc8(data, crc=0):
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0x07) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def frame(typ, payload):
    body = bytes([typ, len(payload)]) + payload
    return b"\xA5" + body + bytes([crc8(body)])


class Link:
    def __init__(self, port):
        self.s = serial.Serial(port, 115200, timeout=0.005)   # kurz: jedes ACK sofort abholen (sonst ca. 50 ms je Block)
        self.buf = bytearray()
        self.seq = 0
        self.info = None

    def close(self):
        try:
            self.s.close()
        except Exception:
            pass

    def frames(self):
        self.buf += self.s.read(512)
        out = []
        while True:
            i = self.buf.find(b"\xA5")
            if i < 0:
                self.buf.clear()
                break
            del self.buf[:i]
            if len(self.buf) < 4:
                break
            n = self.buf[2]
            if len(self.buf) < 4 + n:
                break
            body = bytes(self.buf[1:3 + n])
            if crc8(body) == self.buf[3 + n]:
                out.append((body[0], body[2:]))
                del self.buf[:4 + n]
            else:
                del self.buf[:1]
        return out

    def cmd(self, c, params=b"", timeout=3.0, linger=0.0):
        """sendet CMD, liefert das ACK-Ergebnis (None = keine Antwort); merkt sich BOOT_INFO"""
        self.seq = (self.seq + 1) & 0xFF
        self.s.write(frame(T_CMD, bytes([self.seq, c]) + params))
        end = time.time() + timeout
        res = None
        while time.time() < end:
            for typ, p in self.frames():
                if typ == T_LOG:
                    print("  [Board] " + p.decode("utf-8", "replace"))
                elif typ == T_BOOT_INFO and len(p) >= 11:
                    self.info = struct.unpack("<BIIBB", p[:11])
                elif typ == T_ACK and len(p) >= 2 and p[0] == self.seq and res is None:
                    res = p[1]
                    end = min(end, time.time() + linger)       # kurz weiterlesen (BOOT_INFO kommt nach dem ACK)
        return res


def find_port():
    for p in serial.tools.list_ports.comports():
        if p.vid == VID and p.pid == PID:
            return p.device
    return None


def wait_port(timeout=8.0):
    end = time.time() + timeout
    while time.time() < end:
        p = find_port()
        if p:
            time.sleep(0.3)                                    # Treiber fertig laden lassen
            return p
        time.sleep(0.2)
    return None


def need(r, what):
    if r != 0:
        sys.exit("FEHLER bei %s: %s" % (what, "keine Antwort" if r is None else ACK_TEXT.get(r, "Code %d" % r)))


def main():
    args = sys.argv[1:]
    port = next((a for a in args if a.upper().startswith("COM") or a.startswith("/dev/")), None) or find_port()
    path = next((a for a in args if a.endswith(".bin")), None) or os.path.join(os.path.dirname(__file__), "..", "build", "master_app.bin")
    if not port:
        sys.exit("PD-Board (USB %04X:%04X) nicht gefunden. COM-Port angeben." % (VID, PID))
    img = open(path, "rb").read()
    img += b"\xff" * ((-len(img)) % 4)
    crc = zlib.crc32(img) & 0xFFFFFFFF
    print("Master-Firmware %s: %d B, CRC-32 %08X, Port %s" % (path, len(img), crc, port))

    link = Link(port)
    print("1/5 Bootloader ...")
    link.cmd(C_GET_FULL_STATE, timeout=1.5, linger=0.3)
    if link.info is None:                                      # laeuft die Firmware: Neustart in den Bootloader
        need(link.cmd(C_BOOT, timeout=2), "MASTER_BOOT")
        link.close()
        time.sleep(1.0)                                        # alter COM-Port verschwindet
        port = wait_port() or port
        link = Link(port)
        link.cmd(C_GET_FULL_STATE, timeout=2, linger=0.3)
        if link.info is None:
            sys.exit("FEHLER: Bootloader meldet sich nicht (Port %s)" % port)
    ver, base, size_max, valid, blk = link.info
    print("    Bootloader V%d, Firmware ab 0x%X, max. %d B, Block %d B, Firmware gueltig: %s" % (ver, base, size_max, blk, "ja" if valid else "nein"))
    if len(img) > size_max:
        sys.exit("FEHLER: Image zu gross")
    print("2/5 Loeschen ...")
    need(link.cmd(C_ERASE, struct.pack("<II", len(img), crc), timeout=20), "MASTER_ERASE")
    print("3/5 Schreiben ...")
    t0 = time.time()
    for off in range(0, len(img), blk):
        part = img[off:off + blk]
        r = None
        for _ in range(3):                                     # ohne ACK wiederholen; der Bootloader schreibt nie doppelt
            r = link.cmd(C_WRITE, struct.pack("<I", off) + part, timeout=2)
            if r == 0:
                break
        need(r, "MASTER_WRITE Offset %d" % off)
        if (off // blk) % 32 == 0 or off + blk >= len(img):
            print("\r    %d / %d B" % (min(off + blk, len(img)), len(img)), end="", flush=True)
    print("  (%.1f s)" % (time.time() - t0))
    print("4/5 Pruefen (CRC) ...")
    need(link.cmd(C_FINISH, timeout=5), "MASTER_FINISH")
    print("5/5 Starten ...")
    need(link.cmd(C_RUN, timeout=3), "MASTER_RUN")
    link.close()
    print("Fertig. Die Firmware startet, der COM-Port meldet sich neu (\"PD-Board Master\").")


if __name__ == "__main__":
    main()
