// INA226 (TI-Datenblatt SBOS547): Register 16 Bit, big-endian.
#include "CONFIG.h"
#include "i2c_bus.h"
#include "ina226.h"

#define REG_CONFIG   0x00
#define REG_SHUNT    0x01   // 2,5 uV/LSB
#define REG_BUS      0x02   // 1,25 mV/LSB
#define REG_POWER    0x03   // 25 * Current_LSB
#define REG_CURRENT  0x04   // Current_LSB
#define REG_CAL      0x05
#define REG_MASK     0x06
#define REG_ALERT    0x07

// Mittelung 16, Wandlungszeit Bus/Shunt je 1,1 ms, Dauerbetrieb Shunt+Bus -> ca. 35 ms pro Wert
#define CONFIG_VAL   (0x4000 | (2u << 9) | (4u << 6) | (4u << 3) | 7u)
// CAL = 0,00512 / (Current_LSB * R_shunt) = 0,00512 / (0,0005 A * 0,005 Ohm) = 2048
#define CAL_VAL      2048
// Alarm nach SCHNITTSTELLEN 1.7: Shunt-Ueberspannung 30 mV (6 A) -> SOL = 30 mV / 2,5 uV = 12000
#define ALERT_LIMIT  12000
#define MASK_SOL     0x8000
#define MASK_AFF     0x0010  // Alert Function Flag
#define MASK_LEN     0x0001  // Latch
// Polaritaet bleibt Standard (APOL = 0, ALERT low-aktiv, open drain). TODO Hardware: Polaritaet bestaetigen.

int Ina226_Init(void)
{
    int r;
    if((r = I2cBus_WriteReg16(INA226_ADDR, REG_CONFIG, CONFIG_VAL))) return r;
    if((r = I2cBus_WriteReg16(INA226_ADDR, REG_CAL, CAL_VAL))) return r;
    if((r = I2cBus_WriteReg16(INA226_ADDR, REG_ALERT, ALERT_LIMIT))) return r;
    return I2cBus_WriteReg16(INA226_ADDR, REG_MASK, MASK_SOL | MASK_LEN);
}

static int read_raw(uint16_t *bus, uint16_t *cur, uint16_t *pwr)
{
    int r;
    if((r = I2cBus_ReadReg16(INA226_ADDR, REG_BUS, bus))) return r;
    if((r = I2cBus_ReadReg16(INA226_ADDR, REG_CURRENT, cur))) return r;
    return I2cBus_ReadReg16(INA226_ADDR, REG_POWER, pwr);
}

int Ina226_Read(InaMeas *m)
{
    uint16_t bus, cur, pwr;
    int r = read_raw(&bus, &cur, &pwr);
    if(r) r = read_raw(&bus, &cur, &pwr);                      // ein Fehlversuch (z. B. Interrupt im falschen Moment): einmal wiederholen
    if(r) return r;
    // Mask/Enable hier NICHT lesen: Lesen loescht den Latch-Alarm (Datenblatt), quittieren soll die Firmware bewusst.
    m->mv = (uint16_t)(((uint32_t)bus * 125) / 100);          // 1,25 mV/LSB
    m->ma = ((int32_t)(int16_t)cur) / 2;                      // 0,5 mA/LSB
    m->mw = ((uint32_t)pwr * 25) / 2;                         // 12,5 mW/LSB
    m->alert = 0;                                             // TODO: Alarm gezielt pruefen und quittieren
    return 0;
}
