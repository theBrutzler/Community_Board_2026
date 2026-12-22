#include <string.h>
#include "CONFIG.h"
#include "i2c_bus.h"
#include "frame.h"
#include "proto.h"
#include "lab.h"
#include "slave.h"
#include "slaveupd.h"

// Register des I2C-Bootloaders (slave/boot/boot.c)
#define R_FW      0x00
#define R_CMD     0x03            // Firmware: CMD BOOTLOADER = 9
#define R_BL_CMD  0x90
#define R_BL_STAT 0x91
#define R_BL_ADDR 0x92
#define R_BL_LEN  0x96
#define R_BL_DATA 0x9E
#define R_BL_COUNT 0x9F
#define R_BL_BUFRD 0xA0           // Datenpuffer zuruecklesen (Diagnose)
#define R_DIAG     0xE0           // Overrun, Busfehler, empfangene Bytes
#define BLS_BUSY  0x01

enum { OP_NONE, OP_BOOT, OP_WAIT };

static uint8_t  op, ackCh, ackSeq, active;
static uint16_t timeout;              // Ticks zu 10 ms
static uint8_t  waitWhat;             // fuer die Meldung

extern void Proto_SendAck(uint8_t ch, uint8_t seq, uint8_t result);

uint8_t SlaveUpd_IsCmd(uint8_t cmd) { return cmd >= C_SLAVE_BOOT && cmd <= C_SLAVE_RUN; }
uint8_t SlaveUpd_Active(void) { return active; }

static int wr(const uint8_t *d, uint8_t n)
{
    for(uint8_t i = 0; i < 3; i++) if(I2cBus_Write(SLAVE_ADDR, d, n) == 0) return 0;   // Slave kann kurz beschaeftigt sein
    return -1;
}

static uint16_t idle;                 // Ticks ohne Update-Befehl (Freigabe der normalen Slave-Abfrage)

static void done(uint8_t r)
{
    op = OP_NONE;
    idle = 0;
    Proto_SendAck(ackCh, ackSeq, r);
}

// Diagnose: Datenblock kam nicht vollstaendig an. Puffer zuruecklesen und die erste Abweichung melden.
static void logMismatch(const uint8_t *d, uint8_t len, uint8_t got)
{
    LogLine *l = Ll_Begin();
    Ll_Str(l, "Slave-Puffer "); Ll_Dec(l, got); Ll_Str(l, "/"); Ll_Dec(l, len);
    uint8_t b[16], k = 0, bad = 0xFF;
    for(uint8_t o = 0; o < len && bad == 0xFF; o += 16) {
        if(I2cBus_ReadBytes(SLAVE_ADDR, (uint8_t)(R_BL_BUFRD + o), b, 16)) { bad = 0xFE; break; }
        for(k = 0; k < 16 && o + k < len; k++) if(b[k] != d[o + k]) { bad = (uint8_t)(o + k); break; }
    }
    if(bad == 0xFE) Ll_Str(l, ", Puffer nicht lesbar");
    else if(bad != 0xFF) {
        Ll_Str(l, ", erstes falsches Byte "); Ll_Dec(l, bad);
        Ll_Str(l, " (soll "); Ll_Hex8(l, d[bad]); Ll_Str(l, " ist "); Ll_Hex8(l, b[bad & 15]); Ll_Str(l, ")");
    }
    uint8_t g[3];
    if(I2cBus_ReadBytes(SLAVE_ADDR, R_DIAG, g, 3) == 0) {
        Ll_Str(l, " | OVR "); Ll_Dec(l, g[0]); Ll_Str(l, " Fehler "); Ll_Dec(l, g[1]); Ll_Str(l, " Rx "); Ll_Dec(l, g[2]);
    }
    Ll_Send(l);
}

static void startWait(uint8_t what, uint16_t ticks) { op = OP_WAIT; waitWhat = what; timeout = ticks; }

void SlaveUpd_Cmd(uint8_t ch, uint8_t seq, uint8_t cmd, const uint8_t *p, uint8_t n)
{
    if(ch != CH_USB || op != OP_NONE) { Proto_SendAck(ch, seq, ACK_NOT_ALLOWED); return; }   // nur USB, ein Befehl zur Zeit
    ackCh = ch; ackSeq = seq;
    idle = 0;
    switch(cmd) {
        case C_SLAVE_BOOT: {
            if(Lab_Active()) Lab_Exit();                     // Ausgang aus, Labormodus verlassen
            active = 1;
            Slave_Suspend(1);
            uint8_t v;
            if(I2cBus_ReadBytes(SLAVE_ADDR, R_FW, &v, 1) == 0 && (v & 0x80)) { Log_Text("Slave-Update: Bootloader aktiv"); done(ACK_OK); return; }
            uint8_t d[2] = {R_CMD, 9};
            if(wr(d, 2) != 0) { Log_Text("Slave-Update: Slave antwortet nicht"); done(ACK_SLAVE_TIMEOUT); return; }
            op = OP_BOOT; timeout = 150;                     // 1,5 s auf den Bootloader warten
            return;
        }
        case C_SLAVE_ERASE: {
            if(!active || n != 8) { done(ACK_NOT_ALLOWED); return; }
            uint8_t d[9]; d[0] = R_BL_LEN; memcpy(&d[1], p, 8);          // LEN u32 + CRC u32
            uint8_t c[2] = {R_BL_CMD, 1};
            if(wr(d, 9) || wr(c, 2)) { done(ACK_SLAVE_TIMEOUT); return; }
            startWait(1, 1000);                              // Loeschen: bis 10 s
            return;
        }
        case C_SLAVE_WRITE: {
            if(!active || n < 8 || n > 68 || ((n - 4) & 3)) { done(ACK_NOT_ALLOWED); return; }
            uint8_t len = (uint8_t)(n - 4), got = 0;
            for(uint8_t t = 0; t < 3; t++) {                 // Block senden, Pufferstand pruefen, sonst neu (ADDR leert den Puffer)
                uint8_t a[5] = {R_BL_ADDR, p[0], p[1], p[2], p[3]};
                if(wr(a, 5)) { done(ACK_SLAVE_TIMEOUT); return; }
                if(I2cBus_WritePrefixed(SLAVE_ADDR, R_BL_DATA, p + 4, len)) continue;
                if(I2cBus_ReadBytes(SLAVE_ADDR, R_BL_COUNT, &got, 1)) continue;
                if(got == len) break;
                if(t == 0) logMismatch(p + 4, len, got);     // Diagnose nur einmal (TMOS-Ereignis kurz halten)
            }
            if(got != len) { Log_Text("Slave-Update: Datenblock kommt nicht vollstaendig an"); done(ACK_SLAVE_ERROR); return; }
            uint8_t c[2] = {R_BL_CMD, 2};
            if(wr(c, 2)) { done(ACK_SLAVE_TIMEOUT); return; }
            startWait(2, 100);
            return;
        }
        case C_SLAVE_FINISH: {
            uint8_t c[2] = {R_BL_CMD, 3};
            if(!active) { done(ACK_NOT_ALLOWED); return; }
            if(wr(c, 2)) { done(ACK_SLAVE_TIMEOUT); return; }
            startWait(3, 200);
            return;
        }
        case C_SLAVE_RUN: {
            uint8_t c[2] = {R_BL_CMD, 4};
            if(!active) { done(ACK_NOT_ALLOWED); return; }
            int e = wr(c, 2);
            active = 0;
            Slave_Suspend(0);                                // Abfrage neu, findet den Slave mit neuer Version
            Log_Text(e ? "Slave-Update: Start fehlgeschlagen" : "Slave-Update: Firmware gestartet");
            done(e ? ACK_SLAVE_TIMEOUT : ACK_OK);
            return;
        }
    }
    done(ACK_NOT_ALLOWED);
}

void SlaveUpd_Tick10ms(void)
{
    if(op == OP_NONE) {
        // Abgebrochenes Update (PC-Programm beendet, Fehler): nach 10 s ohne Befehl normale Slave-Abfrage wieder an.
        // Der Slave steht dann im I2C-Bootloader und wird als solcher gemeldet; slaveflash.py kann neu starten.
        if(active && ++idle >= 1000) { active = 0; Slave_Suspend(0); Log_Text("Slave-Update abgebrochen, Slave-Abfrage wieder an"); }
        return;
    }
    uint8_t v;
    if(op == OP_BOOT) {
        if(I2cBus_ReadBytes(SLAVE_ADDR, R_FW, &v, 1) == 0 && (v & 0x80)) { Log_Text("Slave-Update: Bootloader aktiv"); done(ACK_OK); return; }
        if(--timeout == 0) { Log_Text("Slave-Update: Bootloader meldet sich nicht"); done(ACK_SLAVE_TIMEOUT); }
        return;
    }
    // OP_WAIT: BL_STATUS abfragen. Waehrend der Slave das Flash beschreibt, sind seine Interrupts gesperrt und er
    // antwortet evtl. nicht: Fehler zaehlen dann als "noch beschaeftigt".
    if(I2cBus_ReadBytes(SLAVE_ADDR, R_BL_STAT, &v, 1) == 0 && v != BLS_BUSY) {
        if(v == 0) { done(ACK_OK); return; }
        LogLine *l = Ll_Begin();
        Ll_Str(l, waitWhat == 1 ? "Slave-Update: Loeschen" : waitWhat == 2 ? "Slave-Update: Schreiben" : "Slave-Update: Pruefen");
        Ll_Str(l, " fehlgeschlagen, Code "); Ll_Hex8(l, v);
        uint8_t r[14];                                       // Diagnose: BL_ADDR, BL_LEN, BL_CRC, -, BL_COUNT (0x92..0x9F)
        if(I2cBus_ReadBytes(SLAVE_ADDR, R_BL_ADDR, r, 14) == 0) {
            Ll_Str(l, " | Adresse "); Ll_Dec(l, r[0] | (r[1] << 8) | ((uint32_t)r[2] << 16) | ((uint32_t)r[3] << 24));
            Ll_Str(l, " Laenge "); Ll_Dec(l, r[4] | (r[5] << 8) | ((uint32_t)r[6] << 16));
            Ll_Str(l, " Puffer "); Ll_Dec(l, r[13]);
        } else Ll_Str(l, " | Register nicht lesbar");
        Ll_Send(l);
        done(ACK_SLAVE_ERROR);
        return;
    }
    if(--timeout == 0) { Log_Text("Slave-Update: Zeitueberschreitung"); done(ACK_SLAVE_TIMEOUT); }
}
