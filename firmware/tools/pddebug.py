"""PD-Fehlersuche: liest die Debug-Bruecke (Slave an der Ausgangsbuchse) oder den Master selbst und zeigt Log-Zeilen,
PD-Mitschnitt und Source_Capabilities. Alles wird zusaetzlich in build/pddebug.log angehaengt.

Vorbereitung:  make -C slave dbg   und   make -C master dbg
  python tools/slaveflash.py build/slave_dbg_app.bin     (Master am PC)
  python tools/masterflash.py build/master_dbg_app.bin
Dann: Ausgangsbuchse an den PC, Netzteil an die Eingangsbuchse, und
  python tools/pddebug.py [COMx]      (Ende mit Strg+C)
"""
import os
import sys
import time

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("pyserial fehlt: python -m pip install pyserial")

VID, PID = 0x1209, 0x0001
CTRL = {1: "GoodCRC", 2: "GotoMin", 3: "Accept", 4: "Reject", 5: "Ping", 6: "PS_RDY", 7: "Get_Source_Cap",
        8: "Get_Sink_Cap", 9: "DR_Swap", 10: "PR_Swap", 11: "VCONN_Swap", 12: "Wait", 13: "Soft_Reset",
        16: "Not_Supported"}
DATA = {1: "Source_Capabilities", 2: "Request", 3: "BIST", 4: "Sink_Capabilities", 15: "Vendor_Defined"}


def crc8(data):
    crc = 0
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0x07) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def pdo(o):
    kind = o >> 30
    if kind == 0:
        return "fest %.2f V %.2f A" % (((o >> 10) & 0x3FF) * 0.05, (o & 0x3FF) * 0.01)
    if kind == 3 and (o >> 28) & 3 == 0:
        return "PPS %.1f-%.1f V %.2f A" % (((o >> 8) & 0xFF) * 0.1, ((o >> 17) & 0xFF) * 0.1, (o & 0x7F) * 0.05)
    return "PDO 0x%08X" % o


def text(typ, d):
    if typ == 0x07:
        return d.decode("latin1")
    if typ == 0x03:
        return "SRC_CAPS: " + ("keine" if not d or not d[0] else
                              ", ".join(pdo(int.from_bytes(d[1 + 4 * i:5 + 4 * i], "little")) for i in range(d[0])))
    if typ == 0x04 and len(d) >= 9:
        t = int.from_bytes(d[1:5], "little")
        n, h = d[6], int.from_bytes(d[7:9], "little")
        name = (DATA if n else CTRL).get(h & 0x1F, "Typ %d" % (h & 0x1F))
        objs = " ".join("%08X" % int.from_bytes(d[9 + 4 * i:13 + 4 * i], "little") for i in range(n))
        return "PD %8d ms %s %-5s %-19s id=%d hdr=%04X %s" % (
            t, "TX" if d[5] & 0x80 else "RX", ("SOP", "SOP'", "SOP''", "?")[min(d[5] & 0x7F, 3)], name, (h >> 9) & 7, h, objs)
    return None


def find_port():
    ports = [p.device for p in serial.tools.list_ports.comports() if p.vid == VID and p.pid == PID]
    if len(ports) > 1:
        sys.exit("Mehrere Ports (%s): bitte den der Bruecke angeben, z. B. python tools/pddebug.py COM8" % ", ".join(ports))
    return ports[0] if ports else None


def main():
    args = sys.argv[1:]
    port = next((a for a in args if a.upper().startswith("COM") or a.startswith("/dev/")), None) or find_port()
    if not port:
        sys.exit("Kein Port gefunden. Ausgangsbuchse am PC? Slave mit slave_dbg_app.bin geflasht?")
    log = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "pddebug.log")
    buf = bytearray()
    with serial.Serial(port, 115200, timeout=0.05) as s, open(log, "a", encoding="utf-8") as f:
        f.write("--- %s %s ---\n" % (time.strftime("%d.%m. %H:%M:%S"), port))
        print("Lese %s, Mitschnitt in %s" % (port, os.path.normpath(log)))
        while True:
            buf += s.read(512)
            while len(buf) >= 4:
                if buf[0] != 0xA5:
                    del buf[0]
                    continue
                n = buf[2]
                if len(buf) < n + 4:
                    break
                if crc8(buf[1:3 + n]) != buf[3 + n]:
                    del buf[0]
                    continue
                line = text(buf[1], bytes(buf[3:3 + n]))
                del buf[:n + 4]
                if line:
                    line = time.strftime("%H:%M:%S ") + line
                    print(line)
                    f.write(line + "\n")
                    f.flush()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
