#!/usr/bin/env python3
"""Liest den USB-CDC-Port des Masters und zeigt die Rahmen des App-Protokolls (SCHNITTSTELLEN 4.2).

Aufruf:  python tools/logview.py            (sucht den Port ueber VID/PID)
         python tools/logview.py --display  (zeigt zusaetzlich jede DISPLAY-Seite als Zeile, sonst ausgeblendet)
         python tools/logview.py COM7       (Port fest angeben)
Rahmen:  0xA5 | Typ | Laenge | Nutzdaten | CRC-8 (Polynom 0x07, Start 0, ueber Typ, Laenge, Nutzdaten)
Ende mit Strg+C.
"""
import sys
import time

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("pyserial fehlt: python -m pip install pyserial")

VID, PID = 0x1209, 0x0001   # wie master/src/usb_cdc.h (Entwurf)
NAMES = {0x01: "MEAS", 0x02: "STATUS", 0x03: "SRC_CAPS", 0x04: "PD_LOG", 0x05: "DEBUG",
         0x06: "DISPLAY", 0x07: "LOG_TEXT", 0x80: "CMD", 0x81: "ACK"}


def crc8(data, crc=0):
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0x07) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def find_port():
    for p in serial.tools.list_ports.comports():
        if p.vid == VID and p.pid == PID:
            return p.device
    return None


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    show_display = "--display" in sys.argv
    port = args[0] if args else None
    while True:
        dev = port or find_port()
        if not dev:
            print("Warte auf PD-Board (USB %04X:%04X) ..." % (VID, PID))
            time.sleep(2)
            continue
        try:
            with serial.Serial(dev, 115200, timeout=0.2) as s:
                print("Verbunden mit %s" % dev)
                buf = bytearray()
                last_meas = 0.0
                while True:
                    buf += s.read(256)
                    while True:
                        i = buf.find(0xA5)
                        if i < 0:
                            buf.clear()
                            break
                        del buf[:i]
                        if len(buf) < 4 or len(buf) < 4 + buf[2]:
                            break
                        typ, ln = buf[1], buf[2]
                        payload, crc = bytes(buf[3:3 + ln]), buf[3 + ln]
                        if crc8(bytes([typ, ln]) + payload) != crc:
                            del buf[:1]          # kein gueltiger Rahmen, naechstes 0xA5 suchen
                            continue
                        del buf[:4 + ln]
                        ts = time.strftime("%H:%M:%S")
                        if typ == 0x07:
                            print("%s  %s" % (ts, payload.decode("utf-8", "replace")))
                        elif typ == 0x01 and ln >= 8:
                            # MEAS kommt mit ca. 4 Hz, hoechstens einmal pro Sekunde anzeigen
                            now = time.time()
                            if now - last_meas >= 1.0:
                                last_meas = now
                                u, i = payload[0] | payload[1] << 8, payload[2] | payload[3] << 8
                                print("%s  [MEAS] U = %.3f V  I = %.3f A" % (ts, u / 1000, i / 1000))
                        elif typ == 0x06:
                            # DISPLAY: Format 1, Offset u16, 128 Byte je Seite. Standard: ausblenden (kommt bei jeder Aenderung)
                            if show_display and ln >= 3 and payload[0] == 1:
                                off = payload[1] | payload[2] << 8
                                print("%s  [DISPLAY] Seite %d (%d Byte)" % (ts, off // 128, ln - 3))
                        elif typ == 0x08 and ln >= 2:
                            names = ["V+", "V-", "I+", "I-", "LABOR"]
                            dn = [n for b, n in enumerate(names) if payload[0] & (1 << b)]
                            lg = [n for b, n in enumerate(names) if payload[1] & (1 << b)]
                            print("%s  [KEY] gedrueckt: %s  Langdruck: %s" % (ts, ", ".join(dn) or "-", ", ".join(lg) or "-"))
                        elif typ == 0x02 and ln >= 8:
                            fl = payload[0] | payload[1] << 8
                            names = ["Netzteil", "Geraet", "Kabel 5A", "Ausgang an", "Labor", "Strombegr.", "autorisiert"]
                            on = [n for b, n in enumerate(names) if fl & (1 << b)]
                            print("%s  [STATUS] Flags 0x%04x: %s  RSSI %d" % (ts, fl, ", ".join(on) or "-", payload[7] - 256 if payload[7] > 127 else payload[7]))
                        else:
                            print("%s  [%s] %s" % (ts, NAMES.get(typ, "0x%02X" % typ), payload.hex(" ")))
        except serial.SerialException as e:
            print("Port weg (%s), neuer Versuch ..." % e)
            time.sleep(1)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
