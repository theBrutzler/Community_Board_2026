// I2C-Slave (Adresse 0x30) mit Registerzeiger: Schreiben [reg][daten...], Lesen nach Repeated START ab dem Zeiger.
// Ablauf der Ereignisse nach dem WCH-Beispiel EVT/EXAM/I2C (app_i2c.c), auf den Registerzugriff gekuerzt.
#include "CH57x_common.h"
#include "board.h"
#include "regs.h"
#include "i2cs.h"
#ifdef DEBUG_BRIDGE
#include "bridge.h"
#endif

static volatile uint8_t ptr;          // Registerzeiger
static volatile uint8_t gotPtr;       // Zeiger in dieser Schreibuebertragung schon empfangen?
volatile uint16_t i2cs_errors;        // Overrun-, Bus- und Arbitrierungsfehler (Diagnose)

void I2cs_Init(void)
{
    GPIOA_ModeCfg(GPIO_Pin_5 | GPIO_Pin_6, GPIO_ModeIN_PU);        // SCL/SDA
    R16_PIN_ALTERNATE_H |= RB_I2C_PIN;                             // 11 = SCL/PA5, SDA/PA6 (Datenblatt 7.3.2)
    I2C_Init(I2C_Mode_I2C, I2C_SPEED_HZ, I2C_DutyCycle_16_9, I2C_Ack_Enable, I2C_AckAddr_7bit, I2C_OWN_ADDR_REG);
    I2C_ITConfig(I2C_IT_BUF, ENABLE);
    I2C_ITConfig(I2C_IT_EVT, ENABLE);
    I2C_ITConfig(I2C_IT_ERR, ENABLE);
    PFIC_EnableIRQ(I2C_IRQn);
}

// Gleicher Ablauf wie im I2C-Bootloader (boot/boot.c): aus dem RAM, Register direkt, liegendes Empfangsbyte vor ADDR
// abholen, Richtung nur ueber TRA, Overrun/Busfehler zaehlen und loeschen.
__INTERRUPT __HIGH_CODE
void I2C_IRQHandler(void)
{
    uint16_t s1 = R16_I2C_STAR1;
    uint16_t s2 = R16_I2C_STAR2;                                   // STAR1 + STAR2 lesen loescht ADDR
    uint8_t  tra = (s2 & RB_I2C_TRA) != 0;

    if(s1 & RB_I2C_RxNE) {                                         // Master schreibt: Byte abholen
        uint8_t b = (uint8_t)R16_I2C_DATAR;
        if(!gotPtr) { ptr = b; gotPtr = 1; }
#ifdef DEBUG_BRIDGE
        else if(ptr == BRIDGE_REG) { Bridge_Put(b); }              // FIFO zum PC, Zeiger bleibt stehen
#endif
        else        { Regs_Write(ptr++, b); }
    }
    if(s1 & RB_I2C_ADDR) {                                         // eigene Adresse erkannt
        Regs_Touch();                                              // Master lebt (Watchdog)
        if(!tra) gotPtr = 0;                                       // Schreiben: naechstes Byte ist der Registerzeiger
    }
    if(tra) {                                                      // Slave sendet (Master liest)
        if(s1 & RB_I2C_AF) R16_I2C_STAR1 = (uint16_t)~RB_I2C_AF;   // Master hat NACK gesendet: Ende
        else if(s1 & (RB_I2C_BTF | RB_I2C_TxE)) R16_I2C_DATAR = Regs_Read(ptr++);
    } else {
        if(s1 & RB_I2C_STOPF) R16_I2C_CTRL1 |= RB_I2C_PE;          // STOPF loeschen
        if(s1 & RB_I2C_AF) R16_I2C_STAR1 = (uint16_t)~RB_I2C_AF;
    }
    R16_I2C_CTRL1 |= RB_I2C_ACK;
    if(s1 & (RB_I2C_OVR | RB_I2C_BERR | RB_I2C_ARLO)) {
        i2cs_errors++;
        if(s1 & RB_I2C_BERR) R16_I2C_CTRL1 |= RB_I2C_STOP;
        R16_I2C_STAR1 = (uint16_t)~(s1 & (RB_I2C_OVR | RB_I2C_BERR | RB_I2C_ARLO));
    }
}
