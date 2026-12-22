# RAM-Budget CH572D (12 KB = 12288 B)

Stand 10.11.2026. **Alle Werte außer den gemessenen sind Schätzungen.** Gemessen ist nur das WCH-Beispiel `BLE/Peripheral` (xPack-GCC 15.2, `-Os`, siehe MACHBARKEIT.md). Pflege: Nach jedem Build `riscv-none-elf-size -A` auswerten und die Spalte „Ist“ eintragen.

## Was der Linker „RAM used“ nennt

RAM-Bedarf = `.highcode` + `.data` + `.bss`. Der **Stack liegt am RAM-Ende und ist in „used“ nicht enthalten.** Die Zahl „2,6 KB frei“ aus dem Linktest ist also Stack **und** alles andere zusammen.

Das WCH-Beispiel mit BLE (gemessen):

| Posten | Bytes | Bemerkung |
| --- | --- | --- |
| `.highcode` (Code im RAM, WCH-Bibliothek und SDK) | 3836 | Läuft aus dem RAM, damit Funk-Interrupts schnell sind. Kommt aus dem Linkerskript, durch Weglassen von `.highcode`-Marken im eigenen Code beeinflussbar, in der Bibliothek nicht. |
| BLE-Heap `MEM_BUF` | 3584 | `BLE_MEMHEAP_SIZE` = 7·512. WCH-Doku nennt 6 KB als Minimum, das Beispiel läuft mit 3,5 KB. |
| restliche `.bss` + `.data` (Stack-Zustand, Profil, HAL, TMOS) | 2208 | 744 B `.data` + 5048 B `.bss` − 3584 B Heap |
| **Summe** | **9628** | Linker meldet 9632 B (78 %) |
| frei für Stack + Firmware | 2656 | |

## Master (mit BLE) – Zielbudget

| Posten | Soll | Bemerkung |
| --- | --- | --- |
| BLE: highcode + Heap + Reste | 9628 | wie oben, gemessen |
| Stack | 1024 | Mindestwert. Interrupts mit tiefem Aufruf (PD-Dekodierung) messen. |
| Capture-Ringpuffer (pdlib) | 512 | 128 Einträge zu 4 B. Eine PD-Nachricht hat bis ca. 100 Flanken pro Nachricht, Reserve nötig. |
| PD-Nachrichtenpuffer + Policy-Zustand | 192 | RX 32 B, TX 32 B, Source_Caps 7 PDOs = 28 B, Zustand |
| USB-CDC (Endpunktpuffer + Ring) | 256 | EP0 64 B, Daten 64 B ×2, Ring |
| I2C-Master (Puffer + Spiegel der Slave-Register) | 128 | |
| OLED: **eine Seite** zu 128 B, kein Framebuffer | 128 | Kein 1-KB-Framebuffer. Anzeige in Häppchen seitenweise (passt zu „Display in Häppchen aktualisieren“). |
| App-Protokoll (Rahmenpuffer) | 128 | |
| Tamaguino-Zustand | 96 | |
| **Summe Firmware ohne BLE** | **2464** | |
| **Gesamt** | **12092** | |
| **Reserve** | **196** | **Praktisch keine. Kein Pufferwachstum möglich.** |

Das geht nur mit allen Sparmaßnahmen. Wenn der Linker oder ein Test mehr braucht, muss eine Stellschraube gezogen werden.

## Stellschrauben (Ersparnis geschätzt)

| Maßnahme | Ersparnis | Preis |
| --- | --- | --- |
| `gattprofile.c` (Beispielprofil) durch eigenes schlankes Profil mit 1 Service ersetzen | ca. 200–400 | Arbeit, eigenes Profil ohnehin nötig |
| `BLE_BUFF_NUM` 3→2 | ca. 30–60 | langsamerer Durchsatz, bei den kleinen Rahmen egal |
| `BLE_MEMHEAP_SIZE` 3584→3072 | 512 | Stack könnte instabil werden, mit WCH-Minimum 6 KB im Widerspruch, **nur testen, nicht annehmen** |
| App-Rahmenpuffer und USB-Ring teilen | ca. 128 | USB-CDC und BLE-App nicht gleichzeitig |
| Capture-Ring auf 64 Einträge | 256 | Gefahr von Überlauf bei langen Nachrichten, mit Selbsttest messen |
| `.highcode` des Beispiel-SDK (`CH57x_sys.c`, `RTC.c`) auf Flash verlagern | ca. 100–400 | Zeitverhalten der betroffenen Funktionen prüfen |
| Heap-Überlagerung: BLE-Heap nur nutzen, wenn kein PD-Verkehr läuft | bis 3500 | **Sehr riskant** (PD braucht den Ring dauernd, Master darf den Vertrag nicht verpassen). Nicht empfohlen. |

## Slave (ohne BLE)

Kein Bluetooth, deshalb kein Engpass. Schätzung: Stack 1024 + Capture-Ring 512 + PD 192 + USB-CDC 256 + I2C-Slave-Registertabelle und Puffer 192 + Lastschalter/Entladung/Buzzer-Zustand 64 = **ca. 2240 B von 12288 B**, über 10 KB Reserve.

## Entscheidungsbedarf

1. Ist der Master mit BLE bei ca. 200 B Reserve akzeptabel, oder soll ein Umweg gesucht werden? Eine **Alternative ohne Hardwareänderung** gibt es nicht (Bluetooth nur am Master ist fest entschieden, kein BLE am Slave).
2. Erster Test mit echtem Aufbau: BLE-Stack, pdlib-Capture und USB gleichzeitig linken und das Budget messen, bevor die Policy-Engine entsteht.

## Nachtrag 10.11.2026: Was beim BLE-RAM noch zu holen ist

OLED ist ein SSD1306 (laut Projektinhaber). Seitenweise Ausgabe mit 128-B-Puffer passt.

Auswertung der Map des WCH-Beispiels (gemessen, Posten über 2 KB sind der Heap und `.highcode`):

| Posten im RAM | Bytes | Vermeidbar? |
| --- | --- | --- |
| BLE-Heap `MEM_BUF` | 3584 | Nein (siehe Stellschrauben, Minimum laut WCH 6 KB) |
| `.highcode` aus WCH-SDK `CH57x_sys.c` | 990 | Ja, das ist SDK-Code, nicht Bibliothek. Mit ch32fun entfällt er, die nötigen Funktionen (Takt, Systick) werden eigener Code. Ersparnis netto geschätzt 500–900 |
| `.highcode` aus `libISP572.a` (Flash-Routinen) | 782 | Vielleicht. Nur nötig für Flashschreiben (SNV/Bonding). Ohne SNV (Autorisierung per Tastendruck, kein Bonding) eventuell entfernbar. **Ungeprüft**, ob die BLE-Bibliothek davon abhängt |
| `.highcode` BLE-Bibliothek (`tmos`, `ip`, `lle`, `memory`, `bb`, …) | ca. 1800 | Nein, Teil der Bibliothek |
| newlib-Stdio (`findfp` 312 + `impure` 76) | 388 | Ja, kommt von printf/stdio-Nutzung. Ohne stdio weg |
| Beispielprofil `gattprofile.c` (`.data`) | 374 | Ja, eigenes Profil mit 1 Service kleiner, geschätzt 100–150 B |
| BLE-Zustand (`gapgattserver`, `gattservapp`, `ll`, `l2cap`, `role`, `gap`, …) | ca. 700 | Nein |

**Realistische Ersparnis: ca. 1,4–2,0 KB** (SDK-Code raus 500–900, stdio 388, Profil ca. 250, ISP 782 nur falls möglich). Das hebt die Master-Reserve von ca. 200 B auf etwa 1,6–2,2 KB. Das sind Schätzungen aus dem Beispiel-Build, bestätigt erst ein Build mit ch32fun-Startcode.

Empfehlung: kein stdio/printf im Master-Image (Logs über eigene CDC-Funktion), eigenes schlankes GATT-Profil, SNV/Bonding ausschalten und prüfen, ob `libISP572.a` dann entfällt. Heap bleibt bei 3,5 KB.

## Messung 27.11.2026 (Master mit BLE-Lib V1.4, eigenes Profil)

Gemessen mit `riscv-none-elf-size -A build/master.elf`:

| Posten | Bytes |
| --- | --- |
| `.highcode` (WCH-SDK/Lib im RAM plus unsere Safe-Access-Funktionen, siehe `RAMFUNCS`) | 5500 |
| `.data` | 340 |
| `.bss` (davon BLE-Heap 3584) | 4692 |
| **Summe** | **10532** (Linker: 10536) |
| frei für Stack und alles Weitere | ca. 1750 |

Gegenüber dem Linktest vom 10.11.: `.highcode` +1,7 KB (neue Lib V1.4 und unsere RAM-Funktionen, ohne die die RTC-Initialisierung hängt), `.data`/`.bss` −0,8 KB (kein newlib-printf, kein WCH-Beispielprofil). Die Schätzung „ca. 200 B Reserve“ gilt damit nicht mehr; real sind ca. 1,7 KB frei, aus denen Stack, pdlib, USB-CDC, OLED-Seite und App-Protokoll kommen müssen. Neu rechnen, sobald USB und pdlib dazukommen.

## Ist-Stand Master 04.12.2026 (Map, nach DISPLAY Format 2)

RAM 12 KB (0x20000000–0x20003000):

| Block | Größe | Bemerkung |
| --- | --- | --- |
| Code im RAM (`.highcode`, inkl. Vektortabelle) | 5376 B | davon ca. 5050 B Funktionen: BLE-Bibliothek (Funk-Interrupts, TMOS), Safe-Access-Funktionen (SetSysClock 686, RTC_InitTime 558, RTC_InitClock 280, HAL_TimeInit 254), Flash-Funktionen (ca. 900 B) |
| `.data` | 400 B | |
| `.bss` | 2340 B | größte: txBuf 256 (USB-TX), txRing 192 (BLE-TX), urx 128, ep2Buf 128, pageBuf 128, gapAttrTbl 144, attrTbl 96, gBleLlPara 88, bufUsb 72 |
| BLE-Heap `MEM_BUF` | 3584 B | WCH-Vorgabe 512*7; Tamaguino liegt im Overlay darin |
| Stack | 588 B | gemessen frei min. ca. 100–150 B (vor Format 2) |

Ansatzpunkte (Schätzung, nicht gemessen): BLE-Sendering 192 → 160 B (+32), Flash-Funktionen im RAM prüfen (Master schreibt kein Flash; ggf. 500+ B), Init-Funktionen (ca. 1,8 KB, nur beim Start gebraucht) nach dem Start als Stack/Puffer wiederverwenden, BLE-Heap messen und verkleinern, LogLine (121 B auf dem Stack) direkt in den Sendepuffer schreiben.

## Nach der RAM-Optimierung 04.12.2026 (gebaut, nicht am Board getestet)

| Block | vorher | nachher |
| --- | --- | --- |
| `.highcode` | 5376 B | 3628 B (sys.c-Funktionen einzeln, Startfunktionen ausgelagert) |
| `.bss` | 2340 B | 1336 B |
| Overlay `.initcode` / `.lateram` | – | 1592 B (Startfunktionen, danach 1096 B Puffer, ca. 500 B frei) |
| BLE-Heap | 3584 B | 3584 B (Messung im Scan-Log, dann verkleinern) |
| Stack | 588 B | 1744 B |
