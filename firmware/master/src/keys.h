// Tasten am XL9535 (Port 1) im 20-ms-Takt abfragen, entprellen und auswerten.
// Heute: "Spannung minus" (U-) bestaetigt eine neue Bluetooth-Verbindung (SCHNITTSTELLEN 4.4).
// Spaeter: Laborbetrieb (Spannung/Strom hoch/runter, Ausgang) mit Auto-Repeat.
// Kein eigener TMOS-Task: Keys_Poll() wird aus dem 10-ms-Task von proto.c aufgerufen (Task-Anzahl ist begrenzt).
#ifndef KEYS_H
#define KEYS_H
#include <stdint.h>
void    Keys_Poll(void);        // alle 20 ms aufrufen
void    Keys_ResendState(void); // KEY-Rahmen erneut senden (auf GET_FULL_STATE)
uint8_t Keys_State(void);       // entprellter Zustand, Bit n gesetzt = Taste gedrueckt (Bits wie XL_KEY_*)
#endif
