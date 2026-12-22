# Tamaguino-Port

> **Nicht Teil des Builds.** `make` baut die Master-Firmware ohne Tamaguino (`TAMA ?= 0` in `master/Makefile`). Grund: GPL-3.0-Code und die geschlossene WCH-BLE-Bibliothek dürfen nicht gemeinsam in einem weitergegebenen Image stecken. Mit `make TAMA=1` lässt er sich für den Eigengebrauch einbauen. Solche Images nicht weitergeben, auch nicht über die App.

Start: im Betrieb die Labortasten **V+ und V− gleichzeitig** drücken (ca. 0,2 s). Der Ausgang wird abgeschaltet, der Chip startet neu und es läuft Tamaguino statt der Labornetzteil-Firmware, ohne BLE, USB und Messung. Zurück: wieder V+ und V− gleichzeitig (Neustart in die normale Firmware).

- `tamaguino.c`: Tamaguino von Alojz Jakob (https://github.com/alojzjakob/Tamaguino, `Tamaguino/Tamaguino.ino`), **GPL-3.0** (`LICENSE-GPL-3.0.txt`). Spiellogik unverändert, Änderungen im Dateikopf.
- `tama_port.c/.h`: Ersatz für Arduino und Adafruit-GFX (eigener Code). Framebuffer 1 KB im BLE-Heap `MEM_BUF`, der im Tamaguino-Modus frei ist.
- `glcdfont.h`: 5x7-Schrift aus Adafruit-GFX, BSD (`LICENSE-Adafruit-GFX-BSD.txt`).
- Tasten: Tamaguino-Taste 1/2/3 = Board-Taste 1 (PA2, aktiv high) / 2 (PA8, aktiv low) / 3 (PA9, aktiv low).
- Ton: `tone()`/`noTone()` gehen per I2C an den Summer des Slaves (Register 0x40–0x42). Ohne laufende Slave-Firmware bleibt es still.
- Neustart nach dem Tod des Haustiers: Chip-Reset mit Marke in `R8_GLOB_RESET_KEEP`, damit wieder Tamaguino startet.

**Lizenz-Hinweis:** Das Master-Image enthält damit GPL-3.0-Code und zugleich die geschlossene WCH-BLE-Bibliothek. Für den Eigengebrauch kein Problem. Werden Images weitergegeben (z. B. über die App), ist das vermutlich nicht GPL-konform. Vor einer Veröffentlichung klären (z. B. Tamaguino als eigenes Image ohne BLE-Bibliothek).
