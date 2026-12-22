// Slave-Firmware (CH572D, Ausgangsport): I2C-Slave mit Registertabelle (SCHNITTSTELLEN 2.2), Ausgang (Lastschalter),
// Summer, Master-Watchdog, PD-Quelle (virtuelles Netzteil, src_pd.c).
#include "CH57x_common.h"
#include "board.h"
#include "regs.h"
#include "i2cs.h"
#include "src_pd.h"
#ifdef DEBUG_BRIDGE
#include "bridge.h"
#endif

// Stack-Messung fuer DEBUG 0x50..0x53: freien Bereich zwischen .bss und Stack mit Muster fuellen, spaeter zaehlen
#define STACK_PATTERN 0xA5A5A5A5u
extern uint32_t _end, _eusrstack;

static void stackPaint(void)
{
    uint32_t sp;
    __asm volatile("mv %0, sp" : "=r"(sp));
    for(volatile uint32_t *p = &_end; (uint32_t)p < sp - 64; p++) *p = STACK_PATTERN;
}

static void stackReport(void)
{
    volatile uint32_t *p = &_end;
    uint32_t sp;
    __asm volatile("mv %0, sp" : "=r"(sp));
    while((uint32_t)p < sp - 64 && *p == STACK_PATTERN) p++;
    uint16_t freeMin = (uint16_t)((uint32_t)p - (uint32_t)&_end);
    Regs_SetStack(freeMin, (uint16_t)((uint32_t)&_eusrstack - (uint32_t)&_end - freeMin));
}

int main(void)
{
    stackPaint();
    R16_PIN_ALTERNATE &= ~RB_PIN_DEBUG_EN;       // Debug-Pins (PA0/PA1) frei: PA0/PA1 sind USB
    HSECFG_Capacitance(HSECap_18p);              // TODO Hardware: Lastkapazitaet des 32-MHz-Quarzes pruefen
#ifdef DEBUG_BRIDGE
    SetSysClock(CLK_SOURCE_HSE_PLL_100MHz);      // Debug-Bruecke: Takt wie am Master, dort laeuft USB nachweislich
#else
    SetSysClock(CLK_SOURCE_HSE_PLL_60MHz);
#endif
    Regs_Init();                                 // Ausgang zuerst in den sicheren Zustand
    // Lebenszeichen (Diagnose): ein tiefer Piep ca. 150 ms, 1 kHz = "Firmware laeuft" (Bootloader: zwei hohe Pieps)
    for(uint16_t i = 0; i < 150; i++) { GPIOA_SetBits(PIN_BUZZER); mDelayuS(500); GPIOA_ResetBits(PIN_BUZZER); mDelayuS(500); }
#ifdef DEBUG_BRIDGE
    Bridge_Init();                               // USB-CDC an der Ausgangsbuchse
#endif
    I2cs_Init();
    Src_Init();                                  // PD-Quelle am Ausgangsport (wartet auf CMD SRC_ENABLE)
    uint16_t n = 0;
    for(;;) {
        mDelaymS(1);
        Regs_Tick1ms();
        Src_Poll();
#ifdef DEBUG_BRIDGE
        Bridge_Tick1ms();
#endif
        if(++n >= 200) { n = 0; stackReport(); }   // Stack-Stand 5x pro Sekunde
        if(Regs_BootRequested()) {               // CMD BOOTLOADER: nach Ende der I2C-Uebertragung neu starten
            PFIC_DisableIRQ(CMP_IRQn);               // PD-Empfang aus, Timer/DMA stoppen, Ausgang aus
            R8_TMR_CTRL_DMA = 0; R8_TMR_CTRL_MOD = RB_TMR_ALL_CLEAR;
            Regs_Output(0);
            mDelaymS(2);
            R8_GLOB_RESET_KEEP = BOOT_KEEP_MAGIC; // der I2C-Bootloader bleibt dann aktiv
            SYS_ResetExecute();
        }
    }
}
