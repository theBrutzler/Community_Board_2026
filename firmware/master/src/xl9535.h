#ifndef XL9535_H
#define XL9535_H
#include <stdint.h>

// I2C starten (Weiterleitung an I2cBus_Init, fuer bestehende Aufrufer)
void I2cMaster_Init(void);
// 0 = ok, <0 = Fehler (Codes in i2c_bus.c)
int  Xl9535_Write(uint8_t reg, uint8_t val);
int  Xl9535_Read(uint8_t reg, uint8_t *val);
// Port 1: LEDs als Ausgang, alle aus. 0 = ok
int  Xl9535_Init(void);
// Alle drei LEDs an Port 1 auf einmal: Bits in on_mask an, die anderen aus. 0 = ok
int  Xl9535_Leds(uint8_t on_mask);
// LED(s) in Maske an/aus (Port 1). 0 = ok
int  Xl9535_LedSet(uint8_t mask, uint8_t on);
// STATUS-LED (P0_7) an/aus, setzt P0_7 als Ausgang. 0 = ok
int  Xl9535_StatusLed(uint8_t on);

// Pins von Port 0 (Maske) als Ausgang high/low treiben, Schattenregister bleibt konsistent. 0 = ok
int  Xl9535_P0Set(uint8_t mask, uint8_t on);

#endif
