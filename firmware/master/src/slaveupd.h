// Update der Slave-Firmware ueber den Master: Der PC (tools/slaveflash.py) schickt CMD-Rahmen ueber USB-CDC,
// der Master reicht sie per I2C an den I2C-Bootloader des Slaves weiter (slave/boot/boot.c). Nur ueber USB.
#ifndef SLAVEUPD_H
#define SLAVEUPD_H
#include <stdint.h>

// CMD-Befehle (SCHNITTSTELLEN 4.3, Entwurf)
#define C_SLAVE_BOOT    0x0A     // Slave in den I2C-Bootloader schicken
#define C_SLAVE_ERASE   0x0B     // Laenge u32, CRC-32 u32
#define C_SLAVE_WRITE   0x0C     // Offset u32, Daten (4..64 Byte, Vielfaches von 4)
#define C_SLAVE_FINISH  0x0D     // CRC pruefen, Firmware gueltig machen
#define C_SLAVE_RUN     0x0E     // Firmware starten

// ACK-Ergebnisse zusaetzlich zu proto.h
#define ACK_SLAVE_TIMEOUT 4      // Slave antwortet nicht
#define ACK_SLAVE_ERROR   5      // Slave meldet Fehler (Code im LOG_TEXT)

uint8_t SlaveUpd_IsCmd(uint8_t cmd);
// Befehl annehmen. Das ACK kommt spaeter ueber den Rueckruf (aus SlaveUpd_Tick10ms).
void    SlaveUpd_Cmd(uint8_t ch, uint8_t seq, uint8_t cmd, const uint8_t *p, uint8_t n);
void    SlaveUpd_Tick10ms(void);
uint8_t SlaveUpd_Active(void);   // Update laeuft (normale Slave-Abfrage ruht)
#endif
