// XL9535-Expander (PCA9535-kompatibel) ueber i2c_bus.
#include "CONFIG.h"
#include "board.h"
#include "i2c_bus.h"
#include "xl9535.h"

static uint8_t out1_shadow = 0;   // Soll-Zustand Port-1-Ausgaenge
static uint8_t out0_shadow = 0, cfg0_shadow = 0xFF;   // Port 0: Ausgangswerte, Richtung (1 = Eingang)

void I2cMaster_Init(void)                        { I2cBus_Init(); }
int  Xl9535_Write(uint8_t reg, uint8_t val)      { return I2cBus_WriteReg(XL9535_ADDR, reg, val); }
int  Xl9535_Read(uint8_t reg, uint8_t *val)      { return I2cBus_ReadBytes(XL9535_ADDR, reg, val, 1); }

int Xl9535_Init(void)
{
    int r;
    out1_shadow = XL_LED_ACTIVE_HIGH ? 0x00 : XL_P1_LED_MASK;     // LEDs aus
    // Erst Ausgangswert setzen, dann Richtung: kein Glitch auf den LEDs
    if((r = Xl9535_Write(XL_REG_OUT1, out1_shadow))) return r;
    // Port 1: P1_0..P1_4 Eingang (Tasten), P1_5..P1_7 Ausgang (LEDs)
    if((r = Xl9535_Write(XL_REG_CFG1, (uint8_t)~XL_P1_LED_MASK))) return r;
    // Port 0 (VCONN, Rp, Buzzer, LED_STATUS) bleibt Eingang, Pull-Widerstaende bestimmen den Zustand
    return 0;
}

int Xl9535_Leds(uint8_t on_mask)
{
    on_mask &= XL_P1_LED_MASK;
    out1_shadow = XL_LED_ACTIVE_HIGH ? on_mask : (uint8_t)(XL_P1_LED_MASK & ~on_mask);
    return Xl9535_Write(XL_REG_OUT1, out1_shadow);
}

int Xl9535_LedSet(uint8_t mask, uint8_t on)
{
    mask &= XL_P1_LED_MASK;
    int set = ((on != 0) == (XL_LED_ACTIVE_HIGH != 0));   // Bits der Maske auf 1 setzen?
    if(set) out1_shadow |= mask; else out1_shadow &= (uint8_t)~mask;
    return Xl9535_Write(XL_REG_OUT1, out1_shadow);
}

// STATUS-LED an P0_7 (nur dieser Pin von Port 0 wird Ausgang). 0 = ok
int Xl9535_StatusLed(uint8_t on)
{
    return Xl9535_P0Set(XL_P0_LED_STATUS, ((on != 0) == (XL_LED_ACTIVE_HIGH != 0)));
}

// Pins von Port 0 in der Maske als Ausgang treiben (on = 1: high, sonst low). Andere Pins bleiben unveraendert. 0 = ok
int Xl9535_P0Set(uint8_t mask, uint8_t on)
{
    int r;
    if(on) out0_shadow |= mask; else out0_shadow &= (uint8_t)~mask;
    if((r = Xl9535_Write(XL_REG_OUT0, out0_shadow))) return r;
    cfg0_shadow &= (uint8_t)~mask;
    return Xl9535_Write(XL_REG_CFG0, cfg0_shadow);
}
