# Bereich Web-App – Android und PC

Du bist die App-Instanz. Du arbeitest nur in `app/`. Die Wurzel-`CLAUDE.md` (Projekt, Regeln) und `docs/SCHNITTSTELLEN.md` (Vertrag) gelten immer. Du bist **Eigentümer** von Abschnitt 5 (Firmware-Images und Flashen) und teilst dir das App-Protokoll (Abschnitt 4) mit der Firmware.

Du kannst ohne Hardware arbeiten: Baue einen **Simulator** (`app/sim/`), der das Protokoll aus SCHNITTSTELLEN 4 spricht (MEAS, STATUS, SRC_CAPS, PD_LOG, DISPLAY, ACK), damit App und Firmware unabhängig voneinander fertig werden.

## Deine Schnittstellen auf einen Blick

| Was | Gegenseite | Wo | Du lieferst / bekommst |
| --- | --- | --- | --- |
| Transport BLE (NUS-artig) und USB-CDC | Master-Firmware | SCHNITTSTELLEN 4.1 | bekommst UUIDs von der Firmware |
| Rahmenformat, Typen, Befehle | Master-Firmware | SCHNITTSTELLEN 4.2–4.4 | gemeinsam |
| Firmware-Images, manifest.json | Firmware | SCHNITTSTELLEN 5 | bekommst aus `firmware/build/` |
| WebUSB-Flashen (WCH-ISP) | Bootloader im Chip | SCHNITTSTELLEN 5 | lieferst |

Brauchst du einen neuen Rahmentyp oder Befehl, stellst du eine Änderungsanfrage in `docs/SCHNITTSTELLEN.md`. Den Parser baust du tolerant: unbekannte Rahmentypen überspringen, nicht abstürzen.

## Festgelegt

- Web-App in Chrome/Edge, nur Android und PC (iOS verworfen).
- Verbindung per Web Bluetooth (Android und PC) oder per Web Serial über USB-CDC (PC). Ein Code für beide, nur die Transportschicht unterscheidet sich.
- Ein Bytestrom mit Rahmen `0xA5 | Typ | Länge | Daten | CRC-8`. BLE-Pakete können Rahmen zerteilen, der Parser setzt zusammen.

### Funktionen

1. Live-Anzeige Spannung, Strom, Leistung mit Verlaufsdiagramm (MEAS, ca. 10 Hz).
2. Netzteil-Angebote und Kabelinfo (SRC_CAPS, STATUS).
3. Spannung und Strombegrenzung einstellen (CMD SET_V, SET_I).
4. PD-Mitschnitt Netzteil–Board–Gerät (PD_LOG, Port 0 = Eingang, 1 = Ausgang).
5. Debug-Werte beider Controller (DEBUG).
6. Bluetooth-Verbindungsstatus und Empfangsqualität (RSSI kommt vom Master im STATUS).
7. **Display-Emulator:** Vorschau des OLEDs in der Live-Ansicht, genau wie am Board (DISPLAY-Rahmen).
8. **Labormodus:** aktivieren und beenden, Sollwerte, Ausgang ein/aus. OUTPUT_ON nur nach Bestätigungsdialog. Verbindungsabbruch ändert nichts am Ausgang, die App zeigt das deutlich.
9. **Firmware-Reiter** mit Unterreitern Master und Slave: Images aus `app/public/firmware/` per WebUSB über den Werks-Bootloader flashen. Master über die Eingangsbuchse, Slave über die Ausgangsbuchse, jeweils mit Boot-Taste. Kein Flashen über Bluetooth. Konfigurationsbits nie schreiben. Hinweis für Windows: WinUSB-Treiber per Zadig.

### Reiter

Live (mit Display-Emulator) · Angebote · Mitschnitt · Debug · Firmware

### Autorisierung

Nach dem Verbinden per Bluetooth meldet STATUS „nicht autorisiert“, bis am Board die Taste gedrückt wurde. Die App zeigt dann einen Hinweis und sperrt die Bedienelemente. Antwortet der Master mit ACK-Ergebnis 3, gilt dasselbe.

## Vorschlag Technik (mit Chris abstimmen)

Statische Seite ohne Server, z. B. Vite + TypeScript, keine schwere UI-Bibliothek. Läuft lokal und über HTTPS (Web Bluetooth und WebUSB brauchen einen sicheren Kontext). Diagramm schlank halten (Canvas).

## Offene Punkte (App)

1. ~~Technik-Stack~~: Vite + TypeScript, vanilla, ohne UI-Bibliothek (Vorschlag umgesetzt, Chris noch nicht ausdrücklich bestätigt).
2. ~~BLE-UUIDs~~: am 01.12.2026 in `src/transport.ts` auf die festen UUIDs (SCHNITTSTELLEN 4.1) umgestellt. Änderungsanfrage vom 01.12.2026 in SCHNITTSTELLEN steht noch auf „offen“ (Status setzen Firmware/Chris). Noch nicht mit echtem Board getestet.
3. DISPLAY-Rahmen: Format 1 (Rohdaten) ist fest und läuft am Board. 04.12.2026: Chris will stattdessen Werte übertragen, Darstellung gleich. Format 2 „Werte“ (18 Byte) am 04.12.2026 von Chris freigegeben, in SCHNITTSTELLEN 4.3 fest. Wartet auf Firmware, am Board noch nicht geprüft. App kann Format 0, 1 und 2.
4. ~~WCH-ISP-Protokoll~~: in `src/flasher.ts` umgesetzt (aus wchisp abgeleitet, nur CH572, 0x13/0x72). Noch nie gegen echtes Board gelaufen. Zuerst an einem Test-Chip ausprobieren.
5. ~~Kopierskript~~: 04.12.2026 umgesetzt (`scripts/copy-firmware.mjs`, automatisch bei dev/build und bei jedem Laden des Manifests). Slave-Update über den Master (4.6) per Web Serial nur im Simulator geprüft, noch nicht am Board.
6. Noch ungetestet gegen echte Hardware: Web Bluetooth, Web Serial. Flag-Bitreihenfolge in STATUS ist aus dem Vertrag abgeleitet (Bit 0 bis 6), mit Firmware bestätigen.

## Stand

10.11.2026: Grundgerüst steht (`npm install`, `npm run dev`, `npm run build`, `npm test`).
- `src/protocol.ts`: Rahmen, CRC-8, toleranter Parser, Decoder/Encoder, PDO-Anzeige. Test: `npm test`.
- `src/transport.ts`: BLE (NUS-artig) und Web Serial. `src/sim/simulator.ts`: Simulator (MEAS, STATUS, SRC_CAPS, PD_LOG, DEBUG, DISPLAY, ACK, Labormodus: Festspannungen und PPS-Bereiche, Grenzprüfung gegen die Angebote).
- UI (`index.html`, `src/main.ts`): Reiter Live (Messwerte, Chart, Display-Emulator, Labormodus mit Bestätigungsdialog), Angebote, Mitschnitt, Debug, Firmware (nur Anzeige).
- `src/flasher.ts`: WebUSB-Flasher (Identify, UID-Schlüssel, Erase, Program, Verify, Reset), SHA-256-Prüfung gegen Manifest, lehnt andere Chips ab, schreibt nie Konfigurationsbits (WRITE_CONFIG nicht implementiert). Paketaufbau per `npm test` gegen wchisp geprüft, USB-Teil ungetestet.
- Labormodus (`labCaps()` in `protocol.ts`): wählbar sind die Festspannungen des Netzteils (Knöpfe, z. B. 15 V) und beliebige Werte im PPS-Bereich, jeweils ab 5 V. Strombegrenzung bis zum Strom des passenden Angebots. Die App prüft vor, verbindlich prüft der Master.
- 01.12.2026: BLE-UUIDs fest übernommen, Filter nach Dienst-UUID. Hinweis aus SCHNITTSTELLEN 1.1: Der Bootloader (02.30, USB 1A86:55E0) antwortete wchisp 0.3.0 nicht, ein neuerer Stand schon. `flasher.ts` folgt dem aktuellen wchisp-`main`, Test am Board steht aus.
- 01.12.2026: Autorisierung (SCHNITTSTELLEN 4.4) sichtbar: Banner „Warte auf Bestätigung am Board“ und oranger Status „Bestätigung am Board nötig“, solange das Flag „autorisiert“ fehlt oder ein Steuerbefehl mit ACK 3 abgelehnt wurde. Abfragen GET_FULL_STATE und GET_DEBUG werden ohne Autorisierung beantwortet, die App wiederholt GET_FULL_STATE alle 3 s bis STATUS kommt. Simulator: `?unauth` an die Adresse hängen (autorisiert nach 8 s).
- Debug-Reiter: fortlaufendes Protokoll (500 Zeilen) mit Rohdaten, TX, CRC-Fehlern, ACK, STATUS und Firmware-Texten. Übertragung per Bluetooth und USB mit der Firmware vom 01.12.2026 geprüft: 0 CRC-Fehler.
- Tasten (SCHNITTSTELLEN 4.5, fest): Karte „Tasten“ im Live-Reiter mit V+, V−, I+, I−, LABOR. Zeigt den Zustand der echten Tasten (KEY-Rahmen 0x08: grün = gedrückt, orange = Langdruck) und bedient sie per CMD KEY (0x09, Taste, Art). Gehalten: Auto-Repeat nach 500 ms alle 100 ms. LABOR: 1 s halten = Labormodus ein/aus, kurz = Ausgang ein/aus (Einschalten nur nach Bestätigungsdialog, 4.4). Bestätigungstaste für Bluetooth ist V−, das Banner nennt sie. Simulator mit `?unauth`: V− wird nach 6 s gedrückt, nach 7,5 s autorisiert. Die frühere Anfrage mit Tasten-Bits im STATUS ist zurückgezogen.
- 03.12.2026: Ohne Netzteil-Angebote (SRC_CAPS mit 0 PDOs, kein PD-Stack) gelten im Labormodus die Board-Grenzen 5–20 V, 0,1–5 A (SCHNITTSTELLEN 4.5), statt den Labormodus zu sperren. Simulator: `?nocaps`.
- 03.12.2026: Firmware-Texte (LOG_TEXT) stehen zusätzlich als „FW: …“ im Debug-Protokoll.
- 04.12.2026: DISPLAY Format 2 (Werte, fest seit 04.12.2026): `src/oled.ts` zeichnet das Bild wie `renderPage()` in `master/src/ui.c`, Schrift `src/font8x8.ts` (Kopie aus `font8x8.h`). Test `src/oled.test.ts` vergleicht mit echten Seiten aus dem Board-Log (Seite 5 Labor, Seite 6 BT/USB): Byte für Byte gleich. Simulator sendet Format 2 (alle 300 ms nur bei Änderung, auf GET_FULL_STATE immer), MEAS-Sollwerte wie der Master 0 außerhalb des Labormodus. Ändert die Firmware ihr Display, `oled.ts` nachziehen.
- 04.12.2026: Firmware-Reiter neu, Unterreiter Master und Slave. Images liest die App nur lesend aus `firmware/build/` (Kopierskript prüft Größe und SHA-256 gegen das Manifest der Firmware, passt etwas nicht, zeigt der Reiter den Grund). Master: Flashen per WebUSB (Boot-Taste, Eingangsbuchse). Slave: „Slave aktualisieren“ über den Master (SCHNITTSTELLEN 4.6, USB-Verbindung der App, `src/slaveupdate.ts`, CRC-32 wie zlib, 64-Byte-Blöcke, ACK je Befehl mit Zeitlimits wie `slaveflash.py`), dazu Erstinstallation/Rettung per WebUSB über die Ausgangsbuchse. Simulator kann das Slave-Update (prüft Reihenfolge, Offsets und CRC). ACK 4/5 haben Texte.
- 04.12.2026: Temporäre Images: Im Firmware-Reiter je Unterreiter „Eigene Datei (temporär)“, Intel-HEX oder BIN vom PC, nur im Browser-Speicher (weg nach Neuladen). Slave mit Wahl des Wegs: Update über den Master (HEX ab 0x2000, wird auf Offset 0 verschoben; BIN gilt ab 0x2000; HEX mit Bootloader unter 0x2000 wird abgelehnt) oder USB-Bootloader (komplettes Image ab 0x0000). HEX-Parser `src/ihex.ts`, Test: `master.hex`/`slave.hex` ergeben genau `master.bin`/`slave.bin`.
- 04.12.2026: Erster WebUSB-Versuch am Board: „Failed to execute open on USBDevice: Access denied“ (Treiber, vermutlich WCH-Treiber von WCHISPStudio statt WinUSB). App zeigt dazu jetzt einen Zadig-Hinweis im Ablaufprotokoll.
- 04.12.2026: Master-Update über den USB-Bootloader (SCHNITTSTELLEN 4.7) per Web Serial: Unterreiter Master „Master aktualisieren“ (`master_app.bin`, Art update) und Upload mit Weg-Auswahl (HEX ab 0x4000). Ablauf: GET_FULL_STATE → BOOT_INFO? sonst MASTER_BOOT, Port schließen, über `navigator.serial.getPorts()` (VID/PID 1209:0001) ohne Dialog neu öffnen (bis 8 s) → ERASE/WRITE (Block aus BOOT_INFO, 128 B)/FINISH/RUN. Danach deutlicher Hinweis „Board neu starten“ (Chris: Neustart kam nicht von selbst). Gemeinsamer Ablauf in `src/slaveupdate.ts` (`cmdFlash`). Simulator kann den Master-Bootloader (ohne Port-Neuanmeldung). Normale Verbindung mit Board im Bootloader: Hinweis „Master im Bootloader“. Am Board nicht geprüft, offen: ob Chrome den neu angemeldeten Port ohne Dialog wieder freigibt.
- 11.12.2026: DISPLAY Format 2 hat jetzt 23 Byte (Vertrag mV, mA, Art 0/1/2). `oled.ts` zeigt Zeile 6 „Fest 9.0V 2.0A“ / „PPS …“, im Labormodus weiter „LABOR …“; 18-Byte-Rahmen bleiben lesbar („Vertrag: --“). Ursache des fehlenden Vertrags war, dass die App nur 18 Byte las. Simulator sendet den Vertrag. Am Board nicht geprüft.
- Im Browser mit Simulator geprüft. Hinweis: Auf Laufwerk Z: braucht Vite Polling (in `vite.config.ts`).

## Regeln

- Nur in `app/` schreiben. Protokolländerungen nur über Änderungsanfrage.
- Nach jedem Schritt „Stand“ und „Offene Punkte“ hier aktualisieren.
