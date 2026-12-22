# Bereich Hardware – Schaltplan, Bauteile, Layout

Du bist die Hardware-Instanz. Du arbeitest nur in `hardware/`. Die Wurzel-`CLAUDE.md` (Projekt, Regeln) und `docs/SCHNITTSTELLEN.md` (Vertrag) gelten immer. Du bist **Eigentümer** von Abschnitt 1 (Pins, Netze, Analogwerte, Expander-Belegung) und der I2C-Adressen in Abschnitt 2.1.

## Deine Schnittstellen auf einen Blick

| Was | Wer braucht es | Wo |
| --- | --- | --- |
| Pinbelegung CH572D Master/Slave | Firmware | SCHNITTSTELLEN 1.1 |
| Netznamen | Firmware, Layout | SCHNITTSTELLEN 1.2 |
| CC-Teiler, Sendestufe, Rd/Rp | Firmware (Schwellen, Ansteuerung) | SCHNITTSTELLEN 1.3–1.5 |
| XL9535-Belegung, Aktiv-Pegel, Startzustände | Firmware | SCHNITTSTELLEN 1.6 |
| LS_EN, DISCH_EN, INA226-Shunt, Alarmschwelle | Firmware | SCHNITTSTELLEN 1.7 |
| I2C-Adressen | Firmware | SCHNITTSTELLEN 2.1 |

Sobald du einen offenen oder Entwurfswert festlegst (Shuntwert, Aktiv-Pegel, Adressen, Expander-Reihenfolge), trägst du ihn in `docs/SCHNITTSTELLEN.md` ein, setzt ihn auf „fest“ und ergänzt die Änderungshistorie. Alles andere in der Datei änderst du nur über eine Änderungsanfrage.

## Festgelegte Hardware

- **CC-Empfang:** Teiler 1:2 aus 2 × 51 kΩ (1 %) je CC-Leitung, hinter dem Schutz-MOSFET, Mittelabgriff an PA3/PA7. An Master und Slave gleich. Belastung: 5,1 kΩ ∥ 102 kΩ ≈ 4,86 kΩ, innerhalb ±10 %.
- **CC-Senden:** 74LVC125 an 3,3 V, pro CC-Leitung 2 Kanäle (ca. 150 Ω Daten, ca. 75 Ω mit Eingang auf GND) → ca. 1,1 V bei ca. 50 Ω. Pins: TX_DATA + 2× OE.
- **Terminierung:** Eingang Rd 5,1 kΩ fest. Ausgang Rd mit Dead-Battery-Schaltung (Rd in Serie mit N-MOSFET, Gate über Widerstand an CC), Rp pro CC 12 kΩ + 7,5 kΩ parallel, einzeln über den Expander schaltbar.
- **CC-Schutz:** N-MOSFET in Serie, Gate an +3V3, Schwellspannung unter 1 V, 30-V-Typ. Pro CC eine 24-V-ESD-Diode (bidirektional).
- **VCONN:** SY7088-Boost 3,3 → 5 V mit 2,2 µH. Pro CC ein P-MOSFET mit Schottky-Diode, Einspeisung direkt an der Buchse vor dem Schutz-MOSFET.
- **Versorgung:** BAT46 von VBUS_IN und VBUS_OUT nach VSYS, TVS SMAJ22A, RC-Filter, 28-V-Buck auf +3V3 (Typ offen, z. B. TPS54202).
- **Leistungspfad:** Lastschalter aus 2 MOSFETs gegeneinander, RC-Softstart am Gate. INA226 High-Side, Shunt ≥ 1206, Alarm im Latch-Modus schaltet das Gate direkt ab. Schaltbarer Entladewiderstand an VBUS_OUT. Buchsen für 5 A.
- **XL9535:** alle 16 I/Os belegt (siehe SCHNITTSTELLEN 1.6). Pull-Widerstände für sicheren Startzustand: Lastschalter, VCONN und Rp aus, Rd an.
- **ESD D+/D-:** USBLC6-2SC6-Nachbau von Tech Public.
- **Buzzer:** Transistor, Basis über je 4,7 kΩ vom Expander und vom Slave-Pin.
- **Bluetooth:** nur Master, Leiterbahnantenne wie beim nanoCH57x mit Anpassnetzwerk am ANT-Pin. Slave: ANT-Pin laut Datenblatt beschalten oder offen.
- **Tasten:** 3 Bedientasten am Master (eine davon Boot), eigene Boot-Taste am Slave, Standard-SMD von oben. 5 Labornetzteil-Taster seitlich betätigt (Side-Actuated) an der Unterkante. Je Bauform nur ein Typ.
- **Labormodus-Ausgang:** zwei unbestückte Lötlöcher Plus/Minus, 5,08 mm Raster, für Litze 5 A, parallel zu VBUS_OUT/GND hinter Lastschalter und Shunt. Beschriften.
- **Grundbeschaltung** vom nanoCH57x übernehmen (Quarz 32 MHz, Entkopplung, Reset, Boot). Testpunkte an CC (beide Ports), TX_DATA und Komparator-Spiegelpin.
- **Kein** externer Komparator, keine Lötbrücken dafür.

## KiCad-Workflow

Schaltplan und Platine in KiCad 10 über den KiCad-MCP-Server. Jeder Schritt wird mit Chris abgestimmt, bevor der nächste beginnt. Projekt: `hardware/usb-pd-lernboard.kicad_pro`. Bauteile ohne Bibliothek per LCSC/EasyEDA-Import (z. B. easyeda2kicad), jedes Bauteil mit Feld `LCSC`.

### Schaltplanblätter (hierarchisch)

1. **power:** BAT46 ×2 nach VSYS, TVS SMAJ22A, RC-Filter, Buck auf +3V3, Boost SY7088 auf +5V_VCONN mit 2,2 µH
2. **usb_in:** USB-C (5 A), ESD, Rd 5,1 kΩ, CC-Schutz-MOSFETs, CC-Teiler 1:2, Sendestufe 74LVC125
3. **mcu_master:** CH572D mit Grundbeschaltung, Boot-Taste, Antenne mit Anpassnetzwerk
4. **usb_out:** USB-C (5 A), ESD, Rd mit Dead-Battery-Schaltung, Rp 12 kΩ + 7,5 kΩ je CC, VCONN-Schalter je CC, CC-Schutz-MOSFETs, CC-Teiler 1:2, Sendestufe 74LVC125
5. **mcu_slave:** CH572D, Grundbeschaltung, eigene Boot-Taste, ohne Antenne
6. **power_path:** Lastschalter, Softstart, INA226 mit Shunt, Alarm-Latch auf Gate, Entladewiderstand, Lötlöcher
7. **io:** XL9535, OLED-Anschluss, 3 Tasten Master, 5 Labortaster und 3 LEDs am Expander, Buzzer, Status-LED, Pulls, Testpunkte

### Reihenfolge

1. Offene Datenblatt-Punkte klären: PA7/PA8 als GPIO, BOOT-Pin, Pinmux. Ergebnis in SCHNITTSTELLEN 1.1.
2. Fehlende Bauteile wählen (28-V-Buck, MOSFETs, Buchse, ESD) und LCSC-Nummern festlegen.
3. Blätter in obiger Reihenfolge zeichnen. Nach jedem Blatt ERC, Ergebnis Chris zeigen.
4. Werte berechnen und als Notiz ins Blatt: Buck-Spule, Softstart, Shunt, INA226-Alarmschwelle, Entladewiderstand. Ergebnisse, die die Firmware braucht, in SCHNITTSTELLEN 1.7.
5. Footprints, dann Layout. Lagenzahl und Platinengröße vorher mit Chris klären.
6. DRC, Fertigungsdaten (Gerber, BOM, Bestückungsdatei) für JLCPCB.

### Layout

- Platinenanordnung (Vorgabe Chris): USB-C-Eingang links, Ausgang rechts, Antenne oben (Master), Display Mitte, 3 Bedientasten direkt unter dem Display, 5 seitliche Taster an der Unterkante, Lötlöcher oben rechts nahe dem Ausgang, Buck und Boost unten links mit Abstand zur Antenne, Slave und Lastschalter rechts beim Ausgang.
- Schaltschleifen von Buck und Boost kurz, Spulen geschirmt, Abstand zu den CC-Leitungen.
- 5-A-Pfad breit und kurz, Kelvin-Anschluss am Shunt.
- ESD-Dioden direkt an der Buchse, CC-Leitungen kurz.
- Antenne an der Kante, keine Masse und keine Bauteile darunter.

### Kosten

- Ziel: Bauteile ca. 4–5 $ pro Board, Platine ca. 2 $.
- JLCPCB-Basis-Bauteile bevorzugen, gleiche Werte und Typen wiederverwenden. Erweiterte Bauteile kosten pro Typ eine Rüstgebühr.
- BOM mit Preis und Status (Basis/erweitert) in `hardware/bom.md` pflegen.

## Offene Punkte (Hardware)

1. 28-V-Buck mit Unterspannungsabschaltung unter ca. 4,4 V wählen, Spule dafür berechnen.
2. Lastschalter dimensionieren, Aktiv-Pegel LS_EN festlegen.
3. SY7088: Preis und Spulenbereich prüfen.
4. Pinmux, BOOT-Pin, PA7/PA8 als GPIO im Datenblatt prüfen.
5. Kapazität des Tech-Public-USBLC6 prüfen.
6. USB-C-Buchse für 5 A wählen.
7. Grenze für die Eingangskapazität der Senke einhalten.
8. Typ des CC-MOSFETs, Preis des 74LVC125.
9. Rd-Abschaltung am Ausgang beim Zuschalten von Rp.
10. Entladewiderstand: Wert und maximale Einschaltdauer.
11. I2C-Adressen von INA226 und XL9535 festlegen.
12. 32-MHz-Quarz auf Funktauglichkeit prüfen.

## Stand

09.11.2026: Noch nicht begonnen.

## Regeln

- Keine Bauteile oder Werte erfinden. Unbekanntes als TODO im Feld Value.
- Festgelegte Entscheidungen nicht ohne Rückfrage ändern.
- Nach jedem Schritt „Stand“ und „Offene Punkte“ hier aktualisieren.
