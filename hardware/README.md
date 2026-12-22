# USB-PD-Lernboard – Hardware

Günstiges Bastel- und Lernboard mit zwei WCH CH572D. Es sitzt zwischen einem USB-C-Netzteil und einem Verbraucher und arbeitet als einstellbares PD-Labornetzteil und PD-Vermittler: 5–20 V, SPR und PPS, bis 5 A. Den PD-Stack schreiben wir selbst; ein fertiger PD-Controller-Chip ist bewusst nicht verbaut.

![Platine 3D](bilder/platine_3d.png)

| Oben | Unten |
| --- | --- |
| ![oben](bilder/platine_oben.png) | ![unten](bilder/platine_unten.png) |

## Eckdaten

| | |
| --- | --- |
| Platine | 70 × 50 mm, 4 Lagen, 1,6 mm |
| Lagen | F.Cu Signale + GND-Fläche, In1 +3V3-Ebene, In2 Signale, B.Cu Signale + GND-Fläche; 5-A-Pfad als Fläche auf F.Cu und B.Cu |
| Regeln | Bahn/Abstand min. 0,1 mm, Vias 0,45/0,3 mm |
| Eingang | USB-C (J1), PD-Senke, Master-Controller |
| Ausgang | USB-C (J2), PD-Quelle mit Dual Role, Slave-Controller; zusätzlich Lötlöcher J3 (5,08 mm) |
| Leistungspfad | 2 × AO4435 gegeneinander, Shunt 5 mΩ, INA226 (Alarm schaltet das Gate direkt ab), schaltbare Entladung |
| Versorgung | SS14 aus beiden VBUS → TPS54202 (28-V-Buck) → +3V3; SY7088-Boost → +5V_VCONN |
| Bedienung | OLED 0,96" (I2C), 3 Taster oben, 5 Seitentaster, 4 LEDs, Buzzer, Bluetooth (Leiterbahnantenne, nur Master) |
| Software | ch32fun, Flashen per USB-Bootloader (wchisp) |

## Aufbau

- **Master U5 (CH572D):** PD-Senke am Eingang, USB über J1, Bluetooth, OLED, Taster, I2C-Master.
- **Slave U8 (CH572D):** PD-Quelle am Ausgang, USB über J2 mit eigener Boot-Taste SW4, I2C-Slave, schaltet Lastschalter (LS_EN) und Entladung (DISCH_EN), Buzzer.
- **I2C-Bus:** Master, Slave, OLED, INA226 (0x40), XL9535 (0x20).
- **CC-Leitungen:** Empfang über den internen Komparator (Teiler 1:2 mit 2 × 51 kΩ hinter einem Schutz-MOSFET), Senden über 74LVC125 (150 Ω / 75 Ω). Am Ausgang Rd mit Dead-Battery-Schaltung, Rp 12 kΩ / 7,5 kΩ und VCONN je CC über den Expander schaltbar.

Pinbelegung, Netznamen, Expander-Belegung und Aktiv-Pegel stehen verbindlich in [`../docs/SCHNITTSTELLEN.md`](../docs/SCHNITTSTELLEN.md). Den Schaltplan als PDF gibt es in [`schaltplan.pdf`](schaltplan.pdf).

## Ordner

| Pfad | Inhalt |
| --- | --- |
| `usb-pd-lernboard.kicad_pro` | KiCad-10-Projekt, Wurzelblatt `usb-pd-lernboard.kicad_sch` |
| `power`, `usb_in`, `mcu_master`, `usb_out`, `mcu_slave`, `power_path`, `io` (`.kicad_sch`) | die sieben Schaltplanblätter |
| `usb-pd-lernboard.kicad_pcb` | Platine |
| `lib/` | Projektbibliothek: Symbole, Footprints und 3D-Modelle (EasyEDA/LCSC-Import), Logos |
| `3d/` | 3D-Modell des OLED-Moduls |
| `production/` | Fertigungsdaten für JLCPCB (Gerber-ZIP, BOM, Bestückungsdatei) |
| `bom.md` | Bauteilwahl mit LCSC-Nummern, Preisen und Begründungen |
| `bilder/` | Renderbilder für diese Seite |
| `umbau/umbau_anleitung.html` | Tausch-Checkliste für die fehlbestückte erste Serie (siehe unten) |
| `gehaeuse/` | STEP-Exporte fürs Gehäuse (nicht im Repository, siehe unten) |
| `CLAUDE.md` | Arbeitsnotizen und Entscheidungsverlauf (mit KI-Unterstützung entstanden) |

## Öffnen

KiCad 10 öffnet das Projekt direkt. Die Bibliotheken sind über `${KIPRJMOD}` relativ eingebunden (`fp-lib-table`, `sym-lib-table`), weitere Bibliotheken braucht man nicht.

## Fertigung

Die Fertigungsdaten in `production/` erzeugt das [Fabrication Toolkit](https://github.com/bennymeg/Fabrication-Toolkit) (Einstellungen in `fabrication-toolkit-options.json`). Jedes Bauteil trägt die LCSC-Nummer im Feld `LCSC`.

Vor der Bestellung beachten:

- **Nach jedem Import mit easyeda2kicad das Feld „LCSC Part“ löschen.** Das Toolkit liest es vor `LCSC`. Genau das hat in der ersten Serie zu falsch bestückten Teilen geführt.
- **J3 (Lötlöcher) und J4 (OLED-Buchse)** stehen ohne C-Nummer in BOM und Positionsliste, weil ihnen auf der Platine das DNP-Attribut fehlt. Bei JLCPCB abwählen.
- **Bewusst nicht bestückt:** D3 (TVS SMAJ22A an VSYS), D4/D5/D31/D51 (ESD an CC), C16/C17 (Antennen-Anpassung). Die Footprints sind vorhanden und lassen sich nachrüsten. D+/D- haben keinen ESD-Schutz.
- Die Drehungen der Bauteile in der JLCPCB-Vorschau kontrollieren.

## Bekannte Punkte

- **Erste Serie (11/2026) falsch bestückt:** U1 bekam einen USBLC6 statt des TPS54202, alle 17 SOT-23-MOSFETs bekamen MMBT3904. Die Projektdateien sind seit 18.12.2026 korrigiert. Die Tausch-Checkliste für die vorhandenen Boards steht in `umbau/umbau_anleitung.html`.
- **USB-Bootloader unter Windows:** Der Chip meldet sich als 1A86:55E0 und braucht den WinUSB-Treiber (z. B. per Zadig) sowie ein aktuelles wchisp (0.3.0 bekam keine Antwort).
- **Siebdruck:** Strichstärke 0,08 mm, bewusst unter der üblichen JLCPCB-Empfehlung.
- **DRC:** 0 offene Verbindungen, ERC 0. Die verbleibenden Meldungen stammen aus Footprint-Eigenheiten (USB-C-Buchse, eng gesetzte Teile, Siebdruck).
- **Nicht geprüft:** HF-Anpassung der Antenne (Werte von C16/C17 offen), Boost-Layout gegen das SY7088-Datenblatt, Schaltzeiten und Einschaltstrom des Lastschalters (nicht simuliert). Für L1 fehlt das 3D-Modell (3 × 3 × 1,5 mm).

## 3D-Export fürs Gehäuse

Die STEP-Dateien sind zu groß für das Repository. So lassen sie sich neu erzeugen (J3, C16 und C17 sind dabei noch enthalten, weil ihnen auf der Platine das DNP-Attribut fehlt):

```
kicad-cli pcb export step --subst-models --no-dnp --no-optimize-step -o gehaeuse/usb-pd-lernboard_bestueckt.step usb-pd-lernboard.kicad_pcb
```

## Referenzen

- [CH572 Datenblatt](../docs/CH572DS1_en.pdf), [WCH CH572](https://www.wch-ic.com/products/CH572.html)
- [nanoCH57x](https://github.com/wuxx/nanoCH57x) (Grundbeschaltung des CH572D)
- [ch32fun](https://github.com/cnlohr/ch32fun), [wchisp](https://github.com/ch32-rs/wchisp)
