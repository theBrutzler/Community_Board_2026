# Bereich Gehäuse (Bereichsdatei)

Dieser Ordner gehört der **Gehäuse-Instanz**. Sie konstruiert das Gehäuse für das USB-PD-Lernboard (2× CH572D) und arbeitet nur hier in `gehaeuse/`. Die Wurzel-`CLAUDE.md` (Projekt, Regeln, verworfene Ideen) und `docs/SCHNITTSTELLEN.md` (Vertrag) gelten auch hier.

## Das Projekt in Kürze

Bastel- und Lernboard mit zwei WCH CH572D zwischen einem USB-C-Netzteil und einem Verbraucher: einstellbares PD-Labornetzteil und PD-Vermittler (5–20 V, SPR + PPS, bis 5 A), Labormodus, Bluetooth, Web-App für Android und PC. Ab Werk läuft Tamaguino.

| Bereich | Ordner | Was dort liegt |
| --- | --- | --- |
| Hardware | `hardware/` | KiCad-10-Projekt `usb-pd-lernboard.kicad_pro`, 4 Lagen, BOM, Fertigungsdaten (`production/`), 3D-Modell des OLED (`3d/`), Umbauanleitung (`umbau/`) |
| Firmware | `firmware/` | PD-Bibliothek, Master- und Slave-Firmware, Bootloader, Werkzeuge, ch32fun |
| Web-App | `app/` | Vite/TypeScript, Web Bluetooth, Web Serial, WebUSB, Simulator |
| Schnittstellen | `docs/` | `SCHNITTSTELLEN.md` (Vertrag), Datenblatt CH572 |
| **Gehäuse** | `gehaeuse/` | dieser Bereich |

## Regeln für diesen Bereich

1. Nur in `gehaeuse/` schreiben. `hardware/` und alles andere nur lesen.
2. Maße der Platine kommen aus der KiCad-Datei, nicht aus Bildern oder Erinnerung. Was dort nicht steht (Bauteilhöhen, Tasterhub), wird als TODO markiert und am Datenblatt oder echten Board nachgemessen.
3. Braucht das Gehäuse etwas von der Platine (Bohrung, Freifläche, andere Tasterlage), geht das als Änderungsanfrage an die Hardware in `docs/SCHNITTSTELLEN.md` und braucht Chris' OK.
4. Entscheidungen aus der Wurzel-`CLAUDE.md` gelten auch mechanisch: Lötlöcher J3 auf der Platine bleiben **unbestückt**, Taster statt Drehgeber, kein separates Entwicklungsboard. Ausnahme auf Wunsch von Chris (08.12.2026): zwei Laborbuchsen **im Gehäuse**, mit Litze an J3 angelötet (die Wurzel-`CLAUDE.md` führt „Bananenbuchsen“ unter Verworfen; dort ist die Platine gemeint, die Liste sollte Chris bei Gelegenheit anpassen).
5. Commit-Präfix (Vorschlag, noch nicht in der Wurzel-`CLAUDE.md`): `geh:`. Der Projektordner ist zurzeit kein Git-Repository.

## Vorgaben (fest, Chris 08.12.2026)

- **Fertigung:** 3D-Druck. Werkzeug wählt die Gehäuse-Instanz.
- **Eingangsdaten:** Chris liefert das 3D-Modell der Platine, die Gehäuse-Instanz erzeugt es nicht. Maßgeblich ist `hardware/gehaeuse/usb-pd-lernboard_bestueckt.step`. Daneben liegen `usb-pd-lernboard.step` und `usb-pd-lernboard_leicht.step`, die nicht verwendet werden.
- **Labortaster SW5–SW9:** von vorne (Blick auf das Display) **und** von der Seite (Blick auf die Seitentaster) bedienbar, über eine Art Scharnier. Darf gleich mitgedruckt werden.
- **LEDs D10–D13:** Löcher im Deckel.
- **Bedientasten SW1–SW3** (Mitte, unter dem Display): Stößel.
- **Keine Schrauben,** Deckel und Boden rasten ein.
- **Oberseite:** Penoid-Logo zusammen mit dem **Kurzschluss-Block**. Das ist ein Symbol (Bild von Chris, 08.12.2026): Würfel in Schrägansicht als Strichzeichnung, auf der Vorderseite zwei Blitzpfeile, links von oben nach unten mit Pfeilspitze unten, rechts von unten nach oben mit Pfeilspitze oben. Alles gleich breite Striche mit runden Enden, Strichbreite etwa 1/25 der Würfelbreite. Liegt nicht als Datei im Projekt, die Gehäuse-Instanz zeichnet es nach dem Bild nach (Proportionen geschätzt). Liefert Chris einen Footprint oder ein SVG, gilt dieses.
- **Signatur:** Die Gehäuse-Instanz darf sich auf dem Gehäuse verewigen.
- **OLED** sitzt wie im STEP, ohne Buchsenleiste.
- **Laborbuchsen** statt Kabelausgang an J3: zwei Löcher oben rechts, Richtung USB-C-Ausgang. **Slave-Boot-Taste SW4** muss nicht erreichbar sein.

## Werkzeug und Formate (Entscheidung Gehäuse-Instanz, 08.12.2026)

- **CAD:** [build123d](https://github.com/gumyr/build123d) 0.14 (Python, OpenCascade-Kern). Gründe: liest STEP direkt ein (OpenSCAD kann das nicht), Gehäuse als Text-Code (parametrisch, reviewbar), Ausgabe STEP und STL/3MF.
- **Umgebung:** `.venv` wurde beim Aufräumen am 22.12.2026 gelöscht (600 MB, Chris). Neu anlegen: `python -m venv .venv` und `.venv/Scripts/python.exe -m pip install -r requirements.txt` (Python 3.12).
- **Ablage:** Quelle `src/*.py`, Druckdateien `out/` (3MF und STL, STEP nur mit `--step`), Bilder für die README `bilder/`. `out/gehaeuse.3mf` (19.12.2026) stammt von Chris, nicht vom Skript, nicht überschreiben.
- **Öffentliche Beschreibung:** `README.md` (für GitHub). Diese Datei hier ist die Bereichsdatei mit Arbeitsstand, Maßliste und offenen Punkten.

| Datei | Zweck |
| --- | --- |
| `src/gehaeuse.py` | Gehäuse, alle Maße als Parameter oben in der Datei. Erzeugt `out/deckel.*`, `out/boden.*`, `out/aufsatz.*` (mit Laborbuchsen) und `out/aufsatz_flach.*` (Blindstück) als 3MF und STL, mit `--step` auch STEP |
| `src/check.py` | Kollisionsprüfung Gehäuse ↔ alle Körper des STEP (beide Aufsätze, Platzhalter der Buchsen, Leitungsweg J3 → Buchsen), Druckteile untereinander, Abstand der Stützen zu den Pads der Unterseite |
| `src/render.py` | Bilder `bilder/*.png` (eigener Software-Renderer, ohne Browser) |

Bauen: `.venv/Scripts/python.exe src/gehaeuse.py`, prüfen: `src/check.py`, Bilder: `src/render.py`.

## Konstruktion (Stand 09.12.2026, Entwurf v4)

Außenmaß 74,6 × 54,2 mm, Höhe 13,6 mm, am Buchsen-Aufsatz 23,1 mm. Drei Druckteile je Aufbau (Deckel, Aufsatz, Bodenplatte); für die Ecke oben rechts gibt es zwei Aufsätze zur Wahl. Keine Schrauben, keine Stützen beim Druck (Deckel und Aufsätze mit der Oberseite aufs Bett, die Bodenplatte mit der Unterseite).

v4 ist nach dem ersten Probedruck von Chris (09.12.2026) für einen gröberen Drucker ausgelegt: Spalte für bewegliche Teile 0,8 mm, Spiel zwischen Druckteilen 0,3 mm, Schrift fett und 0,6 mm tief.

- **Deckel** (Haube, z −4,6 bis 9,0): Innenraum 71,4 × 51,0 mm (0,4 mm Luft neben den USB-C-Buchsen). Deckelunterseite 0,3 mm über dem OLED-Glas. Alle vier Wände bleiben ganz; in der Ecke oben rechts enden sie bei z 7,4 (Unterseite der Deckplatte). Dort eine Öffnung (x ≥ 50,3, ky ≤ 24,6) mit Falz 1,0 × 0,8 mm an der linken und vorderen Kante, darin sitzt der Aufsatz.
- **Aufsatz** (Ecke oben rechts, Oberseite z 18,5): Einsatz in die Öffnung, der Rand liegt im Falz und auf den Wänden. Führung durch Schürzen (1,0 mm) innen an der linken, vorderen und hinteren Kante der Öffnung, rechts durch die Buchsen. Halt durch drei Schnapphaken (einer links, zwei vorne) mit flacher Rastfläche, Nase 0,8 mm, 0,5 mm Überdeckung mit Rastleisten unter der Deckelkante. Laborbuchsen in der rechten Wand, Achse z 10,6 (Loch ganz über der Deckelwand), ky 6,3 (−) und 17,9 (+), Abstand 11,6 mm. Loch 6,2 mm für 4-mm-Buchsen mit M6-Gewinde, innen Platz für Mutter SW 10 und 19 mm Einbaulänge. Die Mutter liegt innen an Aufsatz- und Deckelwand an und klemmt beide zusammen. Oben: Kurzschluss-Block und „+“/„−“.
- **Aufsatz flach** (Blindstück, `aufsatz_flach.*`): Platte bündig mit der Deckeloberseite, Schürzen an allen vier Seiten, gleiche Haken, Klemmrohr über MH3. Kurzschluss-Block auf der Oberseite. Der Labormodus-Ausgang J3 hat in dieser Variante keinen Ausgang aus dem Gehäuse, das bleibt so (Chris 09.12.2026: keine Kabeldurchführung).
- **Bodenplatte** (1,6 mm, von unten eingeschoben, 0,3 mm Spiel zur Wand): 7 Stützen (Ø 3 mm) und 2 Zentrierstifte (Ø 2,7 mm in MH3/MH4) tragen die Platine 3 mm über dem Boden. Von oben drücken ein Klemmrohr um MH4, ein Stift bei (68,8 / 48,3) und zwei Niederhalter an der hinteren und rechten Deckelwand. 6 Wandleisten legen die Höhe der Platte fest.
- **Rasten:** 7 federnde Laschen im Deckel, 6 mm breit, 1,2 mm dick, Schlitze 0,8 mm, Rastnase 0,5 mm mit 45°-Flanken, lösbar mit dem Fingernagel. Gegenstück: Nut in der Kante der Bodenplatte (1 mm länger, 0,5 mm größer als die Nase).
- **Labortaster SW5–SW9 (V+, V−, I+, I−, LAB):** L-Hebel, 6,0 mm breit, Schlitze 0,8 mm, am Filmscharnier (0,6 × 2,0 mm) aufgehängt. Unter dem Hebelbein 1,4 mm frei (v3: 0,4 mm, beim Druck zugegangen, daher kaum Bewegung). Innen am Bein ein Stößel Ø 2,2 mm mittig auf den Tasterstößel, Restspalt 0,15 mm. Druck von oben oder von vorne, Übersetzung ca. 1 : 1,5.
- **Bedientasten SW1–SW3:** unverändert (funktionieren laut Probedruck gut). Zunge 6 × 11,4 mm mit Filmscharnier, Schlitze 0,5 mm, Stößel Ø 2,4 mm, 0,15 mm über dem Taster, Griffring graviert.
- **LEDs D10–D13:** Löcher Ø 2,2 mm in einer gemeinsamen Lichtblende (13 × 3,6 mm) bis 0,3 mm über die LEDs. Beschriftung OUT, LAB, CL, ST fett, 2,4 mm hoch, unter den LEDs.
- **Öffnungen:** USB-C IN/OUT 12,6 × 6,8 mm, Schalllöcher über dem Summer, Lüftungsschlitze über und unter dem Leistungspfad, Display-Fenster 23,8 × 16 mm mit 1-mm-Fase. Kein Loch für SW4, kein Kabelausgang an der Vorderwand.
- **Leitungsweg** J3 → Buchsen: Litze (bis Ø 2,2 mm) senkrecht aus J3, dann über der Platine bei x ≈ 62–65 nach hinten in den Aufsatz (zwischen Lichtblende und J2 hindurch). Pad 1 (x 61,85) = VBUS_OUT an „+“, Pad 2 (x 66,93) = GND an „−“.
- **Oberseite Deckel:** Penoid-Logo links (Strich ≥ 0,8 mm), IN/OUT an den Buchsen. **Signatur:** Unterseite der Bodenplatte.
- **Zusammenbau:** Buchsen durch die Aufsatzwand stecken, Aufsatz von oben in die Öffnung des Deckels rasten, Muttern innen aufschrauben (klemmen Aufsatz und Deckelwand), Litzen an Buchsen und J3 löten, Platine von unten einlegen, Bodenplatte einrasten.
- **Prüfung:** `src/check.py` meldet 0 Kollisionen mit den 795 Körpern des STEP (beide Aufsätze, Buchsen-Platzhalter, Leitungsweg) und 0 Überschneidungen der Druckteile untereinander.

## Mechanische Eingangsdaten (aus `hardware/usb-pd-lernboard.kicad_pcb`)

Stand der Platinendatei vom 17.11.2026, gelesen am 08.12.2026. Koordinaten in mm, KiCad-Ursprung oben links, y wächst nach unten. Alle Bauteile oben (F.Cu), außer den Testpunkten. **Vor der Konstruktion am echten Board nachmessen.**

**Platine:** 70 × 50 mm, Rechteck. Unterkante mit fünf Ausschnitten (ca. 4,6 mm breit, 0,8 mm tief) für die Stößel der Seitentaster.

| Teil | Ref | Lage (x / y) | Gehäuse braucht |
| --- | --- | --- | --- |
| USB-C Eingang (Netzteil, Master-USB) | J1 | 4,7 / 33,9, linke Kante | Ausschnitt links |
| USB-C Ausgang (Verbraucher, Slave-USB) | J2 | 65,3 / 33,9, rechte Kante | Ausschnitt rechts |
| OLED 0,96" (Modul ca. 27,8 × 27,2 mm, Stiftleiste oben) | J4 | Stecker 31,19 / 3,6, Displaymitte ca. 35 / 15,6 | Fenster oben, Modul wie im STEP (Glas oben z 7,09) |
| Befestigung Display (M2, 2,2 mm) | MH1, MH2 | 23,45 / 27,4 und 46,55 / 27,4 | Abstandshalter oder Dome |
| Befestigung Platine (M3, 3,2 mm) | MH3, MH4 | 66,5 / 3,5 und 3,5 / 16,5 | nur zwei Löcher, diagonal |
| Bedientasten Master (SMD von oben, 3,9 × 3,0) | SW1, SW2, SW3 | x 26 / 35 / 44, y 31,9 | Tastenkappen oder Stößel von oben; SW1 ist zugleich Master-Boot |
| Boot-Taste Slave | SW4 | 66,7 / 8,45 | muss nicht erreichbar sein (Chris 08.12.2026) |
| Labortaster seitlich (TS365CA) | SW5–SW9 | x 17 / 26 / 35 / 44 / 53, y 46,73 | Stößel an der Unterkante, Betätigung von vorne |
| Status-LEDs weiß 0603 | D10–D13 | x 50,4 / 53,8 / 56,8 / 59,8, y 31,9 | Lichtfenster oder Lichtleiter |
| Labormodus-Lötlöcher 5,08 mm (unbestückt) | J3 | 61,85 / 44,88 (Pad 1 VBUS_OUT, Pad 2 GND) | Litze 5 A zu den Laborbuchsen im Aufsatz |
| Summer 5 × 5 mm | BZ1 | 4,6 / 46,4 | Schallöffnung |
| Leiterbahnantenne 2,4 GHz | AE1 | 12,82 / 6,5, oben links | kein Metall, keine Schrauben, keine Metallfolie darüber |
| Lastschalter, Shunt (Wärme bei 5 A) | Q70, Q71, R76 | 12–29 / 38,6–42 | Lüftung prüfen |
| Testpunkte (Unterseite) | TP1–TP7 | Unterseite | optional Zugang von unten |

## Stand

- 08.12.2026: Bereich angelegt, Projekt gesichtet, mechanische Eingangsdaten aus der Platinendatei gelesen, Bereich in `docs/SCHNITTSTELLEN.md` angemeldet (Änderungshistorie und Änderungsanfrage).
- 08.12.2026: Vorgaben von Chris aufgenommen (3D-Druck, Rasten, Winkelhebel für die Labortaster, Stößel, LED-Löcher, Logo), Werkzeug build123d gewählt.
- 08.12.2026: build123d in `.venv` installiert (Chris OK). STEP eingelesen, Maße ermittelt. Entwurf v1 gebaut (Deckel + Bodenplatte), 0 Kollisionen, Ansichten in `out/`. Nicht gedruckt.
- 22.12.2026: Aufgeräumt (Chris): `.venv` (600 MB), Platinen-STL (16 MB), STEP-Ausgaben, alte Kontrollbilder, CSV-Auszüge, Viewer und Hilfsskripte (`inspect_*.py`, `export_board.py`) gelöscht. STEP-Export nur noch mit `--step`. Bereichsdatei von `README.md` nach `CLAUDE.md` verschoben, neue `README.md` für GitHub, `requirements.txt` und `.gitignore` angelegt. Hinweis: `docs/SCHNITTSTELLEN.md` nennt noch `gehaeuse/README.md` als Bereichsdatei und Ort der Maßliste.
- 09.12.2026: Entwurf v4 nach Probedruck (Chris): Seitenhebel bewegten sich kaum (Spalt unter dem Hebelbein und 0,5-mm-Schlitze zugedruckt) → 1,4 mm frei, 0,8-mm-Schlitze, längeres Scharnier, Stößel Ø 2,2 am Hebel. Deckel ging kaum drauf → Innenraum +0,4 mm, Bodenplatte 0,3 mm Spiel, Rastschlitze 0,8 mm. LED-Löcher zu / Symbole kaum sichtbar → Löcher 2,2 mm, Schrift fett 0,6 mm tief. Aufsatz fiel ab → neu als Einsatz mit Falz, Schürzen und Haken mit flacher Rastfläche, Deckelwände bleiben ganz. 0 Kollisionen. Nicht gedruckt.
- 09.12.2026: Entwurf v3: zweiter Aufsatz „flach“ ohne Laborbuchsen (Wunsch Chris). Haken angehoben (stießen an SOT-23/TSSOP). Fehler aus v1/v2 behoben: die Eckanschläge überschnitten sich mit den Eckstützen der Bodenplatte, jetzt Wandleisten; `check.py` prüft die Druckteile jetzt auch untereinander. Nicht gedruckt.
- 09.12.2026: Entwurf v2: Laborbuchsen im neuen Aufsatz oben rechts statt Kabelausgang J3, SW4 ohne Zugang, Klemmrohr MH3 durch Niederhalter ersetzt, LED-Beschriftung unter die LEDs, Kurzschluss-Block auf den Aufsatz. 0 Kollisionen. Nicht gedruckt.

## Offene Punkte (Gehäuse)

1. Erledigt 08.12.2026: OLED sitzt wie im STEP (Glas oben bei z = 7,09, ohne Buchsenleiste), Chris bestätigt.
2. **Hub und Kraft der Taster:** Hub des TS365CA und der SMD-Taster SW1–SW3 nicht aus dem Datenblatt geprüft (Annahme: ca. 0,25 mm). Spalt Hebelstößel–Tasterstößel 0,15 mm (`PLUNGER_GAP`), Stößel SW1–SW3 0,15 mm über dem Taster. Nach dem Probedruck anpassen.
3. **Probedruck v4:** erster Druck (v3) am 09.12.2026: Zungen gut, Hebel, Passung, LEDs, Schrift und Aufsatz mangelhaft, in v4 geändert. Material und Drucker von Chris noch nicht bekannt (Annahme PETG, Düse 0,4). Neu zu prüfen: Hebelweg, Halt des Aufsatzes (Haken 0,5 mm Überdeckung), Passung Deckel. Filmscharnier 0,6 mm = 3 Schichten.
4. **Laborbuchsen:** Typ nicht bestätigt (angenommen 4 mm, M6, Loch 6,2 mm, Mutter SW 10, 19 mm Einbaulänge, Körper Ø ≤ 8 mm). Chris nennt Typ oder LCSC-Nummer, dann Maße prüfen. Litzenquerschnitt für 5 A (Ø ≤ 2,2 mm im Leitungsweg) mit Chris klären.
5. Kurzschluss-Block: Nachzeichnung nach Chris' Bild, Proportionen geschätzt. Abnahme durch Chris, oder er legt eine Vektordatei ab.
6. Prüfen, ob das STEP vom 08.12.2026 dem gefertigten Board entspricht (Umbauanleitung in `hardware/umbau/`).
7. Wärme bei 5 A: Lüftungsschlitze oben und unten über dem Leistungspfad vorgesehen, Temperatur am Board messen.
8. Vias unter den Stützen nicht geprüft (die Stützen sind aus Kunststoff und drücken nur auf den Lötstopplack).
9. Vorschlag an Chris: Bereich Gehäuse in die Tabelle der Wurzel-`CLAUDE.md` aufnehmen, Commit-Präfix `geh:`.
