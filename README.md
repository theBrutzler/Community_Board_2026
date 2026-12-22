# USB-PD-Lernboard

**Ein günstiges Bastel- und Lernboard für USB Power Delivery – mit zwei WCH CH572D, selbst geschriebenem PD-Stack, Labornetzteil-Modus, Bluetooth, Web-App und 3D-gedrucktem Gehäuse.**

![Status](https://img.shields.io/badge/Status-l%C3%A4uft%20am%20Board-brightgreen)
![MCU](https://img.shields.io/badge/MCU-2%C3%97%20WCH%20CH572D-blue)
![USB PD](https://img.shields.io/badge/USB%20PD-SPR%20%2B%20PPS%2C%205%E2%80%9320%20V-green)
![Platine](https://img.shields.io/badge/Platine-70%C3%9750%20mm%2C%204%20Lagen-lightgrey)
![KiCad](https://img.shields.io/badge/KiCad-10-314cb6)

<p align="center"><img src="gehaeuse/bilder/geraet_komplett.png" alt="Das komplette Gerät im Gehäuse mit Laborbuchsen" width="720"></p>

Das Board sitzt zwischen einem USB-C-Netzteil und einem Verbraucher. Es verhandelt mit dem Netzteil, spielt dem angeschlossenen Gerät ein eigenes, „virtuelles“ Netzteil vor und zeigt dabei jede PD-Nachricht an. Im Labormodus wird es zum einstellbaren Netzteil mit 5–20 V.

Das Besondere: Es gibt **keinen fertigen PD-Controller-Chip**. Die komplette Kommunikation auf den CC-Leitungen – BMC-Kodierung, 4b5b, CRC, GoodCRC-Timing, Policy Engine – läuft in Software auf zwei Mikrocontrollern für je rund 20 Cent. Genau das macht das Board zum Lernobjekt: Jede Schicht des Protokolls lässt sich verstehen, verändern und mit dem Oszilloskop nachmessen.

## Ansichten

### Das Gerät

| Explosionsansicht | Platine auf der Bodenplatte | Rückseite mit Laborbuchsen und USB-C-Ausgang |
| --- | --- | --- |
| ![Explosionsansicht: Aufsatz, Deckel, Platine, Bodenplatte](gehaeuse/bilder/geraet_explosion.png) | ![Platine ohne Deckel](gehaeuse/bilder/geraet_offen.png) | ![Rückseite](gehaeuse/bilder/geraet_hinten.png) |

Drei Druckteile, keine Schrauben: Deckel, Bodenplatte und ein Aufsatz oben rechts, wahlweise mit zwei 4-mm-Laborbuchsen oder flach. Die Labortaster lassen sich von oben und von vorne drücken. Mehr in der [Gehäuse-README](gehaeuse/README.md).

### Die Platine

![Bestückte Platine in 3D](hardware/bilder/platine_3d.png)

| Oberseite | Unterseite |
| --- | --- |
| ![Platine oben](hardware/bilder/platine_oben.png) | ![Platine unten](hardware/bilder/platine_unten.png) |

Links der USB-C-Eingang (Netzteil), rechts der Ausgang (Gerät). Oben links die Leiterbahnantenne über dem Master, in der Mitte das OLED, darunter die drei Bedientaster und an der Vorderkante die fünf seitlichen Labortaster. Schaltplan und Layout im Detail in der [Hardware-README](hardware/README.md).

### Die Web-App

![Web-App Live-Ansicht](app/bilder/live.jpg)

---

## Funktionen

- **PD-Vermittler:** Eingang als Senke beim Netzteil, Ausgang als Quelle für das Gerät, mit voller Sicht auf beide Seiten
- **Virtuelles Netzteil:** Das Gerät am Ausgang bekommt die Angebote des echten Netzteils, seine Anfrage wird oben weiterverhandelt
- **Labornetzteil:** 5–20 V über Festspannungen und PPS, Sollwerte per Taste oder App, Ausgang über USB-C oder zwei 4-mm-Laborbuchsen im Gehäuse
- **Messung:** Spannung, Strom und Leistung über einen INA226 (High-Side, 5-mΩ-Shunt)
- **PD-Mitschnitt:** alle Nachrichten zwischen Netzteil, Board und Gerät, live in der App
- **OLED 0,96":** alle wichtigen Werte auf einer Seite – die App zeigt dasselbe Bild
- **Web-App** für Android und PC über Web Bluetooth oder USB (Web Serial), mit Simulator und Firmware-Update im Browser
- **Eigene Bootloader:** Master per USB-Serial, Slave per USB-Serial → I2C über den Master, beide abbruchfest, Updates ohne Programmiergerät und ohne Boot-Taste
- **Schutz:** Lastschalter mit Hardware-Abschaltung bei Überstrom (INA226-Alarm im Latch), CC-Schutz gegen Kurzschluss zu VBUS
- **Zum Basteln gedacht:** zwei frei programmierbare RISC-V-Controller, Testpunkte, Taster, LEDs, Summer

## Eckdaten

| | |
| --- | --- |
| Spannung | 5–20 V (SPR + PPS) |
| Strom | bis 5 A (mit passendem Kabel) |
| Controller | 2 × WCH CH572D (RISC-V, 100 MHz, QFN20, 12 KB RAM) |
| CC-Empfang | interner Komparator hinter Teiler 1:2, Timer-Capture mit DMA |
| CC-Senden | 74LVC125, ca. 1,1 V bei ca. 50 Ω |
| Leistungspfad | 2 × AO4435 gegeneinander, Shunt 5 mΩ, INA226 |
| Versorgung | aus beiden VBUS, TPS54202 (28-V-Buck) auf 3,3 V, SY7088-Boost für VCONN |
| Bedienung | OLED 0,96", 3 Bedientaster, 5 Labortaster seitlich, 4 LEDs, Summer |
| Funk | Bluetooth LE (Master, Leiterbahnantenne) |
| Platine | 70 × 50 mm, 4 Lagen, JLCPCB-Bestückung |
| Software | WCH-SDK (Auszug), xPack-RISC-V-GCC, eigene Bootloader |

---

## Architektur

```mermaid
flowchart LR
    NT["USB-C-Netzteil"] -->|VBUS / CC| IN["USB-C Eingang"]
    IN --> M["Master-CH572<br/>PD-Senke · Display · Tasten<br/>Bluetooth · USB"]
    IN --> LS["Lastschalter<br/>+ INA226"]
    LS --> OUT["USB-C Ausgang<br/>+ Laborbuchsen"]
    OUT --> S["Slave-CH572<br/>PD-Quelle · virtuelles Netzteil"]
    OUT -->|VBUS / CC| G["Gerät / Verbraucher"]

    M <-->|I2C| S
    M <-->|I2C| X["XL9535<br/>Expander"]
    M <-->|I2C| D["OLED"]
    M <-->|I2C| LS
    S -->|LS_EN| LS
    M -.->|BLE / USB| APP["Web-App"]
```

| Baustein | Aufgabe |
| --- | --- |
| **Master-CH572 (Eingang)** | PD-Senke beim Netzteil, I2C-Master, Display, Tasten, Bluetooth, USB-CDC zur App |
| **Slave-CH572 (Ausgang)** | PD-Quelle, virtuelles Netzteil, I2C-Slave (0x30) mit Registertabelle, Lastschalter, Summer |
| **Gemeinsamer I2C-Bus** | Master, Slave, OLED (0x3C), INA226 (0x40), XL9535 (0x20) – der Master fragt den Slave alle 10 ms ab |
| **Versorgung** | Schottky aus beiden VBUS → Buck auf 3,3 V, Boost auf 5 V für VCONN |

### Das virtuelle Netzteil

Der Slave bietet dem Gerät nur an, was das echte Netzteil auch kann. Fordert das Gerät eine Spannung an, bestätigt der Slave sofort und meldet „fertig“ erst, wenn das Netzteil oben wirklich umgeschaltet hat:

```mermaid
sequenceDiagram
    participant G as Gerät
    participant S as Slave
    participant M as Master
    participant N as Netzteil
    G->>S: Request (z. B. 9 V)
    S->>G: Accept
    Note over S: EVENT.NEW_REQUEST
    M->>S: Polling (≤ 10 ms)
    M->>N: Request 9 V
    N->>M: Accept
    N->>M: PS_RDY
    M->>S: CMD = TRANSITION_DONE
    S->>G: PS_RDY
```

### Firmware-Schichten

```
Anwendung        Display, Tasten, App-Protokoll | Registertabelle, Lastschalter
Policy Engine    Senke (Master)                 | Quelle (Slave)
─────────────────────────────────────────────────────────────────── pdlib
Type-C           Anstecken, Steckrichtung, Rp / Rd / VCONN
Protokoll        GoodCRC ≤ 195 µs, Message-ID, Retry           ┐ Interrupt,
Bitübertragung   Komparator → Timer-Capture → DMA, BMC, 4b5b   ┘ höchste Priorität
```

Die unteren drei Schichten sind eine gemeinsame Bibliothek (`firmware/pdlib/`) für beide Controller.

### Eigene Bootloader

Beide Controller haben einen selbst geschriebenen, abbruchfesten Bootloader. Ein USB-Kabel an der Eingangsbuchse reicht für Updates von **beiden** Controllern, ohne Boot-Taste und ohne Treiber:

```mermaid
flowchart LR
    PC["Web-App oder<br/>Python-Skript"] -->|USB-Serial| MB["Master<br/>USB-Bootloader"]
    PC -->|USB-Serial| MF["Master-Firmware"]
    MF -->|I2C| SB["Slave<br/>I2C-Bootloader"]
```

- **Master:** USB-Serial-Bootloader (USB-CDC, gleiches Rahmenformat wie die App) ab 0x0000, Firmware ab 0x4000.
- **Slave:** Die Master-Firmware reicht die Daten von USB-Serial über I2C an den Bootloader des Slaves weiter (ab 0x0000, Firmware ab 0x2000).
- **Abbruchfest:** Gültigkeitsmarke wird zuerst gelöscht und zuletzt geschrieben, jedes Flash-Wort nur einmal programmiert. Fällt der Strom mitten im Update aus, startet der Bootloader und das Update läuft einfach noch einmal.

Details, Speicheraufteilung und Ablauf in der [Firmware-README](firmware/README.md#eigene-bootloader).

---

## Repository

| Ordner | Inhalt | Mehr |
| --- | --- | --- |
| [`hardware/`](hardware) | KiCad-10-Projekt (7 Schaltplanblätter, 4-Lagen-Platine), Bibliothek, BOM, Schaltplan als PDF | [README](hardware/README.md) |
| [`firmware/`](firmware) | `pdlib/` (gemeinsam), `master/`, `slave/`, Bootloader, Python-Werkzeuge | [README](firmware/README.md) |
| [`app/`](app) | Web-App (Vite + TypeScript, Web Bluetooth, Web Serial, WebUSB, Simulator) | [README](app/README.md) |
| [`gehaeuse/`](gehaeuse) | 3D-druckbares Gehäuse (build123d), fertige STL/3MF | [README](gehaeuse/README.md) |
| [`docs/`](docs) | [`SCHNITTSTELLEN.md`](docs/SCHNITTSTELLEN.md): Pins, Netze, Registertabelle, App-Protokoll | |

Alles, was zwei Bereiche verbindet, steht verbindlich in **[docs/SCHNITTSTELLEN.md](docs/SCHNITTSTELLEN.md)**. Hardware, Firmware, App und Gehäuse ließen sich so unabhängig voneinander entwickeln.

## Loslegen

1. **Platine bestellen:** KiCad-Projekt öffnen, Fertigungsdaten mit dem Fabrication Toolkit erzeugen und bei JLCPCB bestellen. Hinweise zur Bestellung in der [Hardware-README](hardware/README.md#fertigung).
2. **Firmware bauen:** `make` in `firmware/` (braucht `riscv-none-elf-gcc`, `make`, Python 3). Ergebnis in `firmware/build/`.
3. **Einmal flashen:** Boot-Taste halten, USB-C anstecken, `master.hex` über die **Eingangsbuchse** und `slave.hex` über die **Ausgangsbuchse** schreiben ([wchisp](https://github.com/ch32-rs/wchisp), WCHISPStudio oder die Web-App per WebUSB). Unter Windows braucht der Bootloader den WinUSB-Treiber (Zadig).
4. **Web-App starten:** `npm install` und `npm run dev` in `app/`, dann Chrome oder Edge öffnen. Ohne Board geht es mit dem **Simulator**.
5. **Gehäuse drucken:** Deckel, Bodenplatte und einen Aufsatz aus `gehaeuse/out/`, ohne Stützen.

Danach kommen Updates für beide Controller einfach über die App (USB-Verbindung), ohne Boot-Taste.

| Live | Angebote | Mitschnitt |
| --- | --- | --- |
| ![Live](app/bilder/live.jpg) | ![Angebote](app/bilder/angebote.jpg) | ![Mitschnitt](app/bilder/mitschnitt.jpg) |

---

## Sicherheit

> [!WARNING]
> Das Board kann bis zu **20 V und 5 A** ausgeben. Die Laborbuchsen bzw. Lötlöcher J3 führen auch im normalen PD-Betrieb die ausgehandelte Spannung. Prüfe vor dem Anschließen, ob dein Verbraucher die eingestellte Spannung verträgt.

- Der Labormodus lässt sich nur bewusst aktivieren und zeigt deutlich **LABOR** im Display.
- Der Ausgang wird erst nach Bestätigung eingeschaltet.
- Bei Überstrom schaltet der INA226 den Lastschalter direkt in Hardware ab, unabhängig von der Firmware.
- Eine neue Bluetooth-Verbindung darf erst steuern, nachdem am Board die Taste V− gedrückt wurde.

## Stand

Das Board läuft: PD-Verhandlung mit echten Netzteilen (Fest und PPS), virtuelles Netzteil mit einem Handy am Ausgang, Labormodus, Bluetooth, App und Updates über USB sind am Board geprüft.

- [x] Konzept, Architektur und Schnittstellen
- [x] Schaltplan, Bauteilauswahl, 4-Lagen-Layout, Fertigung bei JLCPCB
- [x] Selbsttest der CC-Kette (Komparator, Pulsbreiten, Sendestufe)
- [x] PD-Senke: Angebote lesen, Festspannung und PPS nach Sollwert
- [x] Virtuelles Netzteil (Slave als Quelle, Master verhandelt oben)
- [x] Web-App mit Simulator, Display-Emulator und Firmware-Update
- [x] Eigene abbruchfeste Bootloader: Master per USB-Serial, Slave per USB-Serial → I2C
- [x] Labormodus
- [x] Gehäuse
- [ ] Kabel-E-Marker lesen (VCONN)
- [ ] Aktive Strombegrenzung im Labormodus (die LED „CL“ zeigt bisher nur an, dass der Sollstrom erreicht ist)

Die erste Bestellung (11/2026) wurde wegen eines Feldfehlers in der BOM falsch bestückt. Die Projektdateien sind korrigiert, die Tauschliste für die vorhandenen Boards liegt in [`hardware/umbau/`](hardware/umbau/umbau_anleitung.html).

## Danksagung

- [nanoCH57x](https://github.com/wuxx/nanoCH57x) von MuseLab – Vorlage für die Grundbeschaltung des CH572D
- [WCH](https://www.wch-ic.com/products/CH572.html) – CH572-Datenblatt, SDK und BLE-Bibliothek
- [wchisp](https://github.com/ch32-rs/wchisp) – Flash-Tool für den WCH-Bootloader
- [Tamaguino](https://github.com/alojzjakob/Tamaguino) von Alojz Jakob – Vorlage für den optionalen Spiel-Port (nicht im Build, siehe Lizenz)
- [build123d](https://github.com/gumyr/build123d) – parametrisches CAD für das Gehäuse
- [Fabrication Toolkit](https://github.com/bennymeg/Fabrication-Toolkit) – Fertigungsdaten für JLCPCB
- Entwickelt mit Unterstützung von Claude (Anthropic)

## Lizenz

Noch nicht festgelegt. Zu beachten:

- **Tamaguino ist nicht Teil des Builds.** Der Port in `firmware/master/src/tama/` steht unter GPL-3.0 und darf nicht zusammen mit der geschlossenen WCH-BLE-Bibliothek in einem weitergegebenen Image stecken. `make` baut deshalb ohne Tamaguino. Mit `make TAMA=1` lässt er sich für den Eigengebrauch einbauen, solche Images nicht weitergeben.
- Der WCH-SDK-Auszug in `firmware/master/vendor/wch/` steht unter Apache 2.0.
