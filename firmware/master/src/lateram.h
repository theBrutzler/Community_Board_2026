// RAM-Wiederverwendung (Link.ld, Overlay .initcode/.lateram):
// Die Startfunktionen (SetSysClock, HSECFG_Capacitance, HAL_TimeInit, RTC_InitTime) laufen aus dem RAM, werden aber nur
// beim Start gebraucht. main() kopiert sie vor dem ersten Aufruf ins RAM (LateRam_LoadInit) und loescht den Bereich nach
// HAL_Init() (LateRam_Clear). Danach liegen dort Puffer, die erst nach HAL_Init() benutzt werden (LATE_RAM).
// Regeln: LATE_RAM nur fuer Variablen, die vor dem Ende von HAL_Init() nie benutzt werden und mit 0 starten duerfen
// (keine Initialwerte!). Die Startfunktionen duerfen nach HAL_Init() nie wieder aufgerufen werden.
#ifndef LATERAM_H
#define LATERAM_H
#include <stdint.h>

// NOBITS-Abschnitt (wie MEM_BUF in main.c, "#" beendet die von GCC angehaengten Flags)
#ifndef LATE_RAM                 // der USB-Bootloader (boot/) setzt es auf normale Variablen
#define LATE_RAM __attribute__((aligned(4), section(".lateram,\"aw\",@nobits#")))
#endif

void LateRam_LoadInit(void);   // Startfunktionen aus dem Flash ins RAM kopieren (ganz am Anfang von main)
void LateRam_Clear(void);      // nach HAL_Init(): Bereich fuer die LATE_RAM-Puffer loeschen

#endif
