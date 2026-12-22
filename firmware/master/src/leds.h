// Die vier LEDs am XL9535 (SCHNITTSTELLEN 1.6, weiss, high-aktiv). Keine blinkt, jede zeigt einen Zustand:
//   STATUS (P0_7)  Board betriebsbereit: INA226-Schutz scharf, Slave antwortet mit Firmware, kein Slave-Watchdog
//   OUT    (P1_5)  Ausgang ist durchgeschaltet (laut Slave)
//   LAB    (P1_6)  Labormodus aktiv
//   CL     (P1_7)  eingestellter Strom erreicht (nur Anzeige, die Hardware begrenzt noch nicht)
// Ausnahme: Bei einem Absturz (HardFault, stage.c) leuchten alle vier dauerhaft.
#ifndef LEDS_H
#define LEDS_H
void Leds_Init(void);      // startet auch den I2C-Bus und den TMOS-Task
void Leds_Off(void);       // alle aus, vor einem gewollten Neustart (Bootloader, Tamaguino)
#endif
