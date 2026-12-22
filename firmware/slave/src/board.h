// Board-Festlegungen Slave (siehe docs/SCHNITTSTELLEN.md Abschnitte 1.1, 1.7, 2.1, 2.2)
#ifndef BOARD_H
#define BOARD_H

#define I2C_OWN_ADDR_7BIT   0x30            // Slave-Adresse (SCHNITTSTELLEN 2.1)
#define I2C_OWN_ADDR_REG    (I2C_OWN_ADDR_7BIT << 1)   // der WCH-Treiber erwartet die 8-Bit-Form
#define I2C_SPEED_HZ        400000

// Leistungspfad (SCHNITTSTELLEN 1.1, 1.7)
#define PIN_LS_EN           GPIO_Pin_2      // PA2: Lastschalter, high = an (R75 -> Q72 -> Gate), Startzustand low = aus
#define PIN_DISCH_EN        GPIO_Pin_8      // PA8: Entladewiderstand. NICHT als Ausgang treiben (siehe unten)
#define PIN_BUZZER          GPIO_Pin_9      // PA9: Summer (PWM)

// Entladung: In der ersten Bestellung sitzt an Q73 statt eines 2N7002 ein MMBT3904 (NPN) ohne Basiswiderstand
// (hardware/CLAUDE.md, Bestueckfehler 26.11.2026). Einen Push-Pull-High-Ausgang direkt auf die Basis zu legen, ueberlastet
// den Pin. Deshalb bleibt DISCH_EN vorerst Eingang (aus) und die Funktion meldet "nicht verfuegbar".
// Ausserdem ist PA8 beim Flashen mit WCHISPStudio moeglicherweise als Reset-Pin konfiguriert (RST-Haekchen in der Download
// Config). Ein Ausgang low waere dann ein Reset. Siehe firmware/CLAUDE.md.
#define DISCH_AVAILABLE     0

#define FW_VERSION          0x05            // 0x04: PD-Quelle (virtuelles Netzteil), 0x03: DEBUG mit Stack-Werten

// I2C-Bootloader (slave/boot/): liegt ab 0x0000, die Firmware ab APP_BASE (eigenes Linkerskript Link_app.ld)
#include "bootcfg.h"                        // APP_BASE, BOOT_KEEP_MAGIC, Gueltigkeitsmarke

#endif
