# Firmware – USB-PD-Lernboard (2× CH572D)

Firmware für ein günstiges Bastel- und Lernboard mit zwei WCH CH572D, das zwischen einem USB-C-Netzteil und einem Verbraucher sitzt. Es ist ein einstellbares PD-Labornetzteil (5–20 V, SPR und PPS, bis 5 A) und ein PD-Vermittler. Der **PD-Stack ist selbst geschrieben** (kein PD-Chip): Empfang über den internen Komparator, Timer-Capture und DMA, Senden per GPIO.

> **Stand:** Master und Slave laufen am Board, Verhandlung mit Netzteil und Handy funktioniert. Ein Teil (Kabel-E-Marker/VCONN, Strombegrenzung im Labormodus) ist noch offen, siehe `CLAUDE.md` → „Offene Punkte“.

<p align="center"><img src="bilder/oled_labor.png" alt="OLED im Labormodus: 8.97 V, 0.981 A, LABOR 9.0 V 3.0 A" width="400"></p>
<p align="center"><sub>Das OLED im Labormodus (gezeichnet vom Display-Emulator der App, der dieselbe Routine wie <code>master/src/ui.c</code> nachbildet)</sub></p>

## Aufbau

```
firmware/
  pdlib/     PD-Bibliothek: 4b5b, CRC32, BMC, Bitübertragung, GoodCRC (gemeinsam für Master und Slave)
  master/    Eingangsport: PD-Senke, USB-CDC, Bluetooth (BLE), OLED, Tasten, I2C-Master, App-Protokoll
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
- **Tamaguino** (optional, nicht im Standard-Build): Spiel-Port für den Eigengebrauch, siehe Lizenz.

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

Zusätzliche Ziele: `make -C master diag` (Hardware-Diagnoseprogramm), `make -C master dbg` und `make -C slave dbg` (PD-Fehlersuche mit Debug-Brücke, nur bei Bedarf), `make TAMA=1` (mit Tamaguino, nur für den Eigengebrauch, Image nicht weitergeben).

## Eigene Bootloader

Beide Controller haben einen **selbst geschriebenen Bootloader** vor der eigentlichen Firmware. Damit lassen sich Master und Slave über ein einziges USB-Kabel an der Eingangsbuchse aktualisieren: ohne Boot-Taste, ohne Zadig-Treiber, direkt aus der Web-App oder mit einem Python-Skript. Der Werks-Bootloader im ROM des CH572 (Boot-Taste) bleibt unberührt und ist immer die Rettung.

```mermaid
flowchart LR
    PC["PC / Web-App<br/>Web Serial oder Python"] -->|"USB-CDC<br/>(virtueller COM-Port)"| MB
    subgraph Master["Master-CH572"]
        MB["USB-Bootloader<br/>0x0000"] -.->|startet| MF["Master-Firmware<br/>0x4000"]
    end
    MF -->|"I2C 0x30<br/>Register 0x90–0x9F"| SB
    subgraph Slave["Slave-CH572"]
        SB["I2C-Bootloader<br/>0x0000"] -.->|startet| SF["Slave-Firmware<br/>0x2000"]
    end
```

| | Master: USB-Serial-Bootloader | Slave: USB-Serial → I2C-Bootloader |
| --- | --- | --- |
| Quelle | [`master/boot/boot.c`](master/boot/boot.c), [`startup_boot.S`](master/boot/startup_boot.S) | [`slave/boot/boot.c`](slave/boot/boot.c), [`startup_boot.S`](slave/boot/startup_boot.S) |
| Weg | PC → USB-CDC → Bootloader des Masters | PC → USB-CDC → Master-Firmware → I2C → Bootloader des Slaves |
| Flash | Bootloader ab 0x0000 (max. 12 KB), Firmware ab 0x4000 (max. 224 KB) | Bootloader ab 0x0000 (max. 8 KB), Firmware ab 0x2000 (max. 64 KB) |
| Gültigkeitsmarke | 16 Byte an 0x3000 | 16 Byte an 0x12000 |
| Protokoll | App-Rahmen `0xA5 Typ Länge Daten CRC-8`, CMD 0x0F/0x10–0x13, BOOT_INFO | CMD 0x0A–0x0E an den Master, der schreibt Register 0x90–0x9F des Slaves |
| Block | 128 Byte je WRITE | 64 Byte je WRITE, Pufferstand wird nach jedem Block geprüft |
| Dauer | ca. 6,4 s für die Master-Firmware | ca. 5 s für die Slave-Firmware |
| Lebenszeichen | USB-Gerät „PD-Board Bootloader“ (gleiche VID/PID 1209:0001) | zwei hohe Pieptöne = Bootloader, ein tiefer = Firmware läuft |
| PC-Werkzeug | `python tools/masterflash.py [COMx] [Image]` | `python tools/slaveflash.py [COMx] [Image]` |

### Ablauf eines Updates

```mermaid
sequenceDiagram
    participant A as App / Skript
    participant B as Bootloader
    A->>B: GET_FULL_STATE
    B-->>A: BOOT_INFO (sonst erst MASTER_BOOT bzw. SLAVE_BOOT)
    A->>B: ERASE (Länge, CRC-32)
    Note over B: löscht zuerst die Gültigkeitsmarke
    loop ganzes Image
        A->>B: WRITE (Offset, Daten)
        B-->>A: ACK (Flash mit Puffer verglichen)
    end
    A->>B: FINISH
    Note over B: CRC über das Flash, Block 0 schreiben,<br/>Gültigkeitsmarke zuletzt
    A->>B: RUN
    Note over B: Software-Reset in die neue Firmware
```

### Warum er nicht kaputtgehen kann

- **Entscheidung direkt nach dem Reset:** Der eigene Startcode (`startup_boot.S`) prüft im Machine-Mode, ob eine Marke „im Bootloader bleiben“ gesetzt ist oder die Gültigkeitsmarke fehlt. Nur wenn beides passt, springt er in die Firmware.
- **Abbruchfest:** ERASE löscht zuerst die Gültigkeitsmarke, FINISH schreibt sie als Letztes, nach der CRC-Prüfung über das ganze Flash. Fällt mittendrin der Strom aus oder wird das Kabel gezogen, bleibt der Controller im Bootloader, das Update wird einfach neu gestartet.
- **Erster Block zuletzt:** Block 0 bleibt bis FINISH im RAM.
- **Jedes Flash-Wort nur einmal:** Zwischen zwei Löschungen wird kein Wort doppelt programmiert. Das verträgt das CH572-Flash nicht (am Board gelernt). Ein wiederholter Block nach verlorenem ACK wird nur verglichen.
- **Geprüft am PC:** `python tools/boottest/run.py` lässt den echten `boot.c` gegen ein simuliertes Flash laufen und schaltet bei jeder einzelnen Flash-Operation einmal den Strom ab.

Die vollständige Beschreibung von Befehlen, Registern und Zeitlimits steht in [`../docs/SCHNITTSTELLEN.md`](../docs/SCHNITTSTELLEN.md), Abschnitte 2.2 (I2C-Bootloader), 4.6 (Slave-Update) und 4.7 (Master-Bootloader).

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
- **Tamaguino ist nicht Teil des Builds** (Standard `TAMA=0`). Der Port (`master/src/tama/`) stammt aus einem GPL-3.0-Projekt und darf nicht zusammen mit der geschlossenen WCH-BLE-Bibliothek in einem weitergegebenen Image stecken. `make TAMA=1` nur für den Eigengebrauch.
- WCH-SDK-Auszug: Apache 2.0.
