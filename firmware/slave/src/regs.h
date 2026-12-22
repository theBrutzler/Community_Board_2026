// Registertabelle des Slaves (docs/SCHNITTSTELLEN.md Abschnitt 2.2), Ausgangssteuerung, Summer, Master-Watchdog.
#ifndef REGS_H
#define REGS_H
#include <stdint.h>

// Register
#define R_FW_VERSION  0x00
#define R_EVENT       0x01     // beim Lesen geloescht
#define R_STATE       0x02
#define R_CMD         0x03
#define R_I_MAX       0x04     // u16, 10 mA
#define R_V_MIN       0x06     // u16, mV
#define R_V_MAX       0x08     // u16, mV
#define R_PDO_COUNT   0x0A
#define R_OUT_STATUS  0x0C     // NEU (01.12.2026), SCHNITTSTELLEN 2.2
#define R_SRC_PDO     0x10     // 7 x u32
#define R_REQUEST_RDO 0x30     // u32 RDO, 0x34 REQ_V u16 mV, 0x36 REQ_I u16 10 mA (Src_ReadReg)
#define R_BUZZ_FREQ   0x40     // u16, Hz
#define R_BUZZ_DUR    0x42     // 10 ms, Schreiben startet den Ton
#define R_DEBUG       0x50
#define R_LOG_COUNT   0x70
#define R_LOG_DATA    0x71

// EVENT-Bits
#define EV_NEW_REQUEST  (1u << 0)
#define EV_ATTACH       (1u << 1)
#define EV_DETACH       (1u << 2)
#define EV_HARD_RESET   (1u << 3)
#define EV_CABLE_INFO   (1u << 4)
#define EV_LAB_CONFLICT (1u << 5)
#define EV_ERROR        (1u << 6)
#define EV_LOG          (1u << 7)

// STATE
#define ST_UNATTACHED   0
#define ST_ATTACH_WAIT  1
#define ST_SEND_CAPS    2
#define ST_WAIT_REQUEST 3
#define ST_TRANSITION   4
#define ST_READY        5
#define ST_LAB          6
#define ST_ERROR        8

// CMD
#define CMD_SEND_CAPS        1
#define CMD_TRANSITION_DONE  2
#define CMD_TRANSITION_FAIL  3
#define CMD_OUTPUT_OFF       4
#define CMD_LAB_ENTER        5
#define CMD_LAB_EXIT         6
#define CMD_LAB_OUTPUT_ON    7
#define CMD_ALERT_ACK        8
#define CMD_BOOTLOADER       9     // Neustart in den I2C-Bootloader (Update ueber den Master), Ausgang vorher aus
#define CMD_SRC_ENABLE       10    // Quellenbetrieb am Ausgangsport freigeben (Master hat Rp eingeschaltet, INA226 bereit)
#define CMD_SRC_DISABLE      11    // Quellenbetrieb beenden (Ausgang aus), z. B. fuer den Labormodus

// OUT_STATUS-Bits
#define OS_OUTPUT_ON      (1u << 0)   // Lastschalter an (LS_EN high)
#define OS_DISCH_ON       (1u << 1)   // Entladewiderstand an
#define OS_WD_TRIPPED     (1u << 2)   // Master-Watchdog hat den Ausgang abgeschaltet (bis ALERT_ACK)
#define OS_ALERT          (1u << 3)   // reserviert fuer Alarm-Rueckmeldung
#define OS_SRC_ENABLED    (1u << 5)   // Quellenbetrieb (PD-Quelle am Ausgang) freigegeben
#define OS_DISCH_MISSING  (1u << 4)   // Entladefunktion in dieser Hardware-Stufe nicht verfuegbar

#define WATCHDOG_MS 2000              // ohne I2C-Zugriff des Masters schaltet der Slave den Ausgang ab

void    Regs_Init(void);
void    Regs_SetStack(uint16_t freeMin, uint16_t used);   // fuer DEBUG 0x50..0x53
uint8_t Regs_Read(uint8_t reg);
void    Regs_Write(uint8_t reg, uint8_t val);
void    Regs_Touch(void);             // Master hat zugegriffen (Watchdog zuruecksetzen), aus dem I2C-Interrupt
void    Regs_Tick1ms(void);           // aus der Hauptschleife, jede Millisekunde
uint8_t Regs_BootRequested(void);     // CMD BOOTLOADER empfangen

// Zugriff fuer die Quellen-Policy (src_pd.c)
void    Regs_SetState(uint8_t s);
uint8_t Regs_State(void);
void    Regs_Event(uint8_t bits);     // EVENT-Bits setzen
void    Regs_Output(uint8_t on);      // Lastschalter; ein nur ohne ausgeloesten Watchdog. Rueckgabe wie OS_OUTPUT_ON danach
uint8_t Regs_OutputOn(void);
uint8_t Regs_PdoCount(void);
const uint8_t *Regs_RawPdos(void);    // 7 x u32 little-endian, wie vom Master geschrieben
uint16_t Regs_IMax(void);             // 10 mA
uint16_t Regs_VMin(void);             // mV
uint16_t Regs_VMax(void);             // mV

#endif
