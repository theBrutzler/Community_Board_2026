// Quellenbetrieb am Ausgangsport: virtuelles Netzteil (SCHNITTSTELLEN 3). Der Master schreibt die Angebote des echten
// Netzteils (SRC_PDO), schaltet Rp ein und gibt mit CMD SRC_ENABLE frei. Der Slave erkennt das angesteckte Geraet (Rd),
// schaltet VBUS durch, schickt Source_Capabilities (Teilmenge der Angebote) und beantwortet die Anfrage des Geraets
// mit Accept. Die Anfrage geht ueber EVENT.NEW_REQUEST und REQ_V/REQ_I an den Master, der oben verhandelt; erst nach
// CMD TRANSITION_DONE folgt PS_RDY.
#ifndef SRC_PD_H
#define SRC_PD_H
#include <stdint.h>

void    Src_Init(void);
uint8_t Src_Enabled(void);
void    Src_Poll(void);                 // Hauptschleife (jede Millisekunde), kann bis zu ca. 6 ms blockieren (PD-Senden)
void    Src_Cmd(uint8_t cmd);           // CMD-Register (aus dem I2C-Interrupt): setzt nur Merker
uint8_t Src_ReadReg(uint8_t reg);       // 0x30..0x37: REQUEST_RDO, REQ_V, REQ_I

// Mitschnitt (Register 0x70/0x71.., SCHNITTSTELLEN 2.2): 36-Byte-Eintraege, der Master liest sie und schickt sie an die App
uint8_t Src_LogReg(uint8_t reg);        // 0x70 Anzahl, 0x71..0x94 Eintrag (Lesen von 0x71 holt den naechsten)

#endif
