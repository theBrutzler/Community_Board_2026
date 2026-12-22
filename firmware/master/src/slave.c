#include "CONFIG.h"
#include "i2c_bus.h"
#include "frame.h"
#include "slave.h"

#define R_FW      0x00
#define R_EVENT   0x01
#define R_CMD     0x03
#define R_OUT     0x0C
#define R_DEBUG   0x50            // 16 Byte (SCHNITTSTELLEN 2.2)
#define R_BUZZ_F  0x40            // u16, danach R_BUZZ_D
#define R_BUZZ_D  0x42

static uint8_t  present, fails, state, outStatus, fwVersion;
static uint16_t tick;
static uint8_t  wdLogged, suspended, evAcc, hrBits;
uint16_t slave_bad_reads;
#define badReads slave_bad_reads
uint8_t Slave_FwVersion(void) { return fwVersion; }
uint8_t Slave_TakeEvents(void) { uint8_t e = evAcc; evAcc = 0; return e; }
static uint8_t  dbg[16];                 // zuletzt gelesene DEBUG-Register, fuer den DEBUG-Rahmen an die App

void Slave_Debug(uint8_t *out) { for(uint8_t i = 0; i < 16; i++) out[i] = Slave_Ready() ? dbg[i] : 0; }

void Slave_Suspend(uint8_t on) { suspended = on; present = 0; outStatus = 0; state = 0; tick = 99; }

uint8_t Slave_Present(void)    { return present; }
uint8_t Slave_Ready(void)      { return present && !(fwVersion & 0x80); }
uint8_t Slave_State(void)      { return state; }
uint8_t Slave_OutputOn(void)   { return present && (outStatus & 1); }
uint8_t Slave_SrcEnabled(void) { return present && (outStatus & 0x20); }
uint8_t Slave_Watchdog(void)   { return present && (outStatus & 4); }

int Slave_Cmd(uint8_t cmd)
{
    if(!present) return -1;
    uint8_t d[2] = {R_CMD, cmd};
    return I2cBus_Write(SLAVE_ADDR, d, 2);
}

void Slave_Beep(uint16_t hz, uint8_t dur10ms)
{
    if(!present) return;
    uint8_t d[4] = {R_BUZZ_F, (uint8_t)hz, (uint8_t)(hz >> 8), dur10ms};     // Frequenz u16, dann Dauer: Schreiben der Dauer startet den Ton
    I2cBus_Write(SLAVE_ADDR, d, 4);
}

// Mitschnitt der Quelle am Ausgang: ein Eintrag je Tick, in Stuecken (Interrupts sind beim Lesen gesperrt)
static void readPdLog(void)
{
    // Anzahl und Anfang des Eintrags in EINEM Lesevorgang ab 0x70: Der Slave holt beim Lesen von 0x71 den naechsten Eintrag,
    // und er liest immer ein Byte voraus. Ein getrenntes Lesen von 0x70 wuerde schon einen Eintrag verbrauchen.
    uint8_t cnt, e[36], f[11];
    if(I2cBus_ReadBytes(SLAVE_ADDR, 0x70, f, 11) != 0) return;
    cnt = f[0];
    if(cnt == 0 || f[5] == 0xFF) return;
    for(uint8_t i = 0; i < 10; i++) e[i] = f[1 + i];
    static const uint8_t off[3] = {10, 20, 30}, len[3] = {10, 10, 6};
    for(uint8_t i = 0; i < 3; i++)
        if(I2cBus_ReadBytes(SLAVE_ADDR, (uint8_t)(0x71 + off[i]), e + off[i], len[i]) != 0) return;
    uint32_t ms = e[0] | (e[1] << 8) | ((uint32_t)e[2] << 16) | ((uint32_t)e[3] << 24);
    uint16_t h = (uint16_t)(e[6] | (e[7] << 8));
    uint32_t o0 = e[8] | (e[9] << 8) | ((uint32_t)e[10] << 16) | ((uint32_t)e[11] << 24);
    LogLine *l = Ll_Begin();
    if(e[4] == 2) { Ll_Str(l, "OUT hinweis "); Ll_Hex16(l, h); Ll_Str(l, " wert "); Ll_Hex16(l, (uint16_t)o0); }
    else {
        Ll_Str(l, e[4] ? "OUT tx " : "OUT rx "); Ll_Str(l, "typ "); Ll_Dec(l, h & 0x1F); Ll_Str(l, " n "); Ll_Dec(l, e[5]);
        Ll_Str(l, " hdr "); Ll_Hex16(l, h);
        if(e[5]) { Ll_Str(l, " o0 "); Ll_Hex16(l, (uint16_t)(o0 >> 16)); Ll_Hex16(l, (uint16_t)o0); }
    }
    Ll_Str(l, " t "); Ll_Dec(l, (int32_t)(ms % 100000));
    Ll_Send(l);
    if(cnt > 1) evAcc |= 0;                                          // Rest folgt im naechsten Tick (EV_LOG wird dann erneut gesetzt)
}

void Slave_Poll10ms(void)
{
    if(suspended) return;
    tick++;
    if(!present) {
        if((tick % 100) != 0) return;                           // einmal pro Sekunde suchen
        uint8_t v;
        if(I2cBus_ReadBytes(SLAVE_ADDR, R_FW, &v, 1) == 0) {
            present = 1; fails = 0; fwVersion = v; wdLogged = 0;
            LogLine *l = Ll_Begin();
            if(v & 0x80) { Ll_Str(l, "Slave gefunden (0x30), aber im I2C-Bootloader (keine gueltige Firmware?), Version "); Ll_Hex8(l, v); }
            else { Ll_Str(l, "Slave gefunden (0x30), FW-Version "); Ll_Dec(l, v); }
            Ll_Send(l);
        }
        return;
    }
    uint8_t b[2];
    int rr = I2cBus_ReadBytes(SLAVE_ADDR, R_EVENT, b, 2);
    // Unsinnige Antwort (STATE > 9 oder EVENT-Bit 4 = CABLE_INFO, das es noch nicht gibt): verwerfen und einmal wiederholen.
    // EVENT ist dann im Slave schon geloescht, aber lieber ein Ereignis verlieren als ein erfundenes melden.
    if(rr == 0 && (b[1] > 9 || (b[0] & 0x10))) {
        badReads++;
        rr = I2cBus_ReadBytes(SLAVE_ADDR, R_EVENT, b, 2);
        if(rr == 0 && (b[1] > 9 || (b[0] & 0x10))) { badReads++; return; }
    }
    if(rr != 0) {          // EVENT (wird beim Lesen geloescht) und STATE
        if(++fails >= 5) {
            present = 0; outStatus = 0; state = 0;
            Log_Text("Slave antwortet nicht mehr");
        }
        return;
    }
    fails = 0;
    // Eine einzelne verfaelschte Antwort darf weder einen Zustandswechsel noch einen Hard Reset vortaeuschen:
    // Zustand erst uebernehmen, wenn er in zwei Abfragen (20 ms) gleich war; HARD_RESET/DETACH nur glauben, wenn der Slave
    // danach wirklich im Zustand 0 (UNATTACHED) steht (er geht dann 1 s lang dorthin, ein echtes Ereignis kann nicht fehlen).
    static uint8_t candState = 0xFF, hrWait;
    if(b[0] & 0x0C) { hrWait = 5; hrBits |= (uint8_t)(b[0] & 0x0C); }
    uint8_t seen = b[1];
    if(seen == state) candState = 0xFF;
    else if(seen == candState) {
        LogLine *l = Ll_Begin(); Ll_Str(l, "Slave-Zustand "); Ll_Dec(l, state); Ll_Str(l, " -> "); Ll_Dec(l, seen); Ll_Send(l);
        state = seen; candState = 0xFF;
    } else candState = seen;
    if(hrWait) {
        if(seen == 0) { evAcc |= hrBits; hrBits = 0; hrWait = 0; }
        else if(--hrWait == 0) { hrBits = 0; badReads++; Log_Text("Hard Reset/Abstecken ohne Zustand 0 verworfen (verfaelschte Antwort)"); }
    }
    evAcc |= (uint8_t)(b[0] & 0x23);                                // NEW_REQUEST, ATTACH, LAB_CONFLICT
    if(b[0] & 0x40) { LogLine *l = Ll_Begin(); Ll_Str(l, "Slave meldet Fehler, EVENT "); Ll_Hex8(l, b[0]); Ll_Send(l); }
    if(b[0] & 0x80) readPdLog();                                     // Mitschnitt des Ausgangsports (EV_LOG)
    // DEBUG einmal pro Sekunde in 4-Byte-Stuecken (das Lesen sperrt kurz die Interrupts, deshalb nicht 16 Byte am Stueck)
    uint16_t ph = tick % 100;
    if(ph >= 1 && ph <= 4) {
        uint8_t part[4], o = (uint8_t)((ph - 1) * 4);
        if(I2cBus_ReadBytes(SLAVE_ADDR, (uint8_t)(R_DEBUG + o), part, 4) == 0)
            for(uint8_t i = 0; i < 4; i++) dbg[o + i] = part[i];
    }
    if((tick % 10) == 0) {                                          // OUT_STATUS alle 100 ms
        uint8_t o;
        if(I2cBus_ReadBytes(SLAVE_ADDR, R_OUT, &o, 1) == 0) outStatus = o;
        if(Slave_Watchdog() && !wdLogged) { wdLogged = 1; Log_Text("Slave-Watchdog: Ausgang abgeschaltet (Master hat zu lange nicht abgefragt)"); }
        if(!Slave_Watchdog()) wdLogged = 0;
    }
}
