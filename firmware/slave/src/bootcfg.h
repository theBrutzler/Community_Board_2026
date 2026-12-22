// Flash-Aufteilung und Marken des I2C-Bootloaders (auch von boot/startup_boot.S benutzt, deshalb nur #define).
#ifndef BOOTCFG_H
#define BOOTCFG_H

#define APP_BASE        0x00002000      // Slave-Firmware (Link_app.ld, Makefile)
#define BOOT_KEEP_MAGIC 0xB0            // in R8_GLOB_RESET_KEEP: nach dem Neustart im Bootloader bleiben
// Gueltigkeitsmarke hinter der Firmware (eigener 4-KB-Sektor, 16 Byte {META_MAGIC, Laenge, CRC-32, ~Laenge}). Wird vor
// jedem Update als Erstes geloescht und erst nach vollstaendiger CRC-Pruefung als Letztes geschrieben.
// META_MAGIC muss mit tools/slavemerge.py uebereinstimmen, META_ADDR mit dem Makefile.
#define META_ADDR       0x00012000      // Firmware also max. 64 KB
#define META_MAGIC      0x4B4F5746

#endif
