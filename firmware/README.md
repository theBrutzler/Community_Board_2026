# Firmware – USB-PD-Lernboard (2× CH572D)

Firmware für ein günstiges Bastel- und Lernboard mit zwei WCH CH572D, das zwischen einem USB-C-Netzteil und einem Verbraucher sitzt. Es ist ein einstellbares PD-Labornetzteil (5–20 V, SPR und PPS, bis 5 A) und ein PD-Vermittler. Der **PD-Stack ist selbst geschrieben** (kein PD-Chip): Empfang über den internen Komparator, Timer-Capture und DMA, Senden per GPIO.

> **Stand:** Master und Slave laufen am Board, Verhandlung mit Netzteil und Handy funktioniert. Ein Teil (Kabel-E-Marker/VCONN, Strombegrenzung im Labormodus) ist noch offen, siehe `CLAUDE.md` → „Offene Punkte“.

## Aufbau

```
firmware/
  pdlib/     PD-Bibliothek: 4b5b, CRC32, BMC, Bitübertragung, GoodCRC (gemeinsam für Master und Slave)
  master/    Eingangsport: PD-Senke, USB-CDC, Bluetooth (BLE), OLED, Tasten, I2C-Master, App-Protokoll, Tamaguino
  slave/     Ausgangsport: PD-Quelle („virtuelles Netzteil“), I2C-Slave mit Registertabelle, Lastschalter, Summer
  tools/     Flash-, Log- und Testwerkzeuge (Python)
  build/     Ausgabe (nicht im Repository): .hex/.bin und manifest.json
```

| Controller | Rolle | Besonderheiten |
| --- | --- | --- |
| Master | PD-Senke am Eingang, Bedienung, Bluetooth, USB | USB-Bootloader ab 0x0000, Firmware ab 0x4000 |
| Slave | PD-Quelle am Ausgang, I2C-Slave 0x30 | I2C-Bootloader ab 0x0000, Firmware ab 0x2000 |

Beide Controller teilen sich einen I2C-Bus (OLED, INA226, XL9535). Der Master fragt den Slave etwa alle 10 ms ab, es gibt keine Interrupt-Leitung. Die Schnittstellen (Registertabelle, Handshake, App-Protokoll, BLE-UUIDs) stehen in `../docs/SCHNITTSTELLEN.md`.

## Funktionen

- **Senke (Master):** liest Source_Capabilities, fordert Festspannung oder PPS nach Sollwert an, hält PPS am Leben.
- **Netzteilsimulation (Slave + Master):** Der Slave bietet am Ausgang eine Teilmenge der Angebote des Eingangsnetzteils an. Fordert ein Gerät an, handelt der Master die Spannung oben aus und der Slave bestätigt mit PS_RDY.
- **Labormodus:** Sollwerte für Spannung und Strom per Taste oder App, Ausgang nur bewusst einschaltbar.
- **Bluetooth** (nur Master): Web-App per Web Bluetooth, neue Verbindung erst nach Tastendruck am Board autorisiert.
- **USB-CDC** am Master: Log und App-Protokoll (Web Serial).
- **Update ohne Programmiergerät:** Master per USB-Bootloader, Slave über den Master (I2C-Bootloader). Beide abbruchfest.
- **Tamaguino** als Gimmick (V+ und V− gleichzeitig halten).

## Bauen

Voraussetzungen (Windows, Linux geht auch): `make`, `riscv-none-elf-gcc` (xPack, getestet mit 15.2) und Python 3 im `PATH`.

```sh
make              # beide Images und build/manifest.json
make master       # nur Master
make slave        # nur Slave
make clean
```

Ausgabe in `build/`:

| Datei | Zweck |
| --- | --- |
| `master.hex` / `master.bin` | Bootloader + Firmware, **einmal** per Werks-Bootloader (Boot-Taste) flashen |
| `master_app.bin` | nur Firmware, für Updates per Web Serial / `tools/masterflash.py` |
| `slave.hex` / `slave.bin` | Bootloader + Firmware, einmal per USB (Boot-Taste, Ausgangsbuchse) flashen |
| `slave_app.bin` | nur Firmware, für Updates über den Master |
| `manifest.json` | Beschreibung der Images für die Web-App |

Zusätzliche Ziele: `make -C master diag` (Hardware-Diagnoseprogramm), `make -C master dbg` und `make -C slave dbg` (PD-Fehlersuche mit Debug-Brücke, nur bei Bedarf), `make TAMA=0` (ohne Tamaguino).

## Flashen

1. **Erstes Mal** (Werks-Bootloader): Boot-Taste halten, USB anstecken, `build/master.hex` bzw. `build/slave.hex` mit [wchisp](https://github.com/ch32-rs/wchisp) oder WCHISPStudio schreiben. In WCHISPStudio die Option „RST as manual reset input pin“ **abwählen** (PA8 ist eine normale Taste bzw. Slave-Pin).
2. **Danach nur noch per Update:**

```sh
python tools/masterflash.py [COMx] [build/master_app.bin]   # USB am Eingang
python tools/slaveflash.py  [COMx] [build/slave_app.bin]    # über den Master
```

Fällt ein Update aus, bleibt der jeweilige Bootloader erreichbar. Der Werks-Bootloader per Boot-Taste ist immer die Rettung.

## Log und Test

```sh
python tools/logview.py            # LOG_TEXT, MEAS, STATUS usw. vom Master (USB-CDC)
python tools/pdtest/run.py         # PD-Kodierer/Dekoder am PC testen
python tools/boottest/run.py       # Bootloader gegen simuliertes Flash, Stromausfall bei jeder Operation
```

Hängt ein Netzteil am Eingang, ist der USB-Anschluss belegt. Das Log kommt dann über Bluetooth in die Web-App.

## Hinweise zum Code

- Toolchain ist das WCH-SDK (Auszug in `master/vendor/wch`, Apache 2.0, eine Änderung in `core_riscv.h`), kein ch32fun mehr. Der geschlossene WCH-BLE-Stack liegt als Bibliothek bei.
- TMOS-Ereignisse kurz halten (unter ca. 10 ms), keine weiteren TMOS-Tasks anmelden, neue Aufgaben in bestehende hängen.
- Flash-Worte zwischen zwei Löschungen nie zweimal programmieren.
- RAM ist knapp (12 KB). Siehe `RAM-BUDGET.md`; Start-Code und Puffer teilen sich Speicher (`LATE_RAM`, Tamaguino-Overlay).
- Konfigurationsbits nie so setzen, dass Bootloader oder Reset abgeschaltet werden.
- Aufgaben, Stand und offene Punkte: `CLAUDE.md`. Machbarkeit der Funktionen: `MACHBARKEIT.md`.

## Lizenz

Noch nicht festgelegt. Beachten:
- Der Tamaguino-Port (`master/src/tama/`) stammt aus einem GPL-3.0-Projekt. Zusammen mit der geschlossenen WCH-BLE-Bibliothek im selben Image ist das **vor einer Veröffentlichung zu klären** (oder Tamaguino per `make TAMA=0` weglassen).
- WCH-SDK-Auszug: Apache 2.0.
