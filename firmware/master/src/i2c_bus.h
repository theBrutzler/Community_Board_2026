// I2C-Master auf PA5 (SCL) / PA6 (SDA), polling, blockierend mit Timeout. Adressen 7 Bit.
#ifndef I2C_BUS_H
#define I2C_BUS_H
#include <stdint.h>

void I2cBus_Init(void);
// Bus befreien (SDA festgehalten) und Peripherie neu starten; laeuft automatisch bei "Bus belegt"
void I2cBus_Recover(void);
// 1 = Geraet antwortet mit ACK, 0 = NACK oder Fehler
uint8_t I2cBus_Probe(uint8_t addr);
// 0 = ok, <0 = Fehler (Code siehe i2c_bus.c)
int I2cBus_WriteReg(uint8_t addr, uint8_t reg, uint8_t val);
int I2cBus_ReadReg(uint8_t addr, uint8_t reg, uint8_t *val);

// Rohbytes schreiben: START, Adresse+W, data[0..len-1], STOP (data[0] ist meist Register/Steuerbyte)
int I2cBus_Write(uint8_t addr, const uint8_t *data, uint16_t len);
// Rohbytes schreiben mit vorangestelltem Byte (z. B. SSD1306-Steuerbyte 0x40 + Seitendaten)
int I2cBus_WritePrefixed(uint8_t addr, uint8_t first, const uint8_t *data, uint16_t len);
// n Bytes ab Register lesen (Repeated START)
int I2cBus_ReadBytes(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t n);
// 16-Bit-Register, big-endian (INA226)
int I2cBus_WriteReg16(uint8_t addr, uint8_t reg, uint16_t val);
int I2cBus_ReadReg16(uint8_t addr, uint8_t reg, uint16_t *val);

extern volatile int8_t   i2c_last_error;   // letzter Fehlercode
extern volatile uint16_t i2c_error_count;
extern volatile uint16_t i2c_recover_count;
extern volatile uint8_t  i2c_pins_boot, i2c_pins_after;   // Pegel SCL (Bit 0) / SDA (Bit 1) beim Start vor/nach der Busbefreiung   // wie oft der Bus befreit werden musste

#endif
