// Flash-Aufteilung des Masters (USB-Bootloader, SCHNITTSTELLEN 4.7): Bootloader ab 0x0000, Firmware ab APP_BASE.
// Wird auch von boot/startup_boot.S eingebunden: nur #define, kein C.
#ifndef BOOTCFG_H
#define BOOTCFG_H

#define APP_BASE         0x00004000      // Firmware-Anfang (Bootloader max. 12 KB, dahinter die Marke)
// Gueltigkeitsmarke: eigener 4-KB-Sektor, 16 Byte {META_MAGIC, Laenge, CRC-32, ~Laenge}. Wird vor jedem Update als
// Erstes geloescht und erst nach vollstaendiger CRC-Pruefung als Letztes geschrieben. Ohne Marke bleibt der Bootloader
// aktiv. META_MAGIC muss mit tools/slavemerge.py uebereinstimmen.
#define META_ADDR       0x00003000
#define META_MAGIC      0x4B4F5746
#define APP_END          0x0003C000      // Ende des Code-Flashs (240 KB), dahinter der Werks-Bootloader
#define BOOT_KEEP_MAGIC  0xB0            // in R8_GLOB_RESET_KEEP: nach dem Neustart im Bootloader bleiben
#define BOOT_VERSION     2

#endif
