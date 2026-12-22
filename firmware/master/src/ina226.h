// INA226 an I2C 0x40, Shunt 5 mOhm (SCHNITTSTELLEN 1.7), Current_LSB 0,5 mA.
#ifndef INA226_H
#define INA226_H
#include <stdint.h>

#define INA226_ADDR 0x40

typedef struct {
    uint16_t mv;     // Busspannung (VBUS_OUT-Seite) in mV
    int32_t  ma;     // Strom in mA (vorzeichenbehaftet)
    uint32_t mw;     // Leistung in mW
    uint8_t  alert;  // 1 = Alarm (Latch) steht an
} InaMeas;

int Ina226_Init(void);              // Konfiguration, Kalibrierung, Alarm. 0 = ok
int Ina226_Read(InaMeas *m);        // 0 = ok

#endif
