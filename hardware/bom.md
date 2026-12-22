# BOM – USB-PD-Lernboard (Entwurf, Stand 10.11.2026)

Preise: LCSC-Produktschnittstelle, USD, Staffel 5/50 Stück, am 10.11.2026 abgefragt. Basis/erweitert: **nicht geprüft** (die lokale JLCPCB-Datenbank ließ sich nicht laden, Datei gesperrt). Vor Bestellung auf der JLCPCB-Teileseite prüfen. Parameter stammen aus den LCSC-Angaben, Datenblätter noch nicht Zeile für Zeile gelesen, wo „prüfen“ steht.

| Funktion | Teil | LCSC | Gehäuse | Preis 5 / 50 | Basis/erw. | Status |
| --- | --- | --- | --- | --- | --- | --- |
| Buck 28 V → 3,3 V | TPS54202DDCR (TI) | C191884 | SOT-23-6 | 0,170 / 0,132 | ? | Vorschlag, UVLO-Problem siehe unten |
| Boost 3,3 → 5 V | SY7088DGC (Silergy) | C178240 | DFN-8 2×3 | 0,364 / 0,276 | ? | Gehäuse DFN statt SOT, Spule 2,2 µH prüfen |
| Schottky VSYS ×2 und VCONN ×2 (4 Stück) | SS14 (MDD) | C2480 | SMA | 0,019 (50) / 0,015 (500) | ? | 40 V, 1 A, 550 mV bei 1 A. Ersetzt BAT46W (150 mA, für VCONN von 0,2 A zu klein). Wahl 10.11.2026 auf Wunsch von Chris, Lager über 1 Mio. |
| Schottky Boot-Knoten (D6) | BAT46W (JSCJ) | C54110 | SOD-123 | 0,025 / 0,020 (ab 20) | ? | bleibt, nur Zehntel-mA-Strom |
| TVS VSYS | SMAJ22A (DOWO) | C283896 | SMA | 0,028 / 0,022 (ab 20) | ? | Vrwm 22 V, Clamp 35,5 V |
| ~~ESD D+/D- ×2~~ | ~~USBLC6-2SC6 (Tech Public)~~ | ~~C2827654~~ | | | | entfällt (17.11.2026, Chris): U3/U6 aus Schaltplan und Platine entfernt, D+/D- ohne ESD-Schutz |
| 74LVC125 ×2 | 74LVC125APW,118 (Nexperia) | C6059 | TSSOP-14 | 0,165 | erweitert | seit 14.11.2026, vorher CJ74LVC125ADN SOP-14 C52145663 |
| USB-C-Buchse ×2 | SH2-U262-161N-4BVC11 (Shou Han) | C39832533 | SMD, Winkel, 7,35 mm lang | 0,119 / 0,094 | ? | Wahl von Chris, 10.11.2026. 16 Pins, 20 V Nennspannung, Lager 1580. Ersetzt hanxia C19189138. Von Chris als in Ordnung bestätigt, 5-A-Prüfung entfällt (LCSC nennt keinen Strom) |
| P-MOSFET Lastschalter ×2 | AO4435 (UMW) | C2944310 | SOP-8 | 0,095 / 0,076 | erweitert (laut flux.ai) | 30 V, 12 A, 15 mΩ bei 10 V, Vgs(th) 3 V: Gate-Ansteuerung nötig |
| N-MOSFET klein (CC-Schutz, Pegelwandler) | AO3400A (AOS) | C20917 | SOT-23 | 0,082 / 0,065 | Basis (laut JLCPCB-Seite) | 30 V, Vgs ±12 V, Vgs(th) für CC-Schutz (unter 1 V) prüfen |
| N-MOSFET Signal | 2N7002 (JSCJ) | C8545 | SOT-23 | 0,016 (ab 50) | Basis (laut JLCPCB-Seite) | 60 V, 115 mA |

## Ergänzung 10.11.2026 (Vorschläge, Preise 1–5 Stück sofern nicht anders genannt)

| Funktion | Teil | LCSC | Gehäuse | Preis | Lager | Hinweis |
| --- | --- | --- | --- | --- | --- | --- |
| Strommessung | INA226AIDGSR (TI) | C49851 | VSSOP-10 | 0,669 (1) / 0,555 (10) | 67315 | Gleichtakt 0–36 V |
| I/O-Expander | XL9535 (Xinluda) | C561273 | TSSOP-24 | 0,542 (1) / 0,416 (10) | 4532 | QFN-24 Alternative C5444301 (0,591). Pinbelegung gegen Datenblatt prüfen, nicht dasselbe wie PCA9535 annehmen |
| Shunt 5 mΩ | HoYLR2512-2W-5mR-1% (Milliohm) | C5375417 | 2512 | 0,051 (10) | 37910 | 2 W, 1 %. Yageo PA2512 hat 0 Lager |
| Quarz 32 MHz, 8 pF | ABM8W-32.0000MHZ-8-D1X-T3 (Abracon) | C1985466 | 3225 | 0,740 (1) / 0,599 (10) | 1763 | teuer. Günstigerer JGHC S3232000081040 (C426985, 0,074) hat Lager 0, nicht lieferbar |
| Taster oben, 4 Stück (3 Bedien am Master, davon eine Boot, plus Boot am Slave) | TS-1088-AR02016 (XUNPU) | C720477 | 4×3, Höhe 2 mm, oben | 0,052 (10) / 0,042 (100) | 676140 | Wahl von Chris, 10.11.2026. 1,6 N, 100.000 Zyklen. Ersetzt TS-1187A (C318884) |
| Taster 5 seitlich | TS365CA (Shou Han) | C2681480 | 6×3,5, Winkel | 0,064 (10) | 15690 | Seitentaster, von Chris im Datenblatt bestätigt (meine Lesart der Zeichnung war falsch). 50.000 Zyklen, 250 gf |
| LED rot 0603 | KT-0603R (Kento) | C2286 | 0603 | 0,008 (100) | 3776100 | Grün/Blau noch offen (C72043 hat Lager 0) |
| P-MOSFET VCONN (2×) | AO3401A (AOS) | C15127 | SOT-23 | 0,082 (5) | 1148770 | 30 V, 4 A, 47 mΩ bei 10 V |
| Buzzer passiv | KLJ-5020 (Keliking) | C556937 | 5×5 SMD | 0,950 (1) / 0,757 (10) | 2114 | passiv, 3,3 V, 4 kHz. Für PWM-Töne nötig. Die aktiven 9-mm-Buzzer scheiden aus |
| Spule Boost 2,2 µH | SNH.4020.TYB2R2MT00 (Sorede) | C2942332 | 4×4 | 0,087 (5) | 1395 | 4 A Nennstrom, Isat 3,4 A. SY7088-Datenblatt für Spulenbereich noch prüfen |
| RC-Filter R1 22 mΩ | SMF12M1FR022T (SART) | C845270 | 1206 | 0,062 (10) / 0,050 (100) | 100 | 1 W, 1 %, 50 ppm. Wert und 1206 von Chris, 10.11.2026. Lager nur 100, andere Kandidaten (C201286, C154640, C163097) haben Lager 0 |
| Spule Buck 10 µH | MHCI04020-100M-R8 (Chilisin) | C285744 | 4,6×4,1 | 0,371 (5) | 65 | Datenblatt-Tabelle 7-2 nennt 10 µH für 3,3 V bei 28 V. Isat 2 A, Lager niedrig. Alternative Sunlord MWSA0402S-100MT (C408339, 2 A, Lager 13693, nicht abrufbar, Abschirmung ungeprüft) |

Prüfung gegen Datenblätter (10.11.2026):
- **SY7088 (Application Note, Silergy):** Eingang 2,3–5,0 V, 1 MHz. Spulenformel L = Vin·(Vout−Vin)·Vin/(Vout²·fsw·0,4·Iout) (Formel im PDF verstümmelt, hier aus der Boost-Ripplestromrechnung neu abgeleitet). Bei 3,3 V → 5 V und 1 MHz ergibt 2,2 µH rund 1 A Last bei 40 % Ripple, 0,3 A bei 6 µH. Application Note nennt die Wahl als unkritisch. Spitzenstrom bei 1 A ca. 1,2 A plus halber Ripple, Isat 3,4 A reicht. **2,2 µH bleibt.** VCONN braucht weit weniger als 1 A.
- **XL9535 (Datenblatt Rev. 2.3):** TSSOP-24: INT 1, A1 2, A2 3, P00–P07 Pins 4–11, GND 12, P10–P17 Pins 13–20, A0 21, SCL 22, SDA 23, VCC 24. Adresse 0100 A2A1A0, mit alle A = GND = 0x20 (bestätigt). Ausgänge Push-Pull, nach dem Einschalten alle Eingänge, daher die Pulls für den Startzustand nötig. VOL 0,5 V bei 8 mA (typ. 8–20 mA), IOH 8 mA bei 3 V. INT ist offener Drain: unbenutzt, nach VCC mit Pull-up oder offen lassen. I2C-Pull-ups nach VCC nötig. Gesamtstrom aller Ausgänge max. 160 mA.
- **Seitliche Taster:** TS365CA bleibt. Meine frühere Aussage, die Taste zeige nach oben, war ein Lesefehler bei der Zeichnung und ist zurückgenommen.
- **Buck-Spule Sunlord C408339:** Datenblatt und Daten bei LCSC nicht abrufbar, Abschirmung ungeprüft. Chilisin C285744 bleibt (geschirmt laut LCSC, Lager 65).
- **Nicht geprüft:** Datenblätter von INA226, TPS54202-Spule Sättigung gegen Lastspitze, USB-C-Buchse (5-A-Belastbarkeit), Basis/erweitert-Status.

Hinweise:
- **Shunt:** 5 mΩ bei 5 A gibt 25 mV und 125 mW. Auflösung des INA226 (2,5 µV pro Stufe) wäre 0,5 mA. Der Messbereich des INA226 (±81,92 mV) deckt bis 16 A ab.
- **Basis/erweitert:** weiterhin ungeprüft (JLCPCB-Datenbank nicht geladen).

## Ergänzung Blatt io (10.11.2026)

| Funktion | Teil | LCSC | Gehäuse | Preis | Lager | Hinweis |
| --- | --- | --- | --- | --- | --- | --- |
| LED weiß, 4× (D10 Ausgang an, D11 Labor, D12 Strombegrenzung, D13 Status) | KT-0603W (Kento) | C2290 | 0603 | 0,012 (50) | 1109050 | Vf 2,6–3,1 V, Vorwiderstand 150 Ω (vorher 330 Ω): bei 3,3 V ca. 1,3–4,7 mA, typisch um 3–4 mA (Vf und Ausgangsspannung des XL9535 nicht nachgemessen). Alle vier weiß seit 17.11.2026 (Chris), vorher D10 grün 0805 (C2297) und D12 rot 0603 (C2286) |
| Buzzer-Transistor | MMBT3904 (JSCJ) | C20526 | SOT-23 | 0,010 (50) | 3854550 | NPN, 200 mA |
| Buzzer-Freilaufdiode | 1N4148W (Semtech) | C81598 | SOD-123 | 0,013 (50) | 1981000 | |
| XL9535 | wie oben | C561273 | TSSOP-24 | 0,542 (1) | 4532 | Symbol aus der KiCad-Bibliothek (TCA9535, gleiche Pinbelegung wie XL9535 im Datenblatt), EasyEDA-Import schlug fehl |
| OLED-Anschluss J4 | noch offen | – | 1×4, 2,54 mm | – | – | Buchsenleiste oder Stiftleiste je nach Modul, Pinfolge GND VCC SCL SDA am Modul prüfen |

## Ergänzung 10.11.2026 (Wunsch Chris)

| Funktion | Teil | LCSC | Gehäuse | Hinweis |
| --- | --- | --- | --- | --- |
| Kondensator an VBUS_OUT (C29) | 10 µF 35 V | TODO | 1206 | auf Blatt power_path. Bei 20 V bricht die Keramik-Kapazität durch die Vorspannung stark ein (grob auf ein Drittel, nicht nachgeschlagen). Entladezeitkonstante mit 680 Ω dann etwa 7 ms |
| 2,4-GHz-Antenne AE1 | TI SWRA117D (Leiterbahn, kein Bauteil) | – | Footprint `RF_Antenna:Texas_SWRA117D_2.4GHz_Left` | Pad 1 Speisung, Pad 2 Masse. Left/Right im Layout entscheiden. Left: Antennenarm liegt links vom Speisepunkt (Breite 14,4 mm, Tiefe 5,4 mm). Right ist das Spiegelbild |

## LCSC-Nummern und Basis/erweitert (11.11.2026)

Alle Bauteile im Schaltplan tragen jetzt das Feld `LCSC`. Der Status Basis/erweitert stammt aus der JLCPCB-Teilebibliothek (Abfrage am 11.11.2026, Lager aus derselben Abfrage). Abfrage jeweils nach LCSC-Nummer, Werte der Passiven nach Datenblatt-Beschriftung.

**Ohne Nummer (Absicht):** AE1 (Leiterbahnantenne), J3 (unbestückte Lötlöcher), C16/C17 (unbestückt, DNP), TP1–TP7 (Testpunkte), die vier Logos.

**Passive, Basisteile (Hersteller meist Uniroyal/Yageo/Samsung):**

| Wert | Bauform | LCSC | Stückzahl |
| --- | --- | --- | --- |
| 0 Ω | 0603 | C21189 | 1 |
| 75 Ω | 0603 | C4275 | 4 |
| 150 Ω | 0603 | C22808 | 8 (4 Sendestufe, 4 LED-Vorwiderstände R85–R88 seit 17.11.2026) |
| 4,7 kΩ | 0603 | C23162 | 4 |
| 5,1 kΩ | 0603 | C23186 | 6 |
| 7,5 kΩ | 0603 | C23234 | 2 |
| 10 kΩ | 0603 | C25804 | 6 |
| 12 kΩ | 0603 | C22790 | 2 |
| 27 kΩ | 0603 | C22967 | 1 |
| 51 kΩ | 0603 | C23196 | 8 |
| 100 kΩ | 0603 | C25803 | 25 |
| 470 kΩ | 0603 | C23178 | 1 |
| 100 nF 50 V | 0603 | C14663 | 10 |
| 220 nF 50 V | 0805 (von 0603 geändert, nur 0805 ist Basis) | C5378 | 1 |
| 10 µF 25 V | 0805 (statt 10 µF 6,3 V, besserer DC-Bias, C12, C22) | C15850 | 2 |

**Weitere Basisteile nach der Umstellung vom 11.11.2026 (Chris OK):**

| Wert | Bauform | LCSC | Bauteile |
| --- | --- | --- | --- |
| 10 µF 50 V | 1206 | C13585 | C1, C2, C29 |
| 22 µF 25 V | 0805 | C45783 | C5, C6, C8, C9, C10 |
| 2,2 µF 16 V | 0603 | C23630 | C14, C24 |
| 47 pF | 0603 | C1671 | C7 |
| 22 kΩ / 150 kΩ | 0603 | C31850 / C22807 | R3 / R7 |
| 150 kΩ / 51 kΩ | 0603 | C22807 / C23196 | R4 / R5 (EN-Teiler, Start ca. 4,66 V, Stop ca. 4,35 V statt 4,61/4,36 V) |
| 1 kΩ 1206 ×2 in Reihe | 1206 | C4410 | R78 und R79 (Entladewiderstand 2 kΩ statt 680 Ω/1 W, bei 20 V ca. 0,2 W) |

**Erweitert (Rüstgebühr pro Typ, bei JLCPCB zuletzt etwa 3 $, nicht nachgeprüft): 16 Typen**

| Teil | LCSC | Bauteile | Hinweis |
| --- | --- | --- | --- |
| TPS54202 | C191884 | U1 | |
| SY7088 | C178240 | U2 | |
| CH572D | C46597863 | U5, U8 | |
| INA226 | C49851 | U9 | |
| XL9535 | C561273 | U10 | |
| 74LVC125 (Nexperia 74LVC125APW,118, TSSOP-14) | C6059 | U4, U7 | Seit 14.11.2026 (Chris: TSSOP für mehr Platz), 0,165 $, Lager ca. 21 000, erweitert. Vorher JSCJ CJ74LVC125ADN SOP-14 C52145663 (0,181 $, Lager 495). Kein Basis-Ersatz. |
| AO4435 | C2944310 | Q70, Q71 | |
| BAT46W | C54110 | D6 | 1N4148W (C81598) wäre Basis |
| USB-C-Buchse | C39832533 | J1, J2 | |
| Seitentaster TS365CA | C2681480 | SW5 bis SW9 | |
| Buzzer KLJ-5020 | C556937 | BZ1 | |
| Quarz 32 MHz | C1985466 | X1, X2 | |
| Spule 10 µH CPN3015H100MT (Magnetsyc, 3×3 mm, Isat 2 A, DCR 357 mΩ) | C52741344 | L1 | Wahl von Chris 12.11.2026, Lager 1270. Footprint nur Näherung (KiCad NR-30xx), gegen Datenblatt prüfen |
| Spule 2,2 µH WIP201610P-2R2ML (INPAQ, 2016, Isat 1,71 A, DCR 135 mΩ) | C315717 | L2 | Wahl von Chris 12.11.2026, Lager 15063. DCR über der SY7088-Empfehlung (unter 50 mΩ) |
| Shunt 5 mΩ 2512 | C5375417 | R76 | |
| R1 22 mΩ 1206 | C845270 | R1 | Lager nur 108 |

**Nicht bestückt (11.11.2026, Chris):** J4 (OLED-Buchse), U3/U6 (USBLC6, D+/D- ohne ESD-Schutz; seit 17.11.2026 ganz entfernt), D3 (SMAJ22A, VSYS ohne TVS) und D4, D5, D31, D51 (24-V-ESD an den CC-Leitungen). Die Footprints bleiben jeweils auf der Platine. Im Schaltplan als DNP markiert, LCSC-Feld „DNP“, KiCad-BOM mit `--exclude-dnp` ohne sie.

Stand 11.11.2026: 49 bestückte Teiletypen mit Nummer, davon 33 Basis und 16 erweitert. Bei einer Rüstgebühr von etwa 3 $ pro erweitertem Typ wären das rund 48 $ einmalig pro Bestellung (zuerst 90 $). Das ist bei kleinen Stückzahlen deutlich mehr als die Bauteilkosten selbst. Mögliche Einsparungen siehe Vorschlag im Chat (E24-Ersatz, Zusammenlegen von Typen).

## Noch nicht gewählt

OLED-Anschluss (Stiftleiste oder Modul), LED grün/blau, Entladewiderstand, Pull-ups und -downs, Passive (Kondensatoren, Widerstände), Sicherung/Lötlöcher-Material entfällt (nur Löcher), Statusbild-LED.

## Offene Fragen aus dieser Wahl

1. **Buck-Abschaltung 4,4 V:** Die interne Eingangs-Unterspannungsabschaltung des TPS54202 schaltet bei steigender Spannung zwischen 3,9 und 4,4 V ein und bei fallender erst um 3,7 V (3,4–3,9 V) ab. Eingangsbereich laut Datenblatt: ab 4,5 V. Unter 4,4 V abschalten geht nur über den EN-Teiler. TI empfiehlt dafür mehr als 0,5 V Hysterese. Hinter der BAT46 liegen bei 5-V-Quelle nur etwa 4,7 V an. Stop 4,4 V und Start 4,65 V ergibt rund 0,25 V Hysterese, also deutlich unter der Empfehlung. **Entschieden (Chris, 10.11.2026): EN-Teiler, Stop 4,4 V, Start 4,65 V, Hysterese ca. 0,25 V.** Rechnung direkt am EN-Knoten (R4 oben nach VSYS, R5 unten nach GND, Ip = 0,7 µA vor und Ip + Ih = 2,25 µA nach dem Schwellwert, typische Schwellen 1,21 V / 1,19 V): **R4 = 110 kΩ, R5 = 38,3 kΩ (E96, 1 %)** ergibt typisch Start 4,61 V und Stop 4,36 V. Die früher hier genannten Werte 160 kΩ / 53 kΩ waren falsch (Gleichung des Datenblatts falsch gelesen) und sind ersetzt. Risiko: Die EN-Schwellen streuen laut Datenblatt (steigend bis 1,28 V, fallend ab 1,1 V). Im ungünstigen Fall liegt die Startschwelle bei etwa 4,9 V, über den ca. 4,7 V hinter der BAT46 an einer 5-V-Quelle. Der Buck startet dann an einer 5-V-Quelle eventuell nicht. Am Aufbau messen, bei Bedarf R4/R5 nachziehen.
2. **BAT46W 150 mA:** Beide Controller, OLED, INA226 und der Boost für VCONN laufen über VSYS. Strombedarf abschätzen, sonst Diode größer wählen. Bei C42432508 (PAKER) nennt LCSC 350 mA.
3. **AO4435 als Lastschalter:** Vgs(th) 3 V und Rdson nur bei 10 V angegeben. Bei Vgs-Maximum von 20 V muss das Gate bei 20 V am Eingang auf etwa 10 V unter Source gezogen werden. Das ist ein Teil des Entwurfs von Blatt 6, kein Grund gegen das Teil.
