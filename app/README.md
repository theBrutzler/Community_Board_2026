# Web-App – USB-PD-Lernboard

Browser-App für das Board mit zwei CH572D: Live-Werte, PD-Angebote und -Mitschnitt, Labormodus, Display-Emulator und Firmware-Update. Läuft in **Chrome oder Edge** (PC und Android), ohne Server und ohne UI-Bibliothek (Vite + TypeScript, Canvas).

![Live-Ansicht mit Display-Emulator, Tasten, Verlauf und Labormodus](bilder/live.jpg)

| Netzteil-Angebote und Vertrag | PD-Mitschnitt Eingang und Ausgang |
| --- | --- |
| ![Angebote](bilder/angebote.jpg) | ![Mitschnitt](bilder/mitschnitt.jpg) |

## Reiter

| Reiter | Inhalt |
| --- | --- |
| **Live** | Spannung, Strom, Leistung (10 Hz) mit Verlauf über 60 s, Display-Emulator (zeigt genau das OLED des Boards), Tasten V+/V−/I+/I−/LABOR, Labormodus mit Festspannungen des Netzteils und freier Spannung im PPS-Bereich |
| **Angebote** | Source_Capabilities des Netzteils (Fest und PPS) und der aktuelle Vertrag |
| **Mitschnitt** | alle PD-Nachrichten an Eingang und Ausgang, als Text speicherbar |
| **Debug** | Rohdaten, CRC-Fehler, Firmware-Log, Stack und Laufzeit von Master und Slave |
| **Firmware** | Update von Master und Slave, Erstinstallation per WebUSB, eigene HEX/BIN-Dateien |

![Firmware-Reiter](bilder/firmware.jpg)

Die Bilder entstanden mit dem eingebauten Simulator.

## Starten

Voraussetzung: Node.js 18 oder neuer.

```sh
npm install
npm run dev        # http://localhost:5173
```

Unter Windows PowerShell mit gesperrten Skripten `npm.cmd` statt `npm` benutzen. Web Bluetooth, Web Serial und WebUSB brauchen `localhost` oder HTTPS.

Weitere Befehle:

```sh
npm test           # Protokoll, Display, HEX-Parser, Flasher (ohne Hardware)
npm run build      # Produktions-Build nach dist/ (statisch, überall hostbar)
npm run fw         # Firmware-Images von Hand aus ../firmware/build holen
```

Ohne Board: oben **Simulator** wählen. Er spricht das Protokoll wie der Master (auch Labormodus, Display und Firmware-Update). Mit `?unauth` an der Adresse startet er unautorisiert, mit `?nocaps` ohne Netzteil-Angebote.

## Verbinden

| Weg | Wofür |
| --- | --- |
| Bluetooth | Live-Betrieb am Handy oder PC. Neue Verbindung erst nach Taste **V−** am Board autorisiert. |
| USB (Web Serial) | Live-Betrieb, Firmware-Updates von Master und Slave. Sofort autorisiert. |
| Simulator | Ausprobieren ohne Hardware. |

## Firmware flashen

Reiter **Firmware**. Die Images kommen aus `../firmware/build/` (dort zuerst `make` ausführen). Die App kopiert sie beim Start nach `public/firmware/` und prüft Größe und SHA-256 gegen `manifest.json`.

- **Master** und **Slave aktualisieren:** per USB-Verbindung der App, ohne Boot-Taste und ohne Treiber. Am Ende das Board neu starten.
- **Erstinstallation / Rettung:** per WebUSB über den Werks-Bootloader (Boot-Taste). Unter Windows braucht das den WinUSB-Treiber (Zadig). Der WCH-Treiber von WCHISPStudio genügt nicht.
- **Eigene Datei:** HEX oder BIN lässt sich temporär laden, sie bleibt nur im Browser.
- Konfigurationsbits schreibt die App nie.

## Aufbau

```
src/main.ts          Oberfläche, Verbindung, Reiter
src/protocol.ts      Rahmen, CRC-8, Parser, Decoder und Encoder
src/transport.ts     Web Bluetooth und Web Serial
src/oled.ts          Display-Emulator (zeichnet das OLED aus den DISPLAY-Werten)
src/flasher.ts       WebUSB-Flasher (WCH-ISP), nur CH572
src/slaveupdate.ts   Update von Slave und Master über CMD-Befehle
src/ihex.ts          Intel-HEX lesen
src/sim/             Simulator
scripts/             Kopierskript für die Firmware-Images
```

Die Schnittstelle zur Firmware steht in `../docs/SCHNITTSTELLEN.md` (Abschnitt 4 und 5). Stand und offene Punkte: `CLAUDE.md`.
