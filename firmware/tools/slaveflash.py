"""Slave-Firmware ueber den Master flashen (USB-CDC am Eingang -> Master -> I2C -> I2C-Bootloader des Slaves).

Aufruf:  python tools/slaveflash.py [COMx] [build/slave_app.bin]
Voraussetzung: Auf dem Slave ist einmal slave.hex (Bootloader + Firmware) ueber USB geflasht worden, der Master laeuft
mit einer Firmware, die die CMD SLAVE_* kennt. logview.py darf nicht gleichzeitig laufen (COM-Port belegt).

Ablauf (SCHNITTSTELLEN 4.3, Entwurf): SLAVE_BOOT -> SLAVE_ERASE(len, crc) -> SLAVE_WRITE(offset, 64 B)* ->
SLAVE_FINISH -> SLAVE_RUN. Jeder Befehl wartet auf sein ACK. Faellt etwas aus, bleibt der Slave im I2C-Bootloader
(alte Firmware ist dann geloescht); einfach neu starten. Die Rettung ueber den USB-Werks-Bootloader bleibt immer.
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
T_CMD, T_ACK, T_LOG = 0x80, 0x81, 0x07
C_BOOT, C_ERASE, C_WRITE, C_FINISH, C_RUN = 0x0A, 0x0B, 0x0C, 0x0D, 0x0E
ACK_TEXT = {0: "ok", 1: "Grenze", 2: "nicht erlaubt", 3: "nicht autorisiert", 4: "Slave antwortet nicht", 5: "Slave meldet Fehler"}
CHUNK = 64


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
        self.s = serial.Serial(port, 115200, timeout=0.05)
        self.buf = bytearray()
        self.seq = 0

    def frames(self):
        """liefert empfangene Rahmen (typ, payload)"""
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

    def cmd(self, c, params=b"", timeout=3.0):
        self.seq = (self.seq + 1) & 0xFF
        self.s.write(frame(T_CMD, bytes([self.seq, c]) + params))
        end = time.time() + timeout
        while time.time() < end:
            for typ, p in self.frames():
                if typ == T_LOG:
                    print("  [Board] " + p.decode("utf-8", "replace"))
                elif typ == T_ACK and len(p) >= 2 and p[0] == self.seq:
                    return p[1]
        return None


def find_port():
    for p in serial.tools.list_ports.comports():
        if p.vid == VID and p.pid == PID:
            return p.device
    return None


def need(r, what):
    if r != 0:
        sys.exit("FEHLER bei %s: %s" % (what, "keine Antwort vom Master" if r is None else ACK_TEXT.get(r, "Code %d" % r)))


def main():
    args = sys.argv[1:]
    port = next((a for a in args if a.upper().startswith("COM") or a.startswith("/dev/")), None) or find_port()
    path = next((a for a in args if a.endswith(".bin")), None) or os.path.join(os.path.dirname(__file__), "..", "build", "slave_app.bin")
    if not port:
        sys.exit("PD-Board (USB %04X:%04X) nicht gefunden. COM-Port angeben." % (VID, PID))
    img = open(path, "rb").read()
    img += b"\xff" * ((-len(img)) % 4)
    crc = zlib.crc32(img) & 0xFFFFFFFF
    print("Slave-Firmware %s: %d B, CRC-32 %08X, Port %s" % (path, len(img), crc, port))

    link = Link(port)
    print("1/5 Slave in den Bootloader ...")
    need(link.cmd(C_BOOT, timeout=4), "SLAVE_BOOT")
    print("2/5 Loeschen ...")
    need(link.cmd(C_ERASE, struct.pack("<II", len(img), crc), timeout=15), "SLAVE_ERASE")
    print("3/5 Schreiben ...")
    t0 = time.time()
    for off in range(0, len(img), CHUNK):
        part = img[off:off + CHUNK]
        r = None
        for _ in range(3):                                   # bei fehlendem ACK wiederholen (gleicher Block, gleicher Offset)
            r = link.cmd(C_WRITE, struct.pack("<I", off) + part, timeout=2)
            if r == 0:
                break
        need(r, "SLAVE_WRITE Offset %d" % off)
        print("\r    %d / %d B" % (min(off + CHUNK, len(img)), len(img)), end="", flush=True)
    print("  (%.1f s)" % (time.time() - t0))
    print("4/5 Pruefen (CRC) ...")
    need(link.cmd(C_FINISH, timeout=3), "SLAVE_FINISH")
    print("5/5 Starten ...")
    need(link.cmd(C_RUN, timeout=3), "SLAVE_RUN")
    t = time.time() + 2
    while time.time() < t:                                   # Meldung "Slave gefunden ... FW-Version" abwarten
        for typ, p in link.frames():
            if typ == T_LOG:
                print("  [Board] " + p.decode("utf-8", "replace"))
    print("Fertig.")


if __name__ == "__main__":
    main()
