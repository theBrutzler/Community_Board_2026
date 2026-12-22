# Gehäuse für das USB-PD-Lernboard

3D-druckbares Gehäuse für das USB-PD-Lernboard (70 × 50 mm, zwei WCH CH572D). Es kommt ohne Schrauben aus und wird nur gerastet. Die Labortaster an der Vorderkante lassen sich von oben und von vorne bedienen. Das Modell ist parametrisch in Python ([build123d](https://github.com/gumyr/build123d)) geschrieben und wird gegen das 3D-Modell der bestückten Platine auf Kollisionen geprüft.

![Das komplette Gerät](bilder/geraet_komplett.png)

| Explosionsansicht | Platine auf der Bodenplatte |
| --- | --- |
| ![Explosionsansicht](bilder/geraet_explosion.png) | ![Platine auf der Bodenplatte](bilder/geraet_offen.png) |

| Gehäuse mit Laborbuchsen | Rückseite |
| --- | --- |
| ![Gehäuse mit Laborbuchsen](bilder/gehaeuse_buchsen.png) | ![Rückseite mit Buchsen und USB-C-Ausgang](bilder/geraet_hinten.png) |

Die Ansichten mit Platine kombinieren die Druckteile aus `out/` mit dem 3D-Export der Platine aus KiCad (`kicad-cli pcb export glb`). Beide liegen im selben Koordinatensystem, die Platine sitzt also genau so, wie `src/check.py` sie prüft.

| Mit Laborbuchsen | Ohne Laborbuchsen (flach) |
| --- | --- |
| ![Rückseite mit Laborbuchsen](bilder/rechts_hinten.png) | ![Flache Variante](bilder/gehaeuse_flach.png) |

## Druckteile

Die Dateien liegen in [`out/`](out), jeweils als 3MF und STL.

| Teil | Datei | Hinweis |
| --- | --- | --- |
| Deckel | `deckel` | mit der Oberseite aufs Bett |
| Bodenplatte | `boden` | mit der Unterseite aufs Bett |
| Aufsatz mit Laborbuchsen | `aufsatz` | mit der Oberseite aufs Bett; **oder** … |
| Aufsatz flach | `aufsatz_flach` | … das Blindstück ohne Buchsen, mit der Oberseite aufs Bett |

Pro Gehäuse druckst du also Deckel, Bodenplatte und **einen** der beiden Aufsätze. Keines der Teile braucht Stützen.

Die Maße sind für eine 0,4-mm-Düse und 0,2 mm Schichthöhe ausgelegt; als Material ist PETG angenommen. Die Filmscharniere der Tasten sind 0,6 mm dick, also drei Schichten. Diese Dicke beim Slicen nicht verändern.

## Aufbau

- **Bedientasten SW1–SW3** (unter dem Display): federnde Zungen mit Filmscharnier und Stößel.
- **Labortaster SW5–SW9** (V+, V−, I+, I−, LAB): L-förmige Hebel mit Filmscharnier. Ein Druck von oben oder von vorne bewegt einen Stößel auf den seitlichen Taster.
- **LEDs:** vier Löcher in einer gemeinsamen Lichtblende, darunter die Beschriftung OUT, LAB, CL, ST.
- **Display:** Fenster mit Fase, der Deckel liegt 0,3 mm über dem OLED-Glas.
- **Aufsatz oben rechts:** Er sitzt als Einsatz in einer Öffnung des Deckels mit Falz, wird von Schürzen geführt und von drei Schnapphaken gehalten. Die Variante mit Buchsen trägt zwei 4-mm-Laborbuchsen in Richtung des USB-C-Ausgangs.
- **Bodenplatte:** Sie rastet mit sieben Laschen ein und trägt die Platine auf Stützen und zwei Zentrierstiften.
- **Oberseite:** Penoid-Logo und Kurzschluss-Block. Auf der Unterseite der Bodenplatte steht eine Signatur.

| Deckel von innen | Aufsatz von innen | Bodenplatte von unten |
| --- | --- | --- |
| ![Deckel innen](bilder/deckel_innen.png) | ![Aufsatz innen](bilder/aufsatz_innen.png) | ![Boden unten](bilder/boden_unten.png) |

## Zusätzliche Teile (nur Variante mit Buchsen)

| Teil | Annahme im Modell |
| --- | --- |
| 2 Laborbuchsen 4 mm, rot und schwarz | Gewinde M6, Einbauloch 6,2 mm, höchstens 19 mm Einbaulänge, Körper Ø ≤ 8 mm |
| 2 Muttern M6 | Schlüsselweite 10 mm |
| Litze für 5 A | Ø höchstens 2,2 mm mit Isolierung |

Den genauen Buchsentyp prüfe vor dem Druck an deinem Teil; die Maße stehen als Parameter `SOCK_*` in `src/gehaeuse.py`.

## Zusammenbau

1. Variante mit Buchsen: Buchsen von außen durch die rechte Wand des Aufsatzes stecken.
2. Den Aufsatz von oben in die Öffnung des Deckels drücken, bis die Haken einrasten.
3. Die Muttern innen aufschrauben. Sie klemmen Aufsatz und Deckelwand zusammen.
4. Litzen anlöten: Pad 1 von J3 (VBUS_OUT) an „+“, Pad 2 (GND) an „−“. Die Litzen laufen über der Platine zwischen Lichtblende und USB-C-Ausgang nach hinten.
5. Den Deckel umdrehen und die Platine von unten einlegen.
6. Die Bodenplatte einrasten. Zum Öffnen die Laschen mit dem Fingernagel nach außen drücken.

Die Slave-Boot-Taste SW4 ist im geschlossenen Gehäuse nicht erreichbar.

## Selbst anpassen und neu erzeugen

Alle Maße stehen als Parameter oben in [`src/gehaeuse.py`](src/gehaeuse.py), etwa die Spiele `CLR`, `FIT`, `LEVER_SLOT` und `PLUNGER_GAP` oder die Rastnasen `SNAP_BUMP` und `POD_HOOK_BUMP`.

```powershell
python -m venv .venv
.venv\Scripts\python.exe -m pip install -r requirements.txt
.venv\Scripts\python.exe src\gehaeuse.py
```

| Skript | Zweck |
| --- | --- |
| `src/gehaeuse.py` | erzeugt alle Druckteile in `out/` (mit `--step` zusätzlich STEP) |
| `src/check.py` | prüft auf Kollisionen mit dem bestückten Platinenmodell (`../hardware/gehaeuse/usb-pd-lernboard_bestueckt.step`) und der Druckteile untereinander |
| `src/render.py` | zeichnet die Bilder in `bilder/` |

Getestet mit Python 3.12, build123d 0.14.

## Stand

Entwurf v4 vom 09.12.2026. Er ist nach dem ersten Probedruck überarbeitet: mehr Spiel, breitere Schlitze, größere LED-Löcher, fettere Schrift und ein neu geführter Aufsatz. v4 selbst ist noch nicht gedruckt. Der Hub der Taster ist geschätzt (etwa 0,25 mm), nicht gemessen. Arbeitsstand, Maßliste der Platine und offene Punkte stehen in [`CLAUDE.md`](CLAUDE.md).

Konstruiert mit Claude Opus 5.5 (Anthropic).
