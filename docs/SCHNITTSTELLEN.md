# Schnittstellen – verbindlicher Vertrag zwischen Hardware, Firmware und App

Diese Datei ist die einzige Quelle für alles, was zwei Bereiche gemeinsam betrifft. Alle Instanzen lesen sie vor Arbeitsbeginn. Änderungen nur nach den Regeln in der Wurzel-`CLAUDE.md`: Anfrage unten eintragen, Chris fragen, nach OK ändern und in der Änderungshistorie vermerken.

**Status-Begriffe:** **fest** = entschieden, nicht ohne Chris ändern. **Entwurf** = Vorschlag, der genannte Eigentümer darf ihn festlegen und setzt danach „fest“. **offen** = noch zu klären, Eigentümer klärt.

| Schnittstelle | Zwischen | Eigentümer | Abschnitt |
| --- | --- | --- | --- |
| Pins, Netze, Analogwerte | Hardware ↔ Firmware | Hardware | 1 |
| I2C-Bus und Registertabelle des Slaves | Master-FW ↔ Slave-FW (↔ Hardware für Adressen) | Firmware | 2 |
| Ablauf virtuelles Netzteil | Master-FW ↔ Slave-FW | Firmware | 3 |
| App-Protokoll | Master-FW ↔ App | Firmware und App gemeinsam | 4 |
| Firmware-Images und Flashen | Firmware ↔ App | App | 5 |

---

## 1. Hardware ↔ Firmware

### 1.1 Pinbelegung CH572D (QFN20) – Entwurf, gegen Datenblatt prüfen

| Pin | Master | Slave | Hinweis |
| --- | --- | --- | --- |
| PA0 / PA1 | USB D- / D+ (Eingangsbuchse) | USB D- / D+ (Ausgangsbuchse) | PA0 ist auch Debug-Pin |
| PA3 / PA7 | Komparator CMP_P0 = CC1, CMP_P1 = CC2 | wie Master | PA7 hat RST_-Funktion: prüfen |
| PA5 / PA6 | I2C SCL / SDA | I2C SCL / SDA | Alternative PA8/PA9 |
| PA4 | TX_DATA | TX_DATA | Daten an beide Sendekanäle |
| PA10 / PA11 | TX_OE1 (CC1) / TX_OE2 (CC2) | wie Master | aktiv-Pegel laut 74LVC125: OE low = treiben |
| PA2 / PA8 / PA9 | Taste 1 / 2 / 3 | LS_EN / DISCH_EN / BUZZER (PWM) | PA8 hat RST-Funktion: prüfen |
| ANT | Leiterbahnantenne | laut Datenblatt beschalten oder offen | kein GPIO |

Datenblatt-Prüfung Hardware (10.11.2026, CH572DS1 V1.1):

- **Pinmux:** Nach dem Einschalten sind alle Pins GPIO. Die Zuordnung der Tabelle oben ist mit dem Datenblatt vereinbar (PA3 = CMP_P0, PA7 = CMP_P1, PA5/PA6 = SCL/SDA, PA0/PA1 = UDM/UDP, PA4/PA2/PA8/PA9/PA10/PA11 frei als GPIO).
- **Komparator:** Der Minuspol ist PA2 oder die interne Referenz (Bit RB_CMP_SW[2] = 1 wählt CMP_VERF). Die Firmware muss die interne Referenz wählen, sonst blockiert der Komparator PA2 (Master Taste 1, Slave LS_EN). Einen Spiegelpin für den Komparatorausgang gibt es nicht (nur das Statusbit RB_APR_OUT_CMP und den Timer-Capture-Weg). Der Testpunkt muss per Firmware auf einen freien GPIO gespiegelt werden. Welchen, legt die Firmware fest.
- **PA7/PA8 und Reset:** PA8 ist die Reset-Eingangsfunktion RST, PA7 die Funktion RST_. Aktiv sind sie nur, wenn die Konfigurationsbits CFG_RESET_EN (Reset-Pin an) gesetzt sind, ausgewählt über CFG_RST_PIN_EN (1 = PA7, 0 = PA8). Der Werkszustand ist im Datenblatt nicht eindeutig lesbar. Zu prüfen am ersten Chip mit `wchisp info` (Status in R8_GLOB_CFG_INFO). Die App schreibt Konfigurationsbits nie (Abschnitt 5), daher gilt der Werkszustand.
- **BOOT-Pin:** Das Datenblatt nennt keinen BOOT-Pin. Im Schaltplan des nanoCH57x v1.0 liegt die BOOT-Taste am Netz USB_P (PA1/UDP, D+) mit 5,1-kΩ-Pull-up auf 3V3 (Lesart aus dem Schaltplan-PDF, nicht aus dem Datenblatt belegt). Annahme: Boot-Taste = D+ per Widerstand auf 3V3 beim Einschalten/Reset. Zu prüfen am Board.

- **Master-Boot-Taste (fest, 10.11.2026):** Master-Taste 1 (PA2) ist zugleich die Boot-Taste. Taste schaltet 3V3 auf einen Knoten, von dort ein Widerstand nach D+ (PA1) und eine Leitung mit Pull-down nach PA2. Firmware liest PA2 als normale Eingabetaste. PA2 ist auch CMP_N: Firmware muss die interne Referenz wählen (siehe Komparator oben). Aktiv-Pegel der Master-Tasten (fest, 10.11.2026): **Taste 1 (PA2) aktiv High** (Taste nach +3V3, 100 kΩ Pull-down extern, Diode BAT46W und 5,1 kΩ nach D+). **Taste 2 (PA8) und Taste 3 (PA9) aktiv Low** (Taste nach GND), die Firmware schaltet den internen Pull-up ein. PA8 ist so gelegt, weil ein aktiver Reset-Pin (Offen) bei Ruhepegel High sonst den Chip im Reset halten würde. I2C-Pull-ups 4,7 kΩ nach +3V3 sitzen am Master (Blatt mcu_master).

**Werkszustand am ersten Chip (fest, 26.11.2026, `wchisp info`):** Chip CH572 (ID 0x7213, 240 KiB Code-Flash), Bootloader-Version 02.30, USER_CFG = 0x403A0040: CFG_RESET_EN = 0 (kein externer Reset-Pin, PA7 und PA8 sind normale GPIOs), CFG_RST_PIN_EN = 0, CFG_IWDG_EN = 0 (Watchdog aus), CFG_BOOT_EN = 1 (Bootloader an), CFG_ROM_READ = 0x3A (Auslesen erlaubt). Boot über D+ bestätigt: mit gedrückter Boot-Taste meldet sich der Bootloader als USB 1A86:55E0. Unter Windows braucht er den WinUSB-Treiber (Zadig). wchisp 0.3.0 bekam keine Antwort, ein neuerer Stand funktioniert.

### 1.2 Netznamen – fest

VBUS_IN, VBUS_OUT, VSYS, +3V3, +5V_VCONN, GND, CC1_IN, CC2_IN, CC1_OUT, CC2_OUT, USB_IN_D+/D-, USB_OUT_D+/D-, I2C_SDA, I2C_SCL, LS_EN, DISCH_EN, INA_ALERT, BUZZER, TX_DATA_IN/OUT, TX_OE1/2_IN/OUT, CC1_IN_CMP, CC2_IN_CMP (Mittelabgriff des CC-Teilers am Eingang, an PA3/PA7 des Masters), CC1_OUT_CMP, CC2_OUT_CMP (dasselbe am Ausgang, Slave). Hardware-intern: CC1_IN_P, CC2_IN_P, CC1_OUT_P, CC2_OUT_P (CC hinter dem Schutz-MOSFET).

### 1.3 CC-Empfang – fest

- Teiler 1:2 aus 2 × 51 kΩ (1 %) je CC-Leitung, hinter dem Schutz-MOSFET, Mittelabgriff an PA3 bzw. PA7. Gleich an Master und Slave.
- Interne Komparatorreferenz: 16 Stufen zu 50 mV (50–800 mV), Register R32_CMP_CTRL.
- Komparator intern auf Timer-Capture (RB_CMP_CAP), Capture der Haltedauer pro Pegel, FIFO + DMA in einen Ringpuffer.

| Signal | Schwelle real | am Komparator | Referenzstufe |
| --- | --- | --- | --- |
| BMC-Empfang | 0,55 V | 0,275 V | 0,25 / 0,30 V |
| Master: Quelle angesteckt | 0,2 V | 0,1 V | 0,10 V |
| Master: Default / 1,5 A | 0,66 V | 0,33 V | 0,35 V |
| Master: 1,5 A / 3 A (SinkTxNG/Ok) | 1,23 V | 0,615 V | 0,60 V |
| Slave: Ra / Rd | 0,4 V | 0,2 V | 0,20 V |
| Slave: Rd / offen | 1,6 V | 0,8 V | 0,80 V |

Bei aktivem 3-A-Rp am Slave ist „offen“ nicht erkennbar: Abstecken nur in Phasen mit 12-kΩ-Rp auswerten.

### 1.4 CC-Senden – fest

74LVC125 an +3V3. Pro CC-Leitung zwei Kanäle: einer mit TX_DATA über ca. 150 Ω, einer mit Eingang fest auf GND über ca. 75 Ω. Ergibt ca. 1,1 V bei ca. 50 Ω. TX_OE1/TX_OE2 schalten beide Kanäle einer CC-Leitung, im Ruhezustand hochohmig. TX_OE1/TX_OE2 haben je 100 kΩ Pull-up nach +3V3 (Chris OK 10.11.2026), damit die Sendestufe vor der Initialisierung des Pins hochohmig bleibt. Firmware setzt die Pins vor dem ersten Senden auf High (aus) und treibt sie nur zum Senden auf Low.

### 1.5 Terminierung – fest

- Eingang (Master): Rd 5,1 kΩ fest.
- Ausgang (Slave): Rd standardmäßig in Hardware aktiv (Dead Battery, Rd in Serie mit N-MOSFET, Gate über Widerstand an CC). Rp pro CC einzeln über den Expander: 12 kΩ Grundwert (1,5 A) plus 7,5 kΩ parallel (3 A). Rp nie mehr Strom ansagen lassen, als das Netzteil bei 5 V liefert.
- Rd-Abschaltung (fest, 10.11.2026): Der Expander-Ausgang `RPx_12K_EN` (x = 1, 2) schaltet gleichzeitig den 12-kΩ-Rp und über einen 2N7002 das Gate der Dead-Battery-Rd-Schaltung auf Low. Rd ist damit aus, sobald der 12-kΩ-Rp einer CC-Leitung an ist. Der 7,5-kΩ-Zweig darf nur zusammen mit dem 12-kΩ-Zweig derselben Leitung eingeschaltet werden (Firmware). Rp liegt an +3V3 (12 kΩ = 1,5 A, 12 kΩ ∥ 7,5 kΩ = 4,6 kΩ = 3 A). Annahme von Hardware, bitte bei der Abnahme bestätigen.

### 1.6 XL9535 – Belegung fest (Reihenfolge unverändert übernommen, 10.11.2026), Eigentümer Hardware

| Port | Signal | Richtung |
| --- | --- | --- |
| P0_0 / P0_1 | VCONN1_EN / VCONN2_EN | Ausgang |
| P0_2 / P0_3 | RP1_12K_EN / RP1_7K5_EN | Ausgang |
| P0_4 / P0_5 | RP2_12K_EN / RP2_7K5_EN | Ausgang |
| P0_6 | BUZZER_EXP | Ausgang |
| P0_7 | LED_STATUS | Ausgang |
| P1_0 – P1_4 | BTN_U_UP, BTN_U_DN, BTN_I_UP, BTN_I_DN, BTN_OUT | Eingang |
| P1_5 – P1_7 | LED_OUT, LED_LAB, LED_CL | Ausgang |

Weitere Aktiv-Pegel (fest, 10.11.2026): **Labortaster `BTN_*` aktiv Low** (Taster nach GND, 10-kΩ-Pull-up nach +3V3 je Eingang, der XL9535 hat keine internen Pull-ups). **LED_STATUS, LED_OUT, LED_LAB, LED_CL aktiv High** (150 Ω nach LED nach GND, LEDs weiß 0603, im Eingangszustand aus). **BUZZER_EXP aktiv High** (4,7 kΩ auf die Basis, 100 kΩ Pull-down an der Basis). INT des XL9535 ist nicht angeschlossen. Der Master muss die Eingänge also pollen. Adresse 0x20 (A0 bis A2 an GND).
Aktiv-Pegel (fest, 10.11.2026): `VCONNx_EN`, `RPx_12K_EN` und `RPx_7K5_EN` sind **aktiv High**. Jeder Ausgang hat einen 100-kΩ-Pull-down (Blatt usb_out), dadurch sind VCONN und Rp nach dem Einschalten aus, solange der Expander die Pins noch als Eingänge führt. Nach dem Einschalten ist Rd an.
Startzustand per Pull-Widerständen: VCONN aus, Rp aus, LEDs aus. Hardware darf die Reihenfolge fürs Routing ändern, muss die Tabelle dann aktualisieren und auf „fest“ setzen. Aktiv-Pegel je Signal nennt die Hardware hier.

### 1.7 Leistungspfad – fest

- LS_EN (Slave PA2): Lastschalter aus 2 MOSFETs gegeneinander mit RC-Softstart. Startzustand aus. Aktiv-Pegel: **LS_EN aktiv High** (100-kΩ-Pull-down am Slave, fest, 10.11.2026). Die Gate-Ansteuerung zum Lastschalter legt Blatt power_path fest.
- DISCH_EN (Slave PA8): **aktiv Low** (100-kΩ-Pull-up am Slave, fest, 10.11.2026). Grund: PA8 hat die Reset-Funktion RST mit eingebautem Pull-up. Ruhepegel High = aus ist damit auch dann sicher, wenn der Reset-Pin ab Werk aktiv wäre (siehe 1.1). Schaltbarer Entladewiderstand an VBUS_OUT. Wert: **2 kΩ, als 2 × 1 kΩ 1206 in Reihe (R78, R79)** (fest, 11.11.2026, Chris). Bei 20 V sind das 10 mA und 0,2 W gesamt, 0,1 W je Widerstand. Mit C29 = 10 µF an VBUS_OUT ist die Zeitkonstante 20 ms (Keramik verliert bei 20 V Vorspannung deutlich Kapazität, dann schneller); von 20 V auf 0,8 V dauert es rund 65 ms. Maximale Einschaltdauer (Firmware): 2 s, danach wieder aus, auch wenn VBUS_OUT noch über 0,8 V liegt (thermisch wäre Dauerbetrieb unkritisch, die Regel bleibt als Schutz gegen hängende Firmware). Der Schalter besteht aus einem AO3400A (Gate über 2N7002 invertiert), bei fehlender 3V3 ist er aus.
- INA226 High-Side, VBUS direkt (max. 20 V), Alarm im Latch-Modus schaltet den Lastschalter in Hardware ab. Die Firmware quittiert den Alarm. Alarmschwelle nach MOSFET-Grenzwerten: Vorschlag Shunt-Überspannung 30 mV, das sind 6 A (Firmware: Register SOL = 12000, Mask/Enable mit SOL und Latch). Die Firmware muss den INA226 vor dem ersten LS_EN = High konfigurieren, sonst gibt es keinen Hardware-Schutz. Das ALERT-Signal (INA_ALERT) geht nur an das Gate des Lastschalters, nicht an einen Controller. Der Master erkennt den Alarm im Mask/Enable-Register des INA226. Lastschalter: zwei AO4435 gegeneinander (Source gemeinsam), Gate über 27 kΩ und 2N7002 nach GND, 100 kΩ und 220 nF Gate–Source. Daraus ergeben sich bei 5 V eine Vgs von rund −3,9 V und bei 20 V rund −15,7 V (Grenze ±20 V). Abschaltzeitkonstante ca. 22 ms, Einschalt ca. 6 ms. Shuntwert: **5 mΩ, 1 %, 2512 (fest, 10.11.2026)**. Firmware kalibriert damit den INA226 (Strom-LSB 0,5 mA bei Current_LSB = 0,5 mA, Bereich ±81,92 mV entspricht ±16 A).
- Lötlöcher Plus/Minus parallel zu VBUS_OUT/GND hinter Lastschalter und Shunt.

### 1.8 Sonstiges

- BUZZER: Transistor, Basis über je 4,7 kΩ von Slave-PA9 (PWM, Töne) und Expander P0_6 (nur an/aus). Unbenutzter Ausgang in Software auf Eingang.
- Testpunkte: CC1/CC2 an beiden Ports, TX_DATA_IN, TX_DATA_OUT und GND (TP1–TP7, Blatt io). Kein Testpunkt für einen Komparator-Spiegelpin: auf Master und Slave ist kein GPIO frei (siehe 1.1).

---

## 2. I2C-Bus und Registertabelle des Slaves

### 2.1 Bus – Adressen offen, Eigentümer Hardware

| Teilnehmer | Adresse (7 Bit) | Status |
| --- | --- | --- |
| OLED 0,96" (SSD1306) | 0x3C typisch | prüfen |
| INA226 | 0x40 (A0 = A1 = GND) | fest, 10.11.2026 |
| XL9535 | 0x20 (A0 = A1 = A2 = GND) | fest, 10.11.2026 |
| Slave-CH572 | Vorschlag 0x30 | Entwurf, Firmware |

Takt 400 kHz. Master ist einziger Bus-Master. Master pollt das Ereignisregister des Slaves alle 10 ms. Das Display wird in kleinen Häppchen aktualisiert, damit das Polling nie länger als 10 ms ausfällt.

### 2.2 Registertabelle des Slaves – Entwurf, Eigentümer Firmware

Alle Mehrbyte-Werte little-endian. W = Master schreibt, R = Master liest.

| Adresse | Name | Zugriff | Inhalt |
| --- | --- | --- | --- |
| 0x00 | FW_VERSION | R | Version der Slave-Firmware |
| 0x01 | EVENT | R, beim Lesen gelöscht | Bit0 NEW_REQUEST, Bit1 ATTACH, Bit2 DETACH, Bit3 HARD_RESET, Bit4 CABLE_INFO, Bit5 LAB_CONFLICT (Rd oder PD im Labormodus erkannt), Bit6 ERROR, Bit7 LOG_AVAILABLE |
| 0x02 | STATE | R | 0 UNATTACHED, 1 ATTACH_WAIT, 2 SEND_CAPS, 3 WAIT_REQUEST, 4 TRANSITION, 5 READY, 6 LAB, 7 PC_SINK (PC als Quelle, Programmierung), 8 ERROR |
| 0x03 | CMD | W | 1 SEND_CAPS, 2 TRANSITION_DONE, 3 TRANSITION_FAIL, 4 OUTPUT_OFF, 5 LAB_ENTER, 6 LAB_EXIT, 7 LAB_OUTPUT_ON, 8 ALERT_ACK, 9 BOOTLOADER (Ausgang aus, Neustart in den I2C-Bootloader) |
| 0x04–0x05 | I_MAX | W | Board-/Kabelgrenze in 10 mA |
| 0x06–0x07 | V_MIN | W | Untergrenze in mV (5000) |
| 0x08–0x09 | V_MAX | W | Obergrenze in mV (20000) |
| 0x0A | SRC_PDO_COUNT | W | Anzahl gültiger PDOs des Netzteils (0–7) |
| 0x0C | OUT_STATUS | R | Bit0 Ausgang an (Lastschalter), Bit1 Entladung an, Bit2 Watchdog ausgelöst (Ausgang wurde wegen fehlender Master-Abfrage abgeschaltet, löscht CMD ALERT_ACK oder LAB_ENTER), Bit3 Alarm (reserviert, INA226), Bit4 Entladung nicht verfügbar (Erstbestückung, siehe Hardware 1.7) |
| 0x10–0x2B | SRC_PDO[7] | W | Roh-PDOs des Netzteils, je 32 Bit. Der Slave bildet daraus seine Teilmenge |
| 0x30–0x33 | REQUEST_RDO | R | Roh-RDO des angeschlossenen Geräts |
| 0x34–0x35 | REQ_V | R | angeforderte Spannung in mV (bei PPS die Programmierspannung) |
| 0x36–0x37 | REQ_I | R | angeforderter Strom in 10 mA |
| 0x38 | CABLE | R | Bit0 E-Marker vorhanden, Bit1 5 A, Bit2 aktives Kabel |
| 0x3C–0x3F | CABLE_VDO | R | Roh-VDO des E-Markers |
| 0x40–0x41 | BUZZ_FREQ | W | Frequenz in Hz, 0 = aus |
| 0x42 | BUZZ_DUR | W | Dauer in 10 ms, Schreiben startet den Ton |
| 0x50–0x5F | DEBUG | R | freier RAM u16, max. Stack u16, CPU-Last u8 (%), Reserve u8, Laufzeit s u32, Retries u16, GoodCRC zu spät u16, Hard Resets u8, Reserve u8 |
| 0x70 | LOG_COUNT | R | Anzahl wartender Mitschnitt-Einträge |
| 0x71 | LOG_DATA | R | nächster Eintrag, 36 Byte: Zeit ms u32, Richtung/SOP u8, Objektanzahl u8, Header u16, bis 7 Objekte à 32 Bit |
| 0x80–0xFF | – | – | Reserve (0x90–0xE2 im I2C-Bootloader belegt, siehe unten) |

**I2C-Bootloader des Slaves (fest, 04.12.2026, am Board bestätigt):** Flash des Slaves: Bootloader ab 0x0000 (max. 8 KB), Firmware ab 0x2000. Der Bootloader antwortet auf derselben Adresse 0x30. Er bleibt aktiv nach CMD 9 BOOTLOADER (Marke 0xB0 in R8_GLOB_RESET_KEEP) oder wenn die **Gültigkeitsmarke** fehlt (16 Byte an 0x12000: Magic 0x4B4F5746, Länge, CRC-32, ~Länge; Firmware also max. 64 KB), sonst springt er direkt nach dem Reset in die Firmware. **Abbruchfest:** ERASE löscht zuerst die Marke, FINISH schreibt sie als Letztes, nach der CRC-Prüfung über das Flash; jeder Abbruch (Strom, Kabel, Programm) führt in den Bootloader, das Update wird einfach neu gestartet. WRITE nur nach ERASE, lückenlos aufsteigend; ein wiederholter Block wird nur verglichen. Der erste Datenblock (Offset 0) bleibt bis FINISH im RAM. Jedes Flash-Wort wird zwischen zwei Löschungen genau einmal programmiert (doppeltes Programmieren machte die Firmware unbrauchbar, Board 04.12.2026). Nach jedem Schreiben vergleicht er Flash und Puffer (sonst 0x82), nach FINISH prüft er die CRC über das ganze Flash (sonst 0x83). RUN startet die Firmware per Software-Reset. Signale am Summer: zwei hohe Pieptöne = Bootloader aktiv, ein tiefer Piepton = Firmware gestartet. Der USB-Werks-Bootloader im ROM bleibt unberührt und ist immer die Rettung.

| Adresse | Name | Zugriff | Inhalt |
| --- | --- | --- | --- |
| 0x00 | FW_VERSION | R | 0xB1 (Bit 7 gesetzt = Bootloader; die Firmware liefert Werte < 0x80) |
| 0x02 | STATE | R | 9 BOOTLOADER |
| 0x90 | BL_CMD | W | 1 ERASE, 2 WRITE, 3 FINISH (CRC prüfen, gültig machen), 4 RUN |
| 0x91 | BL_STATUS | R | 0 ok, 1 beschäftigt, 0x81 Adresse/Länge falsch, 0x82 Flash-Fehler, 0x83 CRC falsch |
| 0x92–0x95 | BL_ADDR | W | Offset in der Firmware u32 (Vielfaches von 4); Schreiben leert den Datenpuffer |
| 0x96–0x99 | BL_LEN | W | Länge der Firmware u32 (Vielfaches von 4) |
| 0x9A–0x9D | BL_CRC | W | CRC-32 (zlib) über die ganze Firmware |
| 0x9E | BL_DATA | W | Datenpuffer bis 64 Byte, der Registerzeiger bleibt hier stehen |
| 0x9F | BL_COUNT | R | Bytes im Datenpuffer |
| 0xA0–0xDF | BL_BUFRD | R | Datenpuffer zurücklesen (Diagnose) |
| 0xE0–0xE2 | BL_DIAG | R | Zähler Overrun, Busfehler, empfangene Bytes (Diagnose, laufen über) |

---

## 3. Ablauf virtuelles Netzteil – fest (Zeiten: Entwurf, Firmware)

1. Gerät schickt Request an den Slave.
2. Slave prüft gegen sein eigenes Angebot und antwortet sofort selbst mit Accept (innerhalb der PD-Antwortzeit) oder Reject. Bei Accept: EVENT.NEW_REQUEST, STATE = TRANSITION.
3. Master liest beim nächsten Polling (≤ 10 ms) REQ_V/REQ_I, verhandelt oben mit dem Netzteil und wartet dessen PS_RDY ab.
4. Master schreibt CMD = TRANSITION_DONE. Erst dann sendet der Slave PS_RDY an das Gerät.
5. Schlägt Schritt 3 fehl oder dauert länger als ca. 400 ms, schreibt der Master TRANSITION_FAIL. Was der Slave dann sendet (Soft Reset oder Hard Reset), legt die Firmware fest und trägt es hier ein.

Weitere Regeln:
- Ändern sich die Netzteil-Angebote, schreibt der Master neue SRC_PDO und CMD = SEND_CAPS.
- Der Master hält oben die PPS-Keepalives (spätestens alle 10 s) unabhängig vom Gerät unten.
- Nach einem Hard Reset starten beide Controller aus jedem Zustand neu (VBUS fällt kurz weg).
- Labormodus: Master verhandelt oben per PPS, schreibt LAB_ENTER und nach Bestätigung des Nutzers LAB_OUTPUT_ON. Erkennt der Slave Rd oder PD-Nachrichten, setzt er LAB_CONFLICT und schaltet nicht durch.

---

## 4. App-Protokoll Master ↔ App – Entwurf, Eigentümer Firmware und App gemeinsam

### 4.1 Transport – fest

- **Bluetooth:** GATT-Dienst nach dem Muster des Nordic UART Service, ein Kanal Master → App (Notify), einer App → Master (Write). Eigene 128-Bit-UUIDs (**fest, 27.11.2026, Firmware**):
  - Dienst `01640001-432b-4cdc-825c-77bc63fb491c`
  - RX (App → Master, Write und Write Without Response) `01640002-432b-4cdc-825c-77bc63fb491c`
  - TX (Master → App, Notify) `01640003-432b-4cdc-825c-77bc63fb491c`
  - Die Dienst-UUID steht in der Werbung (für den Filter in Web Bluetooth), der Name „theBrutzler Penoid“ in der Scan-Antwort und als GAP-Gerätename (geändert 27.11.2026, vorher „PD-Board“; die App sollte nach der Dienst-UUID filtern, nicht nach dem Namen). Kein Pairing und kein Bonding, die Autorisierung läuft über den Tastendruck am Board (4.4). Notify-Pakete sind höchstens MTU − 3 Byte groß (ohne MTU-Austausch 20 Byte).
- **USB:** USB-CDC am Master, App per Web Serial.
- Beide Wege tragen denselben Bytestrom mit denselben Rahmen. Bluetooth-Pakete dürfen Rahmen beliebig zerteilen, der Empfänger setzt über Startbyte und Länge zusammen.
- Debug-Text geht nicht roh über CDC, sondern als Rahmentyp LOG_TEXT.

### 4.2 Rahmen – Entwurf

`0xA5 | Typ u8 | Länge u8 | Nutzdaten (0–255 Byte) | CRC-8`

CRC-8 Polynom 0x07, Startwert 0x00, über Typ, Länge und Nutzdaten. Mehrbyte-Werte little-endian.

### 4.3 Rahmentypen – Entwurf

| Typ | Name | Richtung | Inhalt | Rate |
| --- | --- | --- | --- | --- |
| 0x01 | MEAS | M → A | U mV u16, I mA u16, U_soll mV u16, I_soll mA u16 | ca. 10 Hz |
| 0x02 | STATUS | M → A | Flags u16 (Netzteil da, Gerät da, Kabel 5 A, Ausgang an, Labormodus, Strombegrenzung aktiv, autorisiert), Vertragsart u8 (Fest/PPS), Vertrag U mV u16 / I mA u16, BT-RSSI i8 | bei Änderung |
| 0x03 | SRC_CAPS | M → A | Anzahl u8, Roh-PDOs u32 | bei Änderung |
| 0x04 | PD_LOG | M → A | Port u8 (0 Eingang, 1 Ausgang), Eintrag wie LOG_DATA (Abschnitt 2.2) | pro Nachricht |
| 0x05 | DEBUG | M → A | 16 Byte Master + 16 Byte Slave, Aufbau wie DEBUG (2.2) | auf Anfrage, ca. 1 Hz |
| 0x06 | DISPLAY | M → A | Format u8 = 2 (Werte, fest 04.12.2026): 18 Byte Nutzdaten, Aufbau siehe „Werteformat DISPLAY“ unten. Format 1 (Rohdaten: Offset u16, 128 Byte je Seite) bleibt gültig, die App zeigt es weiter an; der Master sendet es im Normalbetrieb nicht mehr. Format 0 (Textzeilen) entfällt. | alle 300 ms nur bei Änderung, immer nach dem Verbinden und auf GET_FULL_STATE |
| 0x07 | LOG_TEXT | M → A | UTF-8-Text | nach Bedarf |
| 0x08 | KEY | M → A | Tasten des Boards (fest, siehe 4.5): Zustand u8, Langdruck u8 | bei Änderung, dazu auf GET_FULL_STATE |
| 0x80 | CMD | A → M | Folgenummer u8, Befehl u8, Parameter | – |
| 0x81 | ACK | M → A | Folgenummer u8, Ergebnis u8 (0 ok, 1 Grenze verletzt, 2 nicht erlaubt, 3 nicht autorisiert, 4 Slave antwortet nicht, 5 Slave meldet Fehler) | auf jedes CMD |

Befehle in CMD: 0x01 SET_V (mV u16), 0x02 SET_I (mA u16), 0x03 OUTPUT_ON, 0x04 OUTPUT_OFF, 0x05 LAB_ENTER, 0x06 LAB_EXIT, 0x07 GET_FULL_STATE, 0x08 GET_DEBUG. Neu (fest, 4.5): 0x09 KEY (Taste u8, Art u8): löst die Funktion einer Taste des Boards aus. Slave-Update (fest, 4.6, nur über USB): 0x0A SLAVE_BOOT, 0x0B SLAVE_ERASE, 0x0C SLAVE_WRITE, 0x0D SLAVE_FINISH, 0x0E SLAVE_RUN.

**Werteformat DISPLAY (fest, 04.12.2026, Chris OK):** Nutzdaten 18 Byte, little-endian: `Format u8 = 2`, `Zustand u8` (Bit 0 INA226 ok, Bit 1 Labormodus, Bit 2 BLE verbunden, Bit 3 BLE autorisiert, Bit 4 USB konfiguriert, Bit 5 Ausgang an, Bit 6–7 = 0), `U mV u16`, `I mA i16` (begrenzt auf ±32767), `P mW u32`, `U_soll mV u16`, `I_soll mA u16` (beide 0 außerhalb des Labormodus), `RSSI i8`, `INA-Fehler i8` (letzter Fehlercode), `I2C-Fehler u16` (Zähler), **seit 11.12.2026 (Chris OK) 5 Byte mehr, insgesamt 23:** `Vertrag mV u16`, `Vertrag mA u16` (Strom des Vertrags am Eingang), `Vertragsart u8` (0 keiner, 1 Fest, 2 PPS). Die App darf kürzere Rahmen (18 Byte) weiter lesen und zeigt dann „Vertrag: --“. Es sind genau die Werte, aus denen der Master sein OLED-Bild baut (`renderPage()` in `master/src/ui.c`), im selben Augenblick erfasst. Die App zeichnet daraus das Bild selbst, mit derselben 8×8-Schrift, denselben Texten und derselben Formatierung (Nachkommastellen abgeschnitten, nicht gerundet). Senden: am Ende jeder Display-Runde (alle 300 ms), nur wenn sich die 18 Byte gegenüber dem letzten gesendeten Rahmen dieses Wegs (USB, Bluetooth) geändert haben; nach dem Verbinden und auf GET_FULL_STATE immer. Ein Rahmen, der nicht in den Sendepuffer passt, wird in der nächsten Runde erneut versucht. **Jede Änderung der Display-Anzeige im Master (Texte, Positionen, neue Werte) ist eine Änderung dieses Formats** und braucht eine Änderungsanfrage, weil die App das Layout nachbildet (`app/src/oled.ts`).

**Bildformat DISPLAY Format 1 (fest, 01.12.2026, Chris OK „Rohdaten“; seit 04.12.2026 nur noch für Sonderfälle, Normalbetrieb Format 2):** 128 × 64 Pixel, 1 Bit pro Pixel, SSD1306-Seitenaufbau: 8 Seiten (Pages) zu je 128 Byte, Seite 0 oben. Ein Byte sind 8 senkrecht übereinanderliegende Pixel einer Spalte, **Bit 0 ist das oberste Pixel**, Bit 7 das unterste, 1 = Pixel an. Das ist exakt der Inhalt, den der Master ins OLED schreibt. Spalte 0 ist links. Der Master schickt nach einer Änderung nur die geänderten Seiten und merkt sich das je Verbindung (USB, Bluetooth) getrennt. Nach dem Verbinden und als Antwort auf GET_FULL_STATE kommen alle 8 Seiten. Über Bluetooth (20-Byte-Pakete, Sendepuffer klein) können sich die 8 Seiten über einige Sekunden verteilen. Seiten, die nicht in den Sendepuffer passen, werden später erneut gesendet, es gehen keine Teile verloren. Zeitlich zwischen den Seiten kann sich das Bild ändern, die Anzeige der App sieht dann kurz Teile von zwei Zuständen.

### 4.4 Regeln – fest

- Eine neue Bluetooth-Verbindung ist erst autorisiert, wenn sie am Board per Tastendruck bestätigt wurde: Taste „Spannung minus“ (U−, BTN_U_DN) drücken (festgelegt 01.12.2026, Chris). Das Board zeigt dazu „BT: U- druecken!“ und setzt nach dem Druck das Flag „autorisiert“ im STATUS. Die Autorisierung gilt bis zum Ende der Verbindung, jede neue Verbindung muss neu bestätigt werden. Bis dahin sendet der Master MEAS und STATUS und beantwortet die reinen Abfragen GET_FULL_STATE und GET_DEBUG normal (ACK 0, danach STATUS, SRC_CAPS bzw. DEBUG; geändert 01.12.2026). Alle Steuerbefehle (SET_V, SET_I, OUTPUT_ON, OUTPUT_OFF, LAB_ENTER, LAB_EXIT) beantwortet er mit Ergebnis 3, solange die Verbindung nicht autorisiert ist. Das Flag „autorisiert“ im STATUS gilt je Verbindung. USB-Verbindungen sind sofort autorisiert.
- OUTPUT_ON schickt die App nur nach Bestätigung durch den Nutzer in der App.
- Der Master prüft jeden Sollwert gegen Netzteil-Angebot und Board-Grenzen (min. 5 V, max. 20 V, Strom nach Kabel).
- Verbindungsabbruch ändert nichts am Ausgang.

---

### 4.5 Tasten und Labormodus – fest (Chris OK 01.12.2026, Firmware und App gemeinsam)

Die fünf Labortasten des Boards gehen an die App und lassen sich von der Webseite aus bedienen. Die Webseite löst über einen Befehl exakt dieselbe Funktion aus wie die echte Taste (gleicher Codepfad im Master, gleiche Grenzen). Die App muss Schrittweiten und Grenzen nicht kennen.

**Tasten (Bit-Nummer, gilt im KEY-Rahmen und in CMD KEY):**

| Bit | Taste | Beschriftung am Board / Schaltplan |
| --- | --- | --- |
| 0 | V+ | Spannung plus (BTN_U_UP) |
| 1 | V− | Spannung minus (BTN_U_DN) |
| 2 | I+ | Strom plus (BTN_I_UP) |
| 3 | I− | Strom minus (BTN_I_DN) |
| 4 | LABOR | Labornetzteil-Modus (BTN_OUT) |

**Master → App: KEY (0x08), 2 Byte Nutzdaten.**
- Byte 0: **Zustand**, Bit n = 1, wenn Taste n gedrückt ist (entprellt, 60 ms).
- Byte 1: **Langdruck**, Bit n = 1, wenn Taste n seit mindestens 1,0 s gedrückt ist. Das Bit fällt mit dem Loslassen.
- Gesendet bei jeder Änderung von Byte 0 oder 1 und einmal als Teil der Antwort auf GET_FULL_STATE. Kein Dauerstrom. Über Bluetooth wie alle Rahmen nur bei autorisierter oder zumindest verbundener Verbindung (Notify), wie MEAS.
- Die Wirkung der Taste sieht die App in den bestehenden Rahmen: Sollwerte in MEAS (U_soll, I_soll), Labor und Ausgang in den STATUS-Flags (Bit 4 Labormodus, Bit 3 Ausgang an). KEY dient der Anzeige (Taste leuchtet in der App) und der Rückmeldung.

**App → Master: CMD KEY (Befehl 0x09), Parameter: Taste u8 (Bit-Nummer 0 bis 4), Art u8 (0 = kurzer Druck bzw. ein Schritt, 1 = langer Druck).**
- Wirkt wie die echte Taste. Eine gehaltene Taste auf der Webseite sendet etwa alle 100 ms einen CMD KEY mit Art 0 (nach 500 ms Haltezeit), damit sich Auto-Repeat wie am Board anfühlt.
- Braucht Autorisierung (wie alle Steuerbefehle, Ergebnis 3, solange die Bluetooth-Verbindung nicht bestätigt ist).
- ACK-Ergebnis: 0 = ausgeführt, 1 = Grenze erreicht (Sollwert am Anschlag, Taste wirkt nicht weiter), 2 = nicht erlaubt (z. B. V+ außerhalb des Labormodus, Ausgang ohne Hardware), 3 = nicht autorisiert.
- Direkteingaben bleiben über SET_V und SET_I möglich (mV bzw. mA als u16, little-endian, außerhalb des Labormodus Ergebnis 2).

**Funktion der Tasten (fest, Chris OK 01.12.2026):**
- **V+ / V−:** Im Labormodus Sollspannung ± 100 mV, Grenzen 5000 bis 20000 mV. Gehalten: nach 0,5 s Auto-Repeat, 10 Schritte pro Sekunde. Außerhalb des Labormodus ohne Wirkung (Ergebnis 2).
- **I+ / I−:** Im Labormodus Sollstrom ± 100 mA, Grenzen 100 bis 5000 mA, gleicher Auto-Repeat. Außerhalb des Labormodus ohne Wirkung.
- **LABOR, langer Druck (≥ 1,0 s):** Labormodus ein oder aus. Beim Einschalten stehen die Sollwerte auf 5000 mV und 1000 mA. Das Einschalten ist nur eine Absicht, der Ausgang bleibt aus, bis er bewusst eingeschaltet wird (Ablauf in 3).
- **LABOR, kurzer Druck im Labormodus:** Ausgang ein oder aus. Heute noch ohne Funktion (kein Lastschalter, kein PD-Stack), der Master antwortet bei CMD KEY mit Ergebnis 2.
- Die Taste V− bestätigt außerdem eine wartende Bluetooth-Verbindung (4.4). Dieser Druck wird dafür verbraucht und ändert die Spannung nicht.
- Für die Prüfung gegen das Netzteil-Angebot (3) gilt: Solange kein PD-Stack läuft, prüft der Master Sollwerte nur gegen die Board-Grenzen oben.

**Display:** Im Labormodus zeigt die Zeile „Vertrag“ stattdessen „LABOR 12.3V 1.5A“ (Sollwerte). Die App bekommt dazu den DISPLAY-Rahmen Format 2 (Werte, Bit 1 Labormodus, U_soll, I_soll).

### 4.6 Slave-Update über den Master – fest (Chris OK 04.12.2026, am Board bestätigt)

Die Slave-Firmware wird über die **Eingangsbuchse** erneuert: PC/App → USB-CDC → Master → I2C → I2C-Bootloader des Slaves (2.2). Boot-Taste, Rd an der Ausgangsbuchse und Zadig braucht man dafür nicht. Einmalig muss `slave.hex` (Bootloader + Firmware) über den USB-Werks-Bootloader am Ausgang geflasht sein (Abschnitt 5); danach nur noch, wenn sich der Bootloader selbst ändert.

**Befehle** (CMD 0x80, nur über USB; über Bluetooth ACK 2). Der Master nimmt immer nur einen Befehl an, ein zweiter vor dem ACK bekommt ACK 2. Das ACK kommt erst, wenn der Slave fertig ist. Fehlertexte kommen zusätzlich als LOG_TEXT.

| Befehl | Name | Parameter | Wirkung, ACK | Zeitlimit (App) |
| --- | --- | --- | --- | --- |
| 0x0A | SLAVE_BOOT | – | Labormodus verlassen, Ausgang aus, normale Slave-Abfrage ruht. Ist der Slave schon im Bootloader (FW_VERSION Bit 7): sofort ACK 0. Sonst CMD 9 an den Slave, warten bis 1,5 s auf den Bootloader. ACK 4, wenn er nicht antwortet. | 4 s |
| 0x0B | SLAVE_ERASE | Länge u32, CRC-32 u32 (zlib, über das ganze Image) | Löscht die Firmware-Fläche (4-KB-Sektoren). Länge > 0, Vielfaches von 4, max. 0x3A000. | 15 s |
| 0x0C | SLAVE_WRITE | Offset u32, 4–64 Byte Daten (Vielfaches von 4) | Schreibt einen Block. Der Master prüft nach der Übertragung den Pufferstand des Slaves und wiederholt bis zu 3-mal. Offsets aufsteigend, Block 0 zuerst. | 2 s |
| 0x0D | SLAVE_FINISH | – | CRC prüfen, ersten Block und Gültigkeitsmarke schreiben, Firmware damit gültig. ACK 5 bei falscher CRC. | 3 s |
| 0x0E | SLAVE_RUN | – | Slave startet die Firmware, normale Slave-Abfrage wieder an. | 3 s |

ACK-Ergebnisse: 0 ok, 2 nicht erlaubt (falscher Weg, falsche Parameter, kein SLAVE_BOOT davor, Befehl läuft noch), 4 Slave antwortet nicht, 5 Slave meldet Fehler (Code im LOG_TEXT: 0x81 Adresse/Länge, 0x82 Flash, 0x83 CRC).

**Ablauf:** SLAVE_BOOT → SLAVE_ERASE(Länge, CRC) → SLAVE_WRITE(Offset, 64 Byte) für das ganze Image (das Image vorher mit 0xFF auf ein Vielfaches von 4 auffüllen) → SLAVE_FINISH → SLAVE_RUN. Bei fehlendem ACK darf ein SLAVE_WRITE mit gleichem Offset und gleichen Daten wiederholt werden. Danach meldet der Master „Slave gefunden … FW-Version“ im LOG_TEXT.

**Abbruch:** Kommt 10 s lang kein Update-Befehl, schaltet der Master die normale Slave-Abfrage wieder ein. Nach ERASE ist die alte Firmware gelöscht; der Slave bleibt dann im I2C-Bootloader (auch nach Aus/Ein, zwei hohe Pieptöne) und wird mit einem neuen Durchlauf beschrieben. Kein USB-Flash nötig.

**Rahmenlänge:** Über USB nimmt der Master CMD-Rahmen bis 72 Byte Nutzdaten an (Folgenummer, Befehl, Offset, 64 Byte Daten = 70 Byte). Der USB-Empfang hat Flusskontrolle, es gehen keine Bytes verloren. Über Bluetooth bleibt es bei 16 Byte.

**Werkzeuge:** PC: `python firmware/tools/slaveflash.py [COMx] [Image]` (Standard `firmware/build/slave_app.bin`; `logview.py` darf nicht gleichzeitig laufen). App: kann den Ablauf später über Web Serial übernehmen (Image `slave_app.bin` aus dem Manifest, Art `update`).

### 4.7 USB-Bootloader des Masters (Web Serial) – fest (Chris OK 04.12.2026, am Board noch nicht geprüft)

Die Master-Firmware lässt sich über den virtuellen COM-Port der **Eingangsbuchse** erneuern, ohne Boot-Taste und ohne WinUSB-Treiber (Zadig). Die Web-App kann das per Web Serial; PC-Werkzeug: `python firmware/tools/masterflash.py [COMx] [Image]`.

**Flash:** USB-Bootloader ab 0x0000 (max. 12 KB, heute ca. 6,8 KB), Firmware ab **0x4000** (max. 224 KB bis 0x3C000). Der Bootloader bleibt aktiv nach CMD MASTER_BOOT (Marke 0xB0 in R8_GLOB_RESET_KEEP) oder wenn die **Gültigkeitsmarke** fehlt (16 Byte an 0x3000: Magic 0x4B4F5746, Länge, CRC-32, ~Länge; Bootloader also max. 12 KB), sonst springt er direkt nach dem Reset in die Firmware. Aus/Ein startet wieder die Firmware (die Marke überlebt nur einen Software-Reset). **Abbruchfest und Flash-Regeln wie beim Slave (2.2):** ERASE löscht zuerst die Marke, FINISH schreibt sie zuletzt, erster Block bis FINISH im RAM, jedes Flash-Wort nur einmal programmiert, Prüfung nach jedem Schreiben, CRC nach FINISH. Der USB-Werks-Bootloader (Boot-Taste) bleibt die Rettung.

**USB:** Der Bootloader meldet sich mit derselben VID/PID wie die Firmware (1209:0001, Produktname „PD-Board Bootloader“ statt „PD-Board Master“). Beim Wechsel Firmware ↔ Bootloader trennt sich das Gerät und meldet sich neu an; die App muss den Port neu öffnen (`navigator.serial.getPorts()` liefert ihn wieder, ohne neue Auswahl durch den Nutzer, sofern Chrome die Freigabe an VID/PID bindet; am Board prüfen).

**Rahmen und Befehle:** wie 4.2/4.3 (CMD 0x80, ACK 0x81, LOG_TEXT 0x07). Neu:

| Befehl / Typ | Name | Parameter / Inhalt | Wirkung | Zeitlimit (App) |
| --- | --- | --- | --- | --- |
| CMD 0x0F | MASTER_BOOT | – | Firmware: nur über USB (BLE ACK 2), Labormodus aus, Ausgang aus, ACK 0, nach 50 ms Neustart in den Bootloader. Bootloader: ACK 0. | 2 s |
| CMD 0x07 | GET_FULL_STATE | – | Im Bootloader: ACK 0, danach BOOT_INFO. (Die Firmware schickt nie BOOT_INFO; daran erkennt die App, wer läuft.) | 2 s |
| Typ 0x09 | BOOT_INFO | Version u8, APP_BASE u32, max. Länge u32, Firmware gültig u8, max. Daten je WRITE u8 (128) | nur vom Bootloader, 11 Byte | – |
| CMD 0x10 | MASTER_ERASE | Länge u32, CRC-32 u32 (zlib, über das ganze Image) | Löscht die Fläche in 4-KB-Sektoren. Länge > 0, Vielfaches von 4. | 20 s |
| CMD 0x11 | MASTER_WRITE | Offset u32, 4–128 Byte Daten (Vielfaches von 4) | Blöcke lückenlos aufsteigend ab Offset 0. Ein schon geschriebener Block (Wiederholung nach verlorenem ACK) wird nur verglichen: gleich → ACK 0, sonst ACK 2. | 2 s |
| CMD 0x12 | MASTER_FINISH | – | CRC prüfen, ersten Block schreiben, ganze CRC erneut prüfen, Gültigkeitsmarke schreiben. | 5 s |
| CMD 0x13 | MASTER_RUN | – | ACK 0, dann Neustart in die Firmware. ACK 2, wenn keine gültige oder eine halb geschriebene Firmware da ist. | 3 s |

ACK-Ergebnisse neu: 6 Flash-Fehler, 7 CRC falsch (Text zusätzlich als LOG_TEXT). In der Firmware beantwortet der Master 0x10–0x13 mit ACK 2.

**Ablauf (App):** GET_FULL_STATE → kommt BOOT_INFO, ist der Bootloader schon aktiv; sonst MASTER_BOOT, Port schließen, auf die Neuanmeldung warten (bis ca. 8 s), Port neu öffnen, GET_FULL_STATE → BOOT_INFO. Dann MASTER_ERASE(Länge, CRC) → MASTER_WRITE(Offset, 128 B) für das ganze Image (mit 0xFF auf ein Vielfaches von 4 auffüllen) → MASTER_FINISH → MASTER_RUN. Danach meldet sich die Firmware neu an. Bricht der Ablauf nach ERASE ab, bleibt der Master im Bootloader (auch nach Aus/Ein) und wird mit einem neuen Durchlauf beschrieben. Während des Updates läuft am Master nichts anderes: kein Display, kein BLE, Ausgang aus.

---

## 5. Firmware-Images und Flashen – Entwurf, Eigentümer App

- Der Firmware-Build legt `firmware/build/master.bin`, `firmware/build/slave.bin` (plus `.hex`), `firmware/build/slave_app.bin` und `firmware/build/manifest.json` ab. Manifest je Image: Name, Ziel (master/slave), Art (`full` = komplettes Image für den USB-Werks-Bootloader, `update` = nur Slave-Firmware für das Update über den Master, 4.6), Version, Datei, Hex-Datei (oder null), Größe, SHA-256.
- Fest (4.7): `master.bin/.hex` = USB-Bootloader (ab 0x0000) + Master-Firmware (ab 0x4000), über die Eingangsbuchse mit Boot-Taste (Werks-Bootloader). `master_app.bin` = nur die Master-Firmware (Offset 0 = Adresse 0x4000), per Web Serial über den USB-Bootloader (Manifest-Art `update`).
- `slave.bin/.hex` = I2C-Bootloader (ab 0x0000) + Slave-Firmware (ab 0x2000), über die Ausgangsbuchse mit Boot-Taste. `slave_app.bin` = nur die Slave-Firmware (Offset 0 = Adresse 0x2000), über die Eingangsbuchse und den Master (4.6). Der übliche Weg für den Slave ist ab jetzt 4.6.
- Die App übernimmt die Images per Kopierskript (`app/scripts/copy-firmware.mjs`, läuft bei `npm run dev`/`build` und bei jedem Laden des Manifests, von Hand `npm run fw`) nach `app/public/firmware/`. Es liest nur `firmware/build/manifest.json` und die dort genannten Dateien, prüft Größe und SHA-256 und lässt Images weg, die nicht zum Manifest passen (die App zeigt den Grund an). **Bitte an die Firmware: Das Manifest nach jedem Build mit aktualisieren**, sonst bietet die App das neue Image nicht an. Mehrere Varianten pro Ziel möglich (z. B. Tamaguino, Labornetzteil).
- Die App flasht Art `update` per Web Serial (Reiter Firmware): Slave über den Master nach 4.6, Master über seinen USB-Bootloader nach 4.7 (mit Neuanmeldung des COM-Ports und Hinweis „Board neu starten“ am Ende). Art `full` per WebUSB über den Werks-Bootloader. Zusätzlich lassen sich HEX/BIN-Dateien temporär im Browser laden (nur Speicher).
- Die App flasht per WebUSB über den Werks-USB-Bootloader (WCH-ISP-Protokoll, Vorbild wchisp). Master über die Eingangsbuchse, Slave über die Ausgangsbuchse, jeweils mit Boot-Taste. Unter Windows braucht WebUSB den WinUSB-Treiber (Zadig).
- Konfigurationsbits schreibt die App nie, damit Bootloader und Reset nicht abgeschaltet werden können.

---

## Änderungshistorie

| Datum | Bereich | Änderung |
| --- | --- | --- |
| 09.11.2026 | alle | Erste Fassung aus der gemeinsamen CLAUDE.md. Registertabelle, Rahmenformat und Expander-Belegung als Entwurf ergänzt. |
| 10.11.2026 | Hardware | 1.1: Datenblatt-Prüfung ergänzt (Pinmux, Komparator-Minuspol PA2, kein Spiegelpin, Reset-Funktion PA7/PA8, BOOT vermutlich an D+). Status bleibt Entwurf. |
| 10.11.2026 | Hardware | 1.7: Shunt 5 mΩ fest. 2.1: INA226 = 0x40, XL9535 = 0x20 fest (OLED 0x3C und Slave 0x30 bleiben wie eingetragen). |
| 10.11.2026 | Hardware | 1.1: Master-Taste 1 (PA2) ist zugleich Boot-Taste, mit Abgriff auf D+. |
| 10.11.2026 | Hardware | 1.6: Expander-Belegung fest, Aktiv-Pegel der Labortaster, LEDs und BUZZER_EXP, INT offen. |
| 10.11.2026 | Hardware | 1.7: Entladewiderstand 680 Ω/1 W (Entwurf, max. 2 s), Alarmschwelle 6 A als Vorschlag, Lastschalter-Aufbau, INA_ALERT nur an das Gate. |
| 10.11.2026 | Hardware | 1.7: LS_EN aktiv High (Pull-down), DISCH_EN aktiv Low (Pull-up) am Slave. |
| 10.11.2026 | Hardware | 1.5: Rd-Abschaltung geklärt (RPx_12K_EN schaltet Rd mit ab, Rp an +3V3). 1.6: Aktiv-Pegel VCONN/Rp aktiv High, 100-kΩ-Pull-downs. |
| 10.11.2026 | Hardware | 1.1: Aktiv-Pegel der Master-Tasten (Taste 1 High, Tasten 2 und 3 Low), I2C-Pull-ups 4,7 kΩ am Master. |
| 10.11.2026 | Hardware | 1.4: 100-kΩ-Pull-ups auf TX_OE1/TX_OE2 nach +3V3 (Chris OK). |
| 17.11.2026 | Hardware | 1.6: LED-Vorwiderstand 150 Ω statt 330 Ω, alle vier LEDs weiß 0603 (Chris OK). Aktiv-Pegel und Startzustand unverändert. |
| 17.11.2026 | Hardware | 1.2: Netznamen der CC-Teiler-Abgriffe (CC1/2_IN_CMP, CC1/2_OUT_CMP) und der Hardware-internen CC-Netze hinter dem Schutz-MOSFET (CC1/2_IN_P, CC1/2_OUT_P) ergänzt (Chris OK). |
| 17.11.2026 | Hardware | 1.8: Testpunkt „Komparator-Spiegelpin“ gestrichen, Testpunkte TP1–TP7 benannt (Chris OK). |
| 17.11.2026 | Hardware | 1.2: USB-Netznamen an den Schaltplan angeglichen: USB_IN_D+/D- und USB_OUT_D+/D- statt …_DP/DM (Umbenennung vom 14.11.2026, war in dieser Fassung nicht nachgetragen; Chris OK). |
| 17.11.2026 | Hardware | 1.7: Entladewiderstand an den Schaltplan angeglichen: 2 kΩ (2 × 1 kΩ 1206, R78/R79, seit 11.11.2026) statt 680 Ω/1 W, Zeitkonstante 20 ms mit 10 µF; Firmware-Grenze 2 s unverändert (Chris OK). |
| 26.11.2026 | Hardware | 1.1: Werkszustand der Konfigurationsbits am ersten Chip eingetragen (kein Reset-Pin, PA7/PA8 GPIO, Watchdog aus, Bootloader an), Boot über D+ bestätigt, offener Punkt erledigt. Hinweis Firmware/App: wchisp 0.3.0 bekam vom Bootloader 02.30 keine Antwort, ein neuerer Stand funktioniert. |
| 27.11.2026 | Firmware | 4.1: BLE-UUIDs festgelegt (Dienst/RX/TX `0164000x-432b-4cdc-825c-77bc63fb491c`), Werbung mit Dienst-UUID, kein Pairing/Bonding. |
| 27.11.2026 | Firmware | 4.1: BLE-Name auf „theBrutzler Penoid“ geändert (Wunsch Chris), UUIDs unverändert. |
| 01.12.2026 | Firmware | 4.4: Abfragen GET_FULL_STATE und GET_DEBUG werden auch ohne Autorisierung beantwortet, Steuerbefehle bleiben bei Ergebnis 3; „autorisiert“-Flag je Verbindung (Chris OK 01.12.2026). |
| 01.12.2026 | Firmware | 4.3: DISPLAY-Format festgelegt: Format 1, Rohdaten, Offset u16, eine Seite (128 Byte) je Rahmen, SSD1306-Seitenaufbau, Bit 0 oben, nur geänderte Seiten, alle 8 nach dem Verbinden und auf GET_FULL_STATE (Anfrage der App, Chris OK). Bitreihenfolge von der Firmware bestätigt. |
| 01.12.2026 | Firmware | 4.4: Bestätigungstaste für neue Bluetooth-Verbindungen festgelegt: „Spannung minus“ (BTN_U_DN), Anzeige „BT: U- druecken!“, gilt je Verbindung (Wunsch Chris). |
| 01.12.2026 | Firmware | 4.3/4.5 (Entwurf): neuer Rahmentyp KEY (0x08, Tastenzustand und Langdruck der fünf Labortasten), neuer Befehl CMD KEY (0x09) zum Bedienen der Tasten von der App aus, Tastenfunktion und Labormodus-Zustand beschrieben (Wunsch Chris). |
| 01.12.2026 | Firmware | 4.5 auf „fest“ gesetzt: Tastenfunktion, Schrittweiten (100 mV / 100 mA), Grenzen, Langdruck 1,0 s und Auto-Repeat bestätigt (Chris OK). |
| 02.12.2026 | Firmware | 2.2 (Entwurf): Register OUT_STATUS 0x0C ergänzt (Ausgang an, Entladung, Watchdog). Slave-Firmware läuft als I2C-Slave mit Registerzeiger (Schreiben `[reg][daten…]`, Lesen ab Zeiger, Zeiger läuft weiter). |
| 02.12.2026 | Firmware | 2.2/3: Master-Watchdog am Slave festgelegt: 2 s ohne Zugriff → Ausgang aus, OUT_STATUS Bit2, EVENT Bit6; Freigabe durch LAB_ENTER oder ALERT_ACK (Chris OK). |
| 03.12.2026 | Firmware | 2.2 (Entwurf): I2C-Bootloader um Diagnoseregister 0xA0–0xE2 ergänzt (nur Firmware nutzt sie). |
| 03.12.2026 | Firmware | 2.2 (Entwurf): CMD 9 BOOTLOADER und Register des I2C-Bootloaders (0x90–0x9F) ergänzt, Slave-Flash aufgeteilt (Bootloader 0x0000, Firmware 0x2000). |
| 04.12.2026 | App | 4.3: DISPLAY-Format 2 „Werte“ (18 Byte) festgelegt, ersetzt im Normalbetrieb Format 1 (Rohdaten). Anfrage der App, Chris OK. **An die Firmware: umsetzen in `master/src/ui.c`.** App fertig (Format 1 und 2). |
| 04.12.2026 | App | 5 (Entwurf, Eigentümer App): Kopierskript umgesetzt (Prüfung Größe/SHA-256, Bitte: Manifest nach jedem Build aktualisieren). App flasht Slave-Updates nach 4.6 über Web Serial. |
| 04.12.2026 | App | 4.7 in der App umgesetzt (Master aktualisieren per Web Serial, BOOT_INFO, ACK 6/7, Simulator). Nur im Simulator geprüft, nicht am Board. |
| 04.12.2026 | Firmware | 4.7 USB-Bootloader des Masters festgeschrieben (Chris OK): Firmware ab 0x4000, CMD 0x0F MASTER_BOOT, 0x10–0x13 ERASE/WRITE/FINISH/RUN, Rahmentyp 0x09 BOOT_INFO, ACK 6 Flash-Fehler, 7 CRC falsch; 5: `master.bin` = Bootloader + Firmware, neu `master_app.bin` (Art `update`). **An die App:** Master-Update per Web Serial nach 4.7 möglich; nach MASTER_BOOT und MASTER_RUN meldet sich der COM-Port neu an. |
| 04.12.2026 | Firmware | Slave-Update über den Master festgeschrieben (Chris OK, am Board bestätigt): neuer Abschnitt 4.6 (Befehle 0x0A–0x0E, Ablauf, Zeitlimits, Abbruch), 4.3 ACK-Ergebnisse 4 und 5, 2.2 I2C-Bootloader fest (erster Block bis FINISH im RAM, Flash-Worte nur einmal programmieren, Prüfung nach Schreiben, Pieptöne), 5: `slave_app.bin` und Manifest-Feld „Art“ (`full`/`update`). **An die App:** Manifest hat neu `kind` und einen dritten Eintrag; Slave-Update per Web Serial nach 4.6 möglich. |
| 08.12.2026 | Firmware | 2.2, 4.6, 4.7 Bootloader abbruchfest (Vorgabe Chris): Gültigkeitsmarke (Master 0x3000, Slave 0x12000) statt „erstes Firmware-Wort“; Master-Bootloader max. 12 KB, Slave-Firmware max. 64 KB. Protokoll, Startadressen und Update-Images unverändert, **für die App keine Änderung**; `slave.bin` (Komplett-Image) ist jetzt ca. 72 KB groß. |
| 04.12.2026 | Firmware | 4.3: DISPLAY Format 2 im Master umgesetzt (`ui.c`: Schnappschuss je Display-Runde, OLED und Rahmen aus denselben Werten, Senden je Weg nur bei Änderung, erzwungen nach Verbinden und GET_FULL_STATE). Format 1 sendet der Master nicht mehr. Nicht am Board geprüft. |
| 08.12.2026 | Gehäuse | Neuer Bereich **Gehäuse** (`gehaeuse/`, Bereichsdatei `gehaeuse/README.md`) meldet sich an (Chris OK). Konstruiert das Gehäuse, liest Maße nur aus `hardware/`, schreibt nur in `gehaeuse/`. Vertragstext unverändert; Vorschlag für einen Mechanik-Abschnitt unten unter Änderungsanfragen. |
| 11.12.2026 | App | 4.3 (DISPLAY Format 2): App liest die 23 Byte (Vertrag mV, mA, Art) und zeigt Zeile 6 „Fest/PPS 9.0V 2.0A“ wie `renderPage()`. |

## Änderungsanfragen

| Datum | Von | Abschnitt | Gewünschte Änderung | Begründung | Status |
| --- | --- | --- | --- | --- | --- |
| 10.11.2026 | Hardware | 1.2 | Netznamen ergänzen: CC1_IN_CMP, CC2_IN_CMP (Mittelabgriff des CC-Teilers, geht an PA3/PA7 des Masters), später CC1_OUT_CMP, CC2_OUT_CMP (Slave). Außerdem Zwischennetze CC1_IN_P / CC2_IN_P (CC hinter dem Schutz-MOSFET, Hardware-intern). | Die Netze aus 1.3 sind in 1.2 nicht benannt. Firmware braucht die Namen nicht, nur als Ergänzung der Liste. | erledigt 17.11.2026 (Chris OK) |
| 10.11.2026 | Hardware | 1.8 | Testpunkt „Komparator-Spiegelpin“ streichen. | Auf Master und Slave sind alle 12 GPIOs belegt (siehe 1.1), es gibt keinen freien Pin für eine Spiegelung. Die Testpunkte CC1/CC2 (beide Ports) und TX_DATA (IN/OUT) sind auf Blatt io vorhanden. | erledigt 17.11.2026 (Chris OK) |
| 17.11.2026 | Hardware | 1.6 | Vorwiderstand der LEDs (LED_STATUS, LED_OUT, LED_LAB, LED_CL) von „330 Ω“ auf „150 Ω“ ändern. Alle vier LEDs sind jetzt weiß 0603. | Chris hat am 17.11.2026 alle LEDs auf weiß 0603 umgestellt; mit 330 Ω flossen bei 3,3 V nur ca. 0,6–2 mA. R85–R88 sind in Schaltplan und Platine schon 150 Ω (ca. 3–4 mA). Aktiv-Pegel (High) und Startzustand (aus) bleiben gleich, die Firmware ist nicht betroffen. | erledigt 17.11.2026 (Chris OK) |
| 01.12.2026 | Firmware | 4.1 (Umsetzung in `app/src/transport.ts`) | **An die App-Instanz:** Die BLE-UUIDs sind seit 27.11.2026 fest (Abschnitt 4.1). `app/src/transport.ts` nutzt noch die Nordic-UART-Platzhalter (`6e400001-b5a3-…`). Bitte auf Dienst `01640001-432b-4cdc-825c-77bc63fb491c`, RX `01640002-432b-4cdc-825c-77bc63fb491c` (Write), TX `01640003-432b-4cdc-825c-77bc63fb491c` (Notify) umstellen. Nach der Dienst-UUID filtern, nicht nach dem Namen („theBrutzler Penoid“, kann sich ändern). | Die App findet das Board nicht per Web Bluetooth, obwohl es in nRF Connect sichtbar ist: Der Filter `services: [NUS.service]` passt nicht zur Werbung des Masters. Am Board geprüft (nRF Connect, Echo RX → TX läuft). Keine Änderung am Vertrag, nur Umsetzung. | offen, wartet auf App |
| 01.12.2026 | Firmware | 4.4 | **Klarstellung zur Autorisierung:** Die reinen Abfragen GET_FULL_STATE und GET_DEBUG beantwortet der Master auch ohne Autorisierung mit ACK 0 (sie ändern nichts) und sendet danach STATUS, SRC_CAPS bzw. DEBUG. Alle Steuerbefehle (SET_V, SET_I, OUTPUT_ON/OFF, LAB_ENTER/EXIT) bleiben bis zur Autorisierung bei ACK 3. Das Flag „autorisiert“ im STATUS gilt je Verbindung (USB immer gesetzt, BLE erst nach Tastendruck). | Ohne STATUS kann die App gar nicht erkennen, dass sie noch nicht autorisiert ist, und bliebe auf „Noch kein STATUS“ stehen. Der Text in 4.4 („beantwortet CMD aber mit Ergebnis 3“) lässt offen, ob Abfragen mitgemeint sind. | erledigt 01.12.2026 (Chris OK, Text in 4.4 geändert) |
| 01.12.2026 | App | 4.3 (DISPLAY) | **Format des DISPLAY-Rahmens festlegen (Chris: „wir übertragen Rohdaten“):** Der Master sendet das OLED-Bild als Rohdaten, Format u8 = 1. Nutzdaten: `Format u8 = 1`, `Offset u16` (Byte-Offset im 1024-Byte-Bildpuffer, little-endian), dann Bilddaten. Bildpuffer = SSD1306-Seitenaufbau, 128 × 64 Pixel, 1 Bit pro Pixel, 8 Seiten (Pages) zu je 128 Byte, ein Byte = 8 senkrecht übereinanderliegende Pixel einer Spalte, Bit 0 oben (wie das OLED-RAM, 1 = Pixel an). Empfehlung: eine Seite je Rahmen (Offset = Vielfaches von 128, 128 Byte Daten, Nutzdaten 131 Byte); erlaubt sind bis zu 252 Byte Daten je Rahmen (ein Volltreffer sind 5 Rahmen, 1059 Byte auf der Leitung). Senden: bei einer Änderung nur die geänderten Seiten, das vollständige Bild (8 Rahmen) nach dem Verbinden und als Antwort auf GET_FULL_STATE. Format 0 (Textzeilen) entfällt, die App ignoriert es aber nicht (nur Anzeige). Der Satz „Format des DISPLAY-Rahmens: offen“ in 4.3 entfällt. | Ohne festes Format sendet die Firmware nichts, und der Display-Emulator der App bleibt leer. Die App kann Format 1 schon darstellen (Bitreihenfolge wie beschrieben, im Simulator geprüft, am Board noch nicht). Bei Bluetooth (20-Byte-Pakete) sind 5 bis 8 Rahmen etwa 53 Pakete, daher nur geänderte Seiten. | erledigt 01.12.2026 (Chris OK, Text in 4.3 geändert, Firmware gebaut, am Board noch nicht geprüft) |
| 01.12.2026 | App | 4.3 (STATUS) und 4.4 | **Tastenzustand im STATUS und feste Bestätigungstaste.** (a) Die Flags u16 im STATUS bekommen fünf Bits für die Labortaster, 1 = gedrückt: Bit 8 BTN_U_UP (Spannung +), Bit 9 BTN_U_DN (Spannung −), Bit 10 BTN_I_UP (Strom +), Bit 11 BTN_I_DN (Strom −), Bit 12 BTN_OUT (Ausgang). Das sind die Expander-Eingänge P1_0 bis P1_4 (Abschnitt 1.6, dort aktiv Low, im STATUS auf „1 = gedrückt“ umgesetzt). Bit 7 und Bit 13 bis 15 bleiben Reserve (0). Der Master sendet bei jeder Änderung der Tasten einen STATUS (Prellen entprellen, etwa 20 ms). (b) 4.4: Die Bluetooth-Verbindung wird mit der Taste **Spannung − (BTN_U_DN)** bestätigt (Wunsch Chris, an die Firmware weitergegeben). Die App zeigt den Hinweis dazu an. | Chris möchte den Zustand der fünf Tasten in der App sehen. Dafür gibt es im Protokoll noch keine Stelle, in den Flags sind die Bits 7 bis 15 frei, ein neuer Rahmentyp ist nicht nötig. Die App zeigt die Tasten schon an (im Simulator geprüft) und zeigt „keine Daten“, bis die Firmware die Bits sendet. | zurückgezogen 01.12.2026 (App): ersetzt durch den Rahmen KEY und CMD KEY in 4.5, die App setzt 4.5 um |
| 02.12.2026 | Firmware | 2.2 / 3 | **Master-Watchdog am Slave:** Greift der Master länger als 2 s nicht auf den Slave zu (keine I2C-Adresserkennung), schaltet der Slave den Ausgang ab (Lastschalter aus), setzt OUT_STATUS Bit2 und EVENT Bit6 (ERROR). Der Master pollt ohnehin alle 10 ms, im Normalbetrieb tritt das nie auf. Der Ausgang bleibt danach aus, bis der Master LAB_ENTER oder ALERT_ACK schreibt. Gilt nicht für den Fall „App-Verbindung abgebrochen“ (da bleibt der Ausgang an, der Master lebt ja). | Master-Absturz oder gezogenes Kabel darf den Ausgang nicht dauerhaft eingeschaltet lassen. Ohne Watchdog gäbe es im Labormodus keinen Schutz vor einem hängenden Master. | erledigt 02.12.2026 (Chris OK) |
| 03.12.2026 | Firmware | 1.5 (an Hardware) | **Slave-Flashen über die Ausgangsbuchse braucht Rd:** Ein USB-C-Host (PC, Hub) liefert VBUS nur, wenn er Rd an CC sieht. Am Ausgangsport gibt es im Bootloader-Zustand kein Rd (Rd-Pfad nicht geschaltet, 1.5 offen). Am Board ging der Slave-Bootloader erst mit 5,1 kΩ von CC1 und CC2 nach GND (provisorisch angelötet) und Master im Reset. Bitte prüfen: Dead-Battery-Rd am Ausgang so auslegen, dass er ohne Firmware (Chip im Bootloader/Reset) wirkt, und klären, warum der Master im Reset gehalten werden musste. | Ohne Rd kein zuverlässiger Zugang zum Slave-Bootloader (Hub schaltete den Port ab, Code 43). Betrifft auch das Flashen per App (Abschnitt 5). | offen, an Hardware |
| 03.12.2026 | Firmware | 4.3 und 5 (an App) | **Slave-Firmware über den Master flashen (Wunsch Chris):** Neue CMD-Befehle, nur über USB (über BLE ACK 2): 0x0A SLAVE_BOOT (Slave in den I2C-Bootloader), 0x0B SLAVE_ERASE (Länge u32, CRC-32 u32), 0x0C SLAVE_WRITE (Offset u32, 4–64 Byte Daten, Vielfaches von 4), 0x0D SLAVE_FINISH (CRC prüfen), 0x0E SLAVE_RUN. Neue ACK-Ergebnisse: 4 Slave antwortet nicht, 5 Slave meldet Fehler (Text im LOG_TEXT). Das ACK kommt, wenn der Slave fertig ist (Löschen bis einige Sekunden). Der Master nimmt jetzt Rahmen bis 72 Byte Nutzdaten über USB an (USB-Flusskontrolle, keine verlorenen Bytes). Abschnitt 5: `slave.hex/.bin` enthält jetzt Bootloader + Firmware (zum Flashen per USB/Boot-Taste), neu `slave_app.bin` (nur Firmware ab 0x2000, für das Update über den Master). PC-Werkzeug: `firmware/tools/slaveflash.py`. | Der Slave ist über die Ausgangsbuchse schwer zu erreichen (Rd, Boot-Taste, Stromtrennung). So geht jedes weitere Update über die Eingangsbuchse. Die App könnte das später übernehmen (WebUSB/Web Serial). | erledigt 04.12.2026 (Chris OK, am Board bestätigt, Text in 2.2, 4.3, 4.6 und 5). App: Umsetzung in der App offen. |
| 04.12.2026 | App | 4.3 (DISPLAY) | **DISPLAY-Format 2 „Werte“ statt Rohdaten (Wunsch Chris: „nicht Rohdaten, sondern die anzuzeigenden Werte, Darstellung soll sich nicht ändern“).** Nutzdaten 18 Byte, little-endian: `Format u8 = 2`, `Zustand u8` (Bit 0 INA226 ok = `inaOk`, Bit 1 Labormodus = `Lab_Active()`, Bit 2 BLE verbunden, Bit 3 BLE autorisiert, Bit 4 USB konfiguriert, Bit 5 Ausgang an = `Slave_OutputOn()`, Bit 6–7 = 0), `U mV u16` (`meas.mv`), `I mA i16` (`meas.ma`, begrenzt auf ±32767), `P mW u32` (`meas.mw`), `U_soll mV u16` (`Lab_USet()`), `I_soll mA u16` (`Lab_ISet()`), `RSSI i8` (`BleApp_Rssi()`), `INA-Fehler i8` (`lastInaErr`), `I2C-Fehler u16` (`i2c_error_count`). Es sind genau die Werte, aus denen `renderPage()` in `master/src/ui.c` die 8 Seiten baut, im selben Augenblick erfasst. Die App zeichnet daraus das Bild selbst, mit derselben 8×8-Schrift (`font8x8.h`, in die App übernommen), denselben Texten und derselben Formatierung (`fmtMilli` schneidet ab, rundet nicht). Senden: am Ende jeder Display-Runde (alle 300 ms), nur wenn sich die 18 Byte gegenüber dem letzten gesendeten Rahmen dieses Wegs geändert haben; nach dem Verbinden und auf GET_FULL_STATE immer. Ein Rahmen, der nicht in den Sendepuffer passt, wird in der nächsten Runde erneut versucht. Format 1 (Rohdaten) entfällt im Normalbetrieb, die App kann es weiter anzeigen (z. B. für spätere Grafik). | Statt bis zu 8 × 134 Byte (über BLE ca. 53 Pakete, mehrere Sekunden für ein volles Bild) nur 21 Byte = ein BLE-Paket. Kein Bild aus zwei Zuständen mehr, entlastet TX-Ring und Stack (Stack frei min zuletzt 172 B). **Nachteil:** Das Layout steht dann an zwei Stellen. Jede Änderung an `renderPage()` (Texte, Positionen, neue Zeile „Vertrag“ mit PD-Stack, neue Werte) braucht eine Änderung dieses Formats und der App (`app/src/oled.ts`). App-Seite fertig (Format 1 und 2, Simulator sendet Format 2), Firmware noch nicht. | Chris OK 04.12.2026, Text in 4.3 geändert. Firmware umgesetzt 04.12.2026 (`master/src/ui.c`), am Board noch nicht geprüft. |
| 04.12.2026 | Firmware | 4.3, 4.7, 5 (an App und Chris) | **USB-Bootloader des Masters für Web Serial (Wunsch Chris: „Bootloader, der per Serial die Firmware entgegennimmt, damit die Homepage direkt auf den Controller schreiben kann“):** neuer Abschnitt 4.7 (Entwurf): Firmware ab 0x4000, CMD 0x0F MASTER_BOOT, 0x10 MASTER_ERASE, 0x11 MASTER_WRITE (bis 128 B), 0x12 MASTER_FINISH, 0x13 MASTER_RUN, neuer Rahmentyp 0x09 BOOT_INFO, ACK 6 Flash-Fehler und 7 CRC falsch. Abschnitt 5: `master.bin` enthält jetzt Bootloader + Firmware, neu `master_app.bin` (Art `update`). | Firmware-Updates des Masters ohne Boot-Taste, Zadig und WebUSB, nur mit Web Serial (das die App schon für das Protokoll nutzt). Gleicher Aufbau wie das Slave-Update (4.6), am Slave am Board bewährt. **Folge:** `master.hex` muss einmal über den Werks-Bootloader geflasht werden; das Diagnose-Image `master_diag.hex` überschreibt den Bootloader. | erledigt 04.12.2026 (Chris OK, Text in 4.7 und 5 fest). Firmware gebaut, am Board nicht geprüft. App: umgesetzt 04.12.2026, nur im Simulator geprüft. |
| 08.12.2026 | Firmware | 2.2 DEBUG (an Chris) | **Vertrag und Umsetzung weichen ab:** Laut Tabelle liegt die Laufzeit ab Byte 6 und Retries ab Byte 10. Master, Slave und App benutzen aber seit Beginn Laufzeit ab Byte 8 und Retries ab Byte 12. Vorschlag: Text an die Umsetzung anpassen: freier RAM u16 (0), max. Stack u16 (2), CPU-Last u8 (4), Hard Resets u8 (5), Reserve u16 (6), Laufzeit s u32 (8), Retries u16 (12), GoodCRC zu spät u16 (14). | Kein Code muss geändert werden, die App zeigt die Werte schon richtig an. | offen, braucht OK von Chris |
| 08.12.2026 | Gehäuse | Übersicht oben, neuer Abschnitt 6 (an Hardware und Chris) | **Schnittstelle Hardware ↔ Gehäuse aufnehmen:** Zeile „Mechanik (Platinenumriss, Bohrungen, Lage und Höhe von Buchsen, Tastern, Display, LEDs, Summer, Lötlöchern, Antennen-Sperrfläche) / Hardware ↔ Gehäuse / Eigentümer Hardware / Abschnitt 6“. Abschnitt 6 hält die Werte, die das Gehäuse braucht, mit Status: heute aus der Platinendatei vom 17.11.2026 gelesen (70 × 50 mm, M3 MH3/MH4 bei 66,5/3,5 und 3,5/16,5, Display M2 MH1/MH2 bei 23,45/27,4 und 46,55/27,4, J1/J2 bei y = 33,9, SW5–SW9 an der Unterkante), Liste in `gehaeuse/README.md`. Bauteilhöhen sind noch offen. Ändert die Hardware eines dieser Maße, trägt sie es dort ein. | Ohne festen Abschnitt kann eine Layoutänderung (Taster, Bohrung, Buchse) das Gehäuse unbemerkt unpassend machen. Firmware und App sind nicht betroffen. | offen, braucht OK von Chris |
| 10.12.2026 | Firmware | 2.2 CMD, 3 | **Netzteilsimulation: zwei neue CMD und Festlegung bei TRANSITION_FAIL.** (a) CMD 10 SRC_ENABLE / 11 SRC_DISABLE: Quellenbetrieb am Ausgangsport freigeben/beenden. Der Master schaltet vorher Rp 12 kΩ an beiden CC (Expander P0_2/P0_4, schaltet im Board das Rd ab) und schreibt SRC_PDO, SRC_PDO_COUNT, I_MAX (3 A), V_MIN 5 V, V_MAX 20 V; ohne Freigabe bleibt der Slave Rd (PC am Ausgang bleibt möglich). Der Slave erkennt das Gerät über Rd an CC (0,4 bis 1,6 V, 160 ms entprellt), schaltet VBUS durch und sendet Source_Capabilities alle 150 ms (bis 50 Versuche, danach READY bei 5 V ohne PD). (b) TRANSITION_FAIL (Master) und Ablauf von 1,5 s ohne TRANSITION_DONE (Slave) führen zu **Hard Reset** am Ausgang, VBUS 1 s aus; Master geht oben zurück auf 5 V. (c) PPS ohne neue Anfrage 14 s: Hard Reset. Umgesetzt (Slave FW 4, Master), am Board nicht getestet. Chris: bitte OK, dann setze ich 2.2/3 auf fest. |
| 11.12.2026 | Firmware | 4.3 (DISPLAY Format 2), an App | **Vertrag auf dem OLED (Wunsch Chris).** Zeile 6 zeigt außerhalb des Labormodus jetzt „Fest 9.0V 2.0A“ bzw. „PPS 9.0V 2.0A“ statt „Vertrag: --“. Format 2 hat dafür keine Felder, der Rahmen ist unverändert. Damit zeigt die Homepage (`app/src/oled.ts`) an dieser Stelle weiter „Vertrag: --“. Vorschlag: Format 2 hinten um 5 Byte erweitern (Vertrag mV u16, mA u16, Art u8: 0 keiner, 1 Fest, 2 PPS). Chris OK 11.12.2026, in 4.3 eingetragen, Firmware umgesetzt (`ui.c`). **An die App: Format 2 auf 23 Byte erweitern, Zeile 6 „Fest/PPS 9.0V 2.0A“ (wie `renderPage()` case 5, `fmtMilli` mit 1 Nachkommastelle, abgeschnitten).** **App: umgesetzt 11.12.2026** (`oled.ts`, 23 Byte, 18 Byte bleiben lesbar), im Simulator geprüft, am Board nicht. |
