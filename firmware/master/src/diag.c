// Diagnose-Image Master (ohne BLE, ohne TMOS): grenzt ein, ob Startcode, Takt, I2C oder Expander klemmen.
//
// Beobachtung am Board:
//  - TX_DATA-Testpunkt (PA4):
//      dauerhaft high  -> haengt im Takt-Setup (SetSysClock, HSE/PLL)
//      1 Hz Rechteck   -> Programm laeuft, I2C zum XL9535 ok
//      5 Hz Rechteck   -> Programm laeuft, XL9535 antwortet nicht (NACK/Timeout)
//      dauerhaft low   -> Programm laeuft gar nicht an (Startcode/Reset)
//  - Expander-LEDs OUT, LAB, CL (P1_5..7) und STATUS (P0_7): alle gemeinsam an/aus im 1-Hz-Takt.
// PA4 treibt nur den Eingang des 74LVC125; dessen OE sind im Ruhezustand inaktiv (SCHNITTSTELLEN 1.4).
#include "CONFIG.h"
#include "board.h"
#include "xl9535.h"

#define PIN_HB GPIO_Pin_4   // TX_DATA (Testpunkt)

static int expander_setup(void)
{
    int r;
    // Erst Ausgangswerte (aus), dann Richtung
    if((r = Xl9535_Write(XL_REG_OUT1, 0x00))) return r;
    if((r = Xl9535_Write(XL_REG_OUT0, 0x00))) return r;
    if((r = Xl9535_Write(XL_REG_CFG1, (uint8_t)~XL_P1_LED_MASK))) return r;   // P1_5..7 Ausgang
    if((r = Xl9535_Write(XL_REG_CFG0, (uint8_t)~XL_P0_LED_STATUS))) return r; // nur P0_7 Ausgang
    return 0;
}

int main(void)
{
    GPIOA_SetBits(PIN_HB);
    GPIOA_ModeCfg(PIN_HB, GPIO_ModeOut_PP_5mA);      // high = "vor dem Takt-Setup"

    HSECFG_Capacitance(HSECap_18p);
    SetSysClock(CLK_SOURCE_HSE_PLL_60MHz);

    I2cMaster_Init();
    uint8_t on = 0;
    int ok = 0;
    while(1) {
        if(!ok) ok = (expander_setup() == 0);
        if(ok) {
            on ^= 1;
            uint8_t v1 = on ? XL_P1_LED_MASK : 0;      // high-aktiv laut SCHNITTSTELLEN 1.6 (LED nach GND)
            uint8_t v0 = on ? XL_P0_LED_STATUS : 0;
            if(Xl9535_Write(XL_REG_OUT1, v1) || Xl9535_Write(XL_REG_OUT0, v0)) ok = 0;
        }
        if(ok) {
            GPIOA_InverseBits(PIN_HB);
            DelayMs(500);                               // 1 Hz
        } else {
            for(int i = 0; i < 5; i++) {                // 5 Hz waehrend 1 s
                GPIOA_InverseBits(PIN_HB);
                DelayMs(100);
            }
        }
    }
}
