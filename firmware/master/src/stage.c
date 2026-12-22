#include "CONFIG.h"
#include "board.h"
#include "xl9535.h"
#include "stage.h"

void Stage_Show(uint8_t n)
{
    Xl9535_LedSet(XL_P1_LED_OUT, n & 1);
    Xl9535_LedSet(XL_P1_LED_CL,  n & 2);
    Xl9535_StatusLed(n & 4);
    Xl9535_LedSet(XL_P1_LED_LAB, n & 8);
}

// Ersetzt den schwachen WCH-Handler (der macht einen Software-Reset): stehen bleiben und Stufe 15 (alle LEDs) zeigen.
__attribute__((interrupt("machine")))
void HardFault_Handler(void)
{
    I2cMaster_Init();
    Stage_Show(15);
    while(1);
}

// ---- Stack-Messung ----
#define STACK_PATTERN 0xA5A5A5A5u
extern uint32_t _end;                              // Ende von .bss (Linkerskript), darueber waechst der Stack nach unten

void Stack_Paint(void)
{
    uint32_t sp;
    __asm volatile("mv %0, sp" : "=r"(sp));
    for(volatile uint32_t *p = &_end; (uint32_t)p < sp - 64; p++) *p = STACK_PATTERN;
}

uint32_t Stack_FreeMin(void)
{
    volatile uint32_t *p = &_end;
    uint32_t sp;
    __asm volatile("mv %0, sp" : "=r"(sp));
    while((uint32_t)p < sp - 64 && *p == STACK_PATTERN) p++;
    return (uint32_t)p - (uint32_t)&_end;
}
