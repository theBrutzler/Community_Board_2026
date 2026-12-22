# WCH-SDK-Auszug (openwch/ch570, Apache 2.0, siehe LICENSE)

Kopie von `EVT/EXAM/SRC` (RVMSIS, Startup, Ld, StdPeriphDriver) und `EVT/EXAM/BLE/{HAL,LIB}` aus https://github.com/openwch/ch570 (Stand 25.11.2026, Branch main, BLE-Bibliothek V1.4; vorher V1.2 vom 10.11.2026). `libISP572.a` gibt es seit dem Update nicht mehr, die Flash-Funktionen stehen in `CH57x_flash.c`.

Änderung gegenüber dem Original:
- `SRC/RVMSIS/core_riscv.h`: `__MCPY` nutzt die WCH-Instruktion `mcpy` nicht mehr (xPack-GCC kennt sie nicht), stattdessen eine Byteschleife. Nur genutzt von `__wrap_memcpy` in `CH57x_sys.c`.

Nicht ändern, sondern bei Bedarf neu aus dem Original kopieren.
