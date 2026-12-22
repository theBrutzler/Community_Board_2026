// Debug-Bruecke (nur Build "make -C slave dbg"): Bytes, die der Master per I2C in das Register BRIDGE_REG schreibt,
// gehen unveraendert ueber USB-CDC an der Ausgangsbuchse zum PC. Nur zur Fehlersuche, nicht Teil des Vertrags.
#ifndef BRIDGE_H
#define BRIDGE_H
#include <stdint.h>

#define BRIDGE_REG 0xF0            // FIFO: der Registerzeiger bleibt hier stehen

void Bridge_Init(void);
void Bridge_Put(uint8_t b);        // aus dem I2C-Interrupt
void Bridge_Tick1ms(void);         // Hauptschleife: Puffer an USB weitergeben

#endif
