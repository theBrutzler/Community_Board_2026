// Virtuelles Netzteil am Ausgangsport (SCHNITTSTELLEN 3): gibt die Angebote des echten Netzteils (Eingang) an den Slave
// weiter, schaltet Rp am Ausgang (Expander), leitet Anfragen des angesteckten Geraets nach oben und meldet PS_RDY zurueck.
#ifndef VPS_H
#define VPS_H
#include <stdint.h>
void    Vps_Poll10ms(void);     // aus dem 10-ms-Task (proto.c)
uint8_t Vps_Active(void);       // Quellenbetrieb am Ausgang freigegeben
#endif
