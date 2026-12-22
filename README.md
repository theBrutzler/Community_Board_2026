# USB-PD-Lernboard

**Ein günstiges Bastel- und Lernboard für USB Power Delivery – mit zwei WCH CH572D, selbst geschriebenem PD-Stack, Labornetzteil-Modus, Bluetooth und Web-App.**

![Status](https://img.shields.io/badge/Status-in%20Entwicklung-orange)
![MCU](https://img.shields.io/badge/MCU-2%C3%97%20WCH%20CH572D-blue)
![USB PD](https://img.shields.io/badge/USB%20PD-SPR%20%2B%20PPS%2C%205%E2%80%9320%20V-green)
![Kosten](https://img.shields.io/badge/Ziel-ca.%206%E2%80%937%20%24%20pro%20Board-lightgrey)

Das Board sitzt zwischen einem USB-C-Netzteil und einem Verbraucher. Es verhandelt mit dem Netzteil, spielt dem angeschlossenen Gerät ein eigenes, „virtuelles“ Netzteil vor und zeigt dabei jede PD-Nachricht an. Im Labormodus wird es zum einstellbaren Netzteil mit 5–20 V und Strombegrenzung.

Das Besondere: Es gibt **keinen fertigen PD-Controller-Chip**. Die komplette Kommunikation auf den CC-Leitungen – BMC-Kodierung, CRC, GoodCRC-Timing, Policy Engine – läuft in Software auf zwei Mikrocontrollern für je rund 20 Cent. Genau das macht das Board zum Lernobjekt: Man kann jede Schicht des Protokolls selbst verstehen, verändern und messen.

Ab Werk läuft übrigens **Tamaguino** als kleines Gimmick auf dem Display.

---

## Funktionen

- **PD-Vermittler:** Eingang als Senke beim Netzteil, Ausgang als Quelle für das Gerät, mit voller Sicht auf beide Seiten
- **Labornetzteil:** 5–20 V über PPS, Strombegrenzung, Ausgang über USB-C oder zwei Lötlöcher für eigene Klemmen
- **Messung:** Spannung, Strom und Leistung über einen INA226 (High-Side)
- **PD-Mitschnitt:** alle Nachrichten zwischen Netzteil, Board und Gerät
- **OLED 0,96":** alle wichtigen Werte auf einer einzigen Seite
- **Web-App** für Android und PC über Web Bluetooth oder USB (Web Serial), inklusive Display-Emulator und Firmware-Update im Browser
- **Schutz:** Lastschalter mit Hardware-Abschaltung bei Überstrom, CC-Schutz gegen Kurzschluss zu VBUS, ESD- und TVS-Dioden
- **Offen und zum Basteln gedacht:** zwei frei programmierbare RISC-V-Controller, Testpunkte, Taster, LEDs und Buzzer

## Eckdaten

| | |
| --- | --- |
| Spannung | 5–20 V (SPR + PPS), Software-Untergrenze 5 V |
| Strom | bis 5 A (mit passendem Kabel) |
| Controller | 2 × WCH CH572D (RISC-V, 100 MHz, QFN20) |
| CC-Empfang | interner Komparator, Teiler 1:2, Timer-Capture mit DMA |
| CC-Senden | 74LVC125, ca. 1,1 V bei ca. 50 Ω |
| Messung | INA226, High-Side |
| Bedienung | OLED 0,96", 3 Bedientaster, 5 Labor-Taster, 3 LEDs, Buzzer |
| Funk | Bluetooth LE (nur Master-Controller) |
| Programmierung | USB-Bootloader über die jeweilige USB-C-Buchse |
| Toolchain | [ch32fun](https://github.com/cnlohr/ch32fun) |
| Zielkosten | ca. 4–5 $ Bauteile + ca. 2 $ Platine |

---

## Architektur

```mermaid
flowchart LR
    NT["USB-C-Netzteil"] -->|VBUS / CC| IN["USB-C Eingang"]
    IN --> M["Master-CH572<br/>PD-Senke · Display · Tasten<br/>Bluetooth · USB"]
    IN --> LS["Lastschalter<br/>+ INA226"]
    LS --> OUT["USB-C Ausgang<br/>+ Lötlöcher"]
    OUT --> S["Slave-CH572<br/>PD-Quelle · virtuelles Netzteil<br/>USB"]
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
| **Slave-CH572 (Ausgang)** | PD-Quelle mit Dual Role, virtuelles Netzteil, I2C-Slave mit Registertabelle, Lastschalter, Entladung, Buzzer |
| **Gemeinsamer I2C-Bus** | Master, Slave, OLED, INA226, XL9535 – der Master fragt den Slave etwa alle 10 ms ab |
| **Versorgung** | BAT46 aus beiden VBUS → Buck auf 3,3 V, Boost auf 5 V für VCONN |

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

Die unteren drei Schichten sind eine gemeinsame Bibliothek für beide Controller.

---

## Repository

```
docs/        Schnittstellen (SCHNITTSTELLEN.md), Datenblatt, Zusammenfassung
hardware/    KiCad-10-Projekt, BOM
firmware/    pdlib/ (gemeinsam), master/, slave/, build/
app/         Web-App (Web Bluetooth, Web Serial, WebUSB)
```

Alles, was zwei Bereiche verbindet – Pinbelegung, Netznamen, I2C-Registertabelle, App-Protokoll, Firmware-Images – steht verbindlich in **[docs/SCHNITTSTELLEN.md](docs/SCHNITTSTELLEN.md)**. Hardware, Firmware und App lassen sich so unabhängig voneinander entwickeln.

## Loslegen

### Firmware bauen und flashen

1. RISC-V-GCC (`riscv-none-elf-gcc`), `make` und `git` installieren
2. Repository mit Submodulen klonen (ch32fun liegt unter `firmware/`)
3. Bauen – ein Build erzeugt `firmware/build/master.bin` und `slave.bin`
4. Flash-Tool [wchisp](https://github.com/ch32-rs/wchisp) installieren (Windows: WinUSB-Treiber per Zadig)
5. Boot-Taste gedrückt halten, USB-C anstecken, flashen:
   - **Master** über die **Eingangsbuchse**
   - **Slave** über die **Ausgangsbuchse**

Alternativ flasht die Web-App die Firmware direkt im Browser über WebUSB.

### Web-App

Läuft in Chrome oder Edge auf Android und PC. Verbindung per Bluetooth oder am PC per USB-Kabel. Eine neue Bluetooth-Verbindung muss einmal mit einem Tastendruck am Board bestätigt werden.

---

## Sicherheit

> [!WARNING]
> Das Board kann bis zu **20 V und 5 A** ausgeben. Die Lötlöcher für den Labormodus führen auch im normalen PD-Betrieb die ausgehandelte Spannung. Prüfe vor dem Anschließen, ob dein Verbraucher die eingestellte Spannung verträgt.

- Der Labormodus lässt sich nur bewusst aktivieren und zeigt deutlich **LABOR** im Display.
- Der Ausgang wird erst nach Bestätigung eingeschaltet.
- Bei Überstrom schaltet der INA226 den Lastschalter direkt in Hardware ab, unabhängig von der Firmware.

## Stand und Roadmap

Das Projekt ist **in Entwicklung**. Konzept und Schnittstellen stehen, Schaltplan, Firmware und App entstehen gerade.

- [x] Konzept und Architektur
- [x] Schnittstellen zwischen Hardware, Firmware und App
- [ ] Schaltplan und Bauteilauswahl
- [ ] Platinenlayout und erste Fertigung
- [ ] Firmware: Selbsttest der CC-Kette (Komparator, Pulsbreiten)
- [ ] Firmware: erste PD-Verhandlung (Source_Capabilities, 9 V)
- [ ] Firmware: virtuelles Netzteil
- [ ] Web-App mit Simulator
- [ ] Labormodus

## Danksagung

- [nanoCH57x](https://github.com/wuxx/nanoCH57x) von MuseLab – Vorlage für die Grundbeschaltung des CH572D
- [ch32fun](https://github.com/cnlohr/ch32fun) – schlankes SDK für WCH-Chips
- [wchisp](https://github.com/ch32-rs/wchisp) – Flash-Tool für den WCH-Bootloader
- [WCH](https://www.wch-ic.com/products/CH572.html) – CH572-Datenblatt und SDK

## Lizenz

Noch offen.
