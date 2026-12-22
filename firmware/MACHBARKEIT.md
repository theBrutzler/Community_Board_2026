# Machbarkeit Firmware (Stand 10.11.2026)

Grundlage: ch32fun-Ordner `firmware/ch32fun/` (kein Git-Repo, Version unbekannt) und Datenblatt `docs/CH572DS1_en.pdf`. Nichts davon wurde auf Hardware getestet.

| Funktion | Beispiel für CH570/CH572? | Pfad | Bemerkung |
| --- | --- | --- | --- |
| USB-Gerät (CDC) | ja | `examples_usb/USBFS/usbfs_cdc_tty` | Makefile steht auf CH570, CH572 ist baugleich beim USB. Bootloader-Beispiel `examples_usb/bootloader` (mit CH570-Linker) liegt auch da. |
| Komparator mit interner Referenz | ja | `examples_ch5xx/comparator_adc_demo` | Nutzt R32_CMP_CTRL, Referenz, Eingangswahl PA7/PA3 und Capture-Kopplung. Dort als Mess-Trick (RC-ADC), für CC-Empfang umzubauen. |
| Komparator → Timer-Capture mit DMA | teilweise | `examples_ch5xx/ch57x_timer_capture` | Capture per Interrupt/FIFO vorhanden. **DMA mit RB_TMR_DMA_LOOP: kein Beispiel**, selbst bauen (Register in `ch32fun/ch5xxhw.h`, Datenblatt Timer-Kapitel). |
| I2C-Master | nur CH582 | `examples_ch5xx/i2c_sensors` | Gleiches Register-Layout (0x4000_4800, STM32-artig), Datenblatt nennt I2C auch für CH572. Portierung nötig. |
| I2C-Slave | nein | – | Hardware kann Slave (Datenblatt, SCL „Master und Slave“). Kein Beispiel, selbst bauen. |
| PWM (Buzzer) | ja | `examples_ch5xx/ch57x_timer_capture` (PWM-Ausgang), `pwm_basic` ist CH582 | Achtung: laut Beispiel haben CH570Q/E keine PWM-Ausgänge. CH572D prüfen. |
| Systick / Software-Timer | ja | `examples_ch5xx/systick_irq` | |
| BLE (WCH-Stack) | nein | – | ch32fun hat nur **iSLER** (rohes BLE-Funk-Link-Layer, `examples_ch5xx/iSLER`, `ble_beacon`), keinen GATT-Stack. Für die App-Verbindung (Web Bluetooth) braucht es einen Stack: WCH-SDK einbinden oder GATT auf iSLER selbst schreiben. **Größter Risikopunkt.** |
| GPIO PA7/PA8 (Reset-Funktion) | Registersicht ja | `ch32fun/ch5xxhw.h` | Nur Datenblatt-Prüfung, kein Beispiel nötig. |

## Toolchain-Stand

- installiert am 10.11.2026: GNU Make 4.4.1 (winget `ezwinports.make`), xPack riscv-none-elf-gcc 15.2.0-1 (`%USERPROFILE%\tools\gcc\...\bin`, im Benutzer-PATH), wchisp 0.3.0 (cargo)
- Testbuild `examples_ch5xx/blink` mit `TARGET_MCU=CH570 TARGET_MCU_PACKAGE=CH572D` läuft durch (564 B Flash, 240 KB Flash und 12 KB RAM erkannt). Neue Shells brauchen einen Neustart für den PATH.
- offen: WinUSB-Treiber für den Bootloader (Zadig), Flashtest mit echter Hardware
- ch32fun ist ohne `.git` kopiert, als Submodul ist es nicht eingebunden (Roadmap-Entscheidung: Submodul).

## Bluetooth (geklärt am 10.11.2026, nur Papierprüfung)

**Ergebnis: machbar, aber RAM ist der Engpass.**

- WCH liefert im Repo openwch/ch570 (Apache 2.0) eine fertige Bibliothek `EVT/EXAM/BLE/LIB/libCH572BLE_PERI.a` (612 KB Archiv, ca. 100 KB Code, 1 KB Daten) mit Header `CH572BLEPeri_LIB.h`. Sie enthält GAP/GATT/ATT/L2CAP, TMOS-Scheduler und Verschlüsselung. Nur Peripheral-Rolle, das reicht für den Master (App verbindet sich).
- RSSI: `API_ReadRssiCmd` und Callback `gapRolesRssiRead_t` (Signalbalken ist möglich).
- Die Bibliothek ist fast eigenständig. Von außen fehlen nur ein paar Central-seitige ATT-Funktionen (als Stubs anlegen), `LL_SetPrivacyMode`, `l2capFindPsm`, `l2capNumActiveChannnels`, memcpy/memset/strlen und libgcc (64-Bit-Division). Die HAL (`MCU.c`, `RTC.c`, `SLEEP.c`, `LED.c`) liegt im WCH-Beispiel als Quelltext vor.
- Objektdateien sind mit WCHs GCC gebaut (Arch-Tag `xw2p2`, WCH-Erweiterung). Mit xPack-GCC sollte das Linken gehen, ist aber **nicht getestet**.
- **RAM:** Der Stack braucht `BLE_MEMHEAP_SIZE`, laut WCH-Kommentar mindestens 6 KB, Beispiel-Default 3,5 KB. Der CH572D hat 12 KB RAM. Es bleiben dann etwa 6 KB für pdlib-Ringpuffer, USB-CDC-Puffer, OLED-Framebuffer (1 KB) und Stack. Das wird eng und muss früh gemessen werden.
- **Flash:** ca. 100 KB Stack plus SNV-Bereich von 240 KB. Reicht, wenn Tamaguino und Rest unter ca. 130 KB bleiben.
- **Offen:** Kollision mit PD-Timing (GoodCRC ca. 195 µs, Stack ist geschlossen). Entscheidung laut CLAUDE.md: BLE nur aktiv, wenn keine PD-Kommunikation läuft. Das erst am echten Board prüfen.
- **Alternative, falls RAM nicht reicht:** GATT selbst auf iSLER (`examples_ch5xx/iSLER`). Deutlich mehr Arbeit (Link Layer, Verbindungsaufbau, Sicherheit), nicht empfohlen.
- **Empfehlung:** WCH-Bibliothek verwenden. Als ersten BLE-Test das WCH-Beispiel `BLE/Peripheral` mit xPack-GCC und ch32fun-Startcode bauen und `.map` auf RAM prüfen.

### Linktest BLE (10.11.2026)

WCH-Beispiel `EVT/EXAM/BLE/Peripheral` (Heruntergeladen nach Scratchpad, nicht im Projekt) mit xPack-GCC 15.2 gebaut, `-march=rv32imac_zicsr_zifencei`, WCH-Startcode und WCH-Linkerskript.

- **Ergebnis: baut und linkt, ohne fehlende BLE-Symbole.** Die Bibliothek `libCH572BLE_PERI.a` lässt sich also mit dem Standard-GCC einbinden (Arch-Tag `xw2p2` stört nicht beim Linken). Die in der Papierprüfung erwarteten Stubs waren nicht nötig, `gc-sections` wirft die Central-Teile weg.
- **Einzige Hürde:** Der SDK-Header `core_riscv.h` nutzt die WCH-Instruktion `mcpy` (`__MCPY`, verwendet in `__wrap_memcpy` in `CH57x_sys.c`). Der xPack-Assembler kennt sie nicht. Im Test durch eine Byteschleife ersetzt. In ch32fun gibt es dafür `examples_ch5xx/mcpy_demo`, das dort also gelöst ist.
- **Größe (BLE-Peripheral, 1 Verbindung, ein Beispielprofil):** Flash 93 KB von 240 KB (38 %), RAM 9,6 KB von 12 KB (78 %). Davon BLE-Heap `MEM_BUF` 3,5 KB (`BLE_MEMHEAP_SIZE` = 7·512 im Beispiel; die WCH-Doku im Header nennt 6 KB als Minimum, das Beispiel läuft mit 3,5 KB), Rest .data/.bss ca. 5,8 KB.
- **Folgerung:** Für pdlib, USB-CDC, OLED-Framebuffer und Master-Logik bleiben nur ca. 2,6 KB RAM, wenn BLE im Image ist. Das ist **zu knapp**. Optionen: OLED ohne Framebuffer (Seitenweise senden), USB und BLE nicht gleichzeitig puffern, BLE_BUFF_NUM kleiner, ungenutzte WCH-Profile entfernen (gattprofile.c ist groß), Tamaguino-Zustand klein halten. Realistischer Weg: schlankes eigenes GATT-Profil, RAM-Budget als eigene Tabelle führen.
- **Noch ungetestet:** Betrieb auf Hardware, Einbindung in ch32fun-Startcode (ch32fun und WCH-Startcode/Linkerskript sind verschieden), GoodCRC-Timing neben BLE.
