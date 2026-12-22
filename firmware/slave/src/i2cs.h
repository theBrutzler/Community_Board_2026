#ifndef I2CS_H
#define I2CS_H
#include <stdint.h>
void I2cs_Init(void);                 // I2C-Slave auf PA5/PA6, Adresse 0x30, Interrupt-gesteuert
extern volatile uint16_t i2cs_errors;
#endif
