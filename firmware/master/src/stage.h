#ifndef STAGE_H
#define STAGE_H
#include <stdint.h>
// Diagnose ueber die Expander-LEDs, solange es kein USB-Log gibt:
//   Bit0 = LED OUT (P1_5), Bit1 = LED CL (P1_7), Bit2 = LED STATUS (P0_7), Bit3 = LED LAB (P1_6).
//   HardFault zeigt 15 (alle vier an) und haelt an (stage.c).
void Stage_Show(uint8_t n);
// Stack-Messung (Diagnose): Stack_Paint() am Anfang von main(), Stack_FreeMin() liefert, wie viele Bytes zwischen dem Ende von
// .bss und der tiefsten bisher benutzten Stackstelle nie beschrieben wurden (kleinster freier Abstand seit dem Start).
void     Stack_Paint(void);
uint32_t Stack_FreeMin(void);
#endif
