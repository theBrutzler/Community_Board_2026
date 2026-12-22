// Board-Festlegungen Master (siehe docs/SCHNITTSTELLEN.md, Abschnitte 1.1, 1.6, 2.1)
#ifndef BOARD_H
#define BOARD_H

// I2C-Bus: PA5 = SCL, PA6 = SDA (Remap RB_I2C_PIN = 11, Datenblatt 7.3.2)
#ifndef I2C_SPEED_HZ
#define I2C_SPEED_HZ     400000
#endif
#define I2C_OWN_ADDR     0x42          // eigene Adresse (Master, wird nicht benutzt)

// XL9535 (PCA9535-kompatibel), Adresse 7 Bit
#define XL9535_ADDR      0x20
// Register
#define XL_REG_IN0       0x00
#define XL_REG_IN1       0x01          // Eingangsport 1: Tasten P1_0..P1_4
#define XL_REG_OUT0      0x02
#define XL_REG_OUT1      0x03
#define XL_REG_CFG0      0x06          // 1 = Eingang, 0 = Ausgang
#define XL_REG_CFG1      0x07

// Tasten (Eingang, 10 kOhm Pull-up nach 3V3, Taster nach GND: gedrueckt = 0), SCHNITTSTELLEN 1.6
#define XL_KEY_U_UP      (1u << 0)
#define XL_KEY_U_DN      (1u << 1)     // "Spannung minus": bestaetigt eine neue Bluetooth-Verbindung
#define XL_KEY_I_UP      (1u << 2)
#define XL_KEY_I_DN      (1u << 3)
#define XL_KEY_OUT       (1u << 4)
// Port 1: P1_0..P1_4 Tasten (Eingang), P1_5 LED_OUT, P1_6 LED_LAB, P1_7 LED_CL
#define XL_P1_LED_OUT    (1u << 5)
#define XL_P1_LED_LAB    (1u << 6)
#define XL_P1_LED_CL     (1u << 7)
#define XL_P1_LED_MASK   (XL_P1_LED_OUT | XL_P1_LED_LAB | XL_P1_LED_CL)
#define XL_P0_LED_STATUS (1u << 7)

// LEDs aktiv high (SCHNITTSTELLEN 1.6, am Board bestaetigt)
#ifndef XL_LED_ACTIVE_HIGH
#define XL_LED_ACTIVE_HIGH 1
#endif

#endif
