// Anbindung des Slave-Controllers (Ausgangsport) ueber I2C, Adresse 0x30, Registertabelle SCHNITTSTELLEN 2.2.
// Der Master fragt ihn alle 10 ms ab (das ist zugleich der Watchdog: ohne Zugriff schaltet der Slave nach 2 s den Ausgang ab).
#ifndef SLAVE_H
#define SLAVE_H
#include <stdint.h>

#define SLAVE_ADDR 0x30

// Befehle (Register 0x03)
#define SC_OUTPUT_OFF    4
#define SC_LAB_ENTER     5
#define SC_LAB_EXIT      6
#define SC_LAB_OUTPUT_ON 7
#define SC_ALERT_ACK     8
#define SC_TRANSITION_DONE 2
#define SC_TRANSITION_FAIL 3
#define SC_SEND_CAPS     1
#define SC_SRC_ENABLE    10
#define SC_SRC_DISABLE   11

void    Slave_Poll10ms(void);          // aus dem 10-ms-Task (proto.c)
uint8_t Slave_Present(void);           // antwortet der Slave?
uint8_t Slave_Ready(void);             // antwortet und laeuft mit Firmware (nicht im Bootloader)
uint8_t Slave_State(void);             // STATE-Register
uint8_t Slave_OutputOn(void);          // Lastschalter laut Slave an
uint8_t Slave_SrcEnabled(void);        // Slave meldet freigegebenen Quellenbetrieb (OUT_STATUS Bit 5)
uint8_t Slave_Watchdog(void);          // Slave hat den Ausgang wegen fehlender Abfrage abgeschaltet
int     Slave_Cmd(uint8_t cmd);        // Befehl senden, 0 = ok
void    Slave_Debug(uint8_t *out);     // 16 Byte DEBUG des Slaves (0, wenn nicht bereit)
void    Slave_Beep(uint16_t hz, uint8_t dur10ms);   // Summer am Slave
uint8_t Slave_FwVersion(void);          // FW_VERSION-Register
uint8_t Slave_TakeEvents(void);        // seit dem letzten Aufruf gemeldete EVENT-Bits (werden im Slave beim Lesen geloescht)
void    Slave_Suspend(uint8_t on);     // Abfrage ruhen lassen (Slave-Update); beim Fortsetzen neu suchen
#endif
