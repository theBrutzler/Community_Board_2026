#include "CH57x_common.h"
#include "board.h"
#include "regs.h"
#include "pd_phy.h"
#include "src_pd.h"

#define MS(x)  ((uint32_t)(x) * (FREQ_SYS / 1000u))
#define NOW()  (SysTick->CNTL)

// Nachrichtentypen
#define C_GOODCRC   1
#define C_ACCEPT    3
#define C_REJECT    4
#define C_PING      5
#define C_PS_RDY    6
#define C_GET_SRC_CAP 7
#define C_DR_SWAP   9
#define C_PR_SWAP   10
#define C_VCONN_SWAP 11
#define C_SOFT_RESET 13
#define C_NOT_SUPPORTED 16
#define D_SRC_CAP   1
#define D_REQUEST   2
#define D_VDM       15

// Merker der Befehle (aus dem I2C-Interrupt gesetzt, in der Hauptschleife abgearbeitet)
#define F_ENABLE   (1u << 0)
#define F_DISABLE  (1u << 1)
#define F_CAPS     (1u << 2)
#define F_DONE     (1u << 3)
#define F_FAIL     (1u << 4)
static volatile uint8_t flags, hrRx;

static uint8_t enabled;
static uint8_t cc;                                   // angesteckte CC-Leitung (1/2), 0 = keine
static uint8_t candidate, deb, det;
static volatile uint8_t psm;                         // ST_* aus regs.h
static uint8_t holdPolls;
static uint32_t tPoll, tState;
static uint8_t capsTry;
static uint32_t caps[7];
static uint8_t nCaps;
static volatile uint8_t sinkRev = 2;                 // PD-Revision des Geraets (1 = 2.0, 2 = 3.x)
static volatile uint8_t reqBytes[8];                 // REQUEST_RDO u32, REQ_V u16, REQ_I u16
static volatile uint8_t reqPps;
static volatile uint32_t tReq;

// ---- Mitschnitt ----
#define LOG_N 8
typedef struct { uint32_t ms; uint8_t dir, nobj; uint16_t hdr; uint32_t obj[7]; } LogEnt;   // dir: 0 rx, 1 tx, 2 Hinweis (hdr = Code, obj[0] = Wert)
static LogEnt logRing[LOG_N], logCur;
static volatile uint8_t logHead, logTail;

static void logPut(uint8_t dir, uint16_t h, const uint32_t *obj, uint8_t n, uint32_t arg)
{
    uint8_t nx = (uint8_t)((logHead + 1) % LOG_N);
    if(nx == logTail) return;                                    // voll: verwerfen
    LogEnt *e = &logRing[logHead];
    e->ms = NOW() / (FREQ_SYS / 1000u); e->dir = dir; e->hdr = h; e->nobj = n;
    for(uint8_t i = 0; i < 7; i++) e->obj[i] = (obj && i < n) ? obj[i] : 0;
    if(dir == 2) e->obj[0] = arg;
    logHead = nx;
    Regs_Event(EV_LOG);
}
static void note(uint16_t code, uint32_t arg) { logPut(2, code, 0, 0, arg); }

uint8_t Src_LogReg(uint8_t reg)
{
    if(reg == 0x70) return (uint8_t)((logHead + LOG_N - logTail) % LOG_N);
    if(reg == 0x71) {                                            // erstes Byte: Eintrag abholen
        if(logHead != logTail) { logCur = logRing[logTail]; logTail = (uint8_t)((logTail + 1) % LOG_N); }
        else { logCur.dir = 0xFF; logCur.nobj = 0; }
    }
    uint8_t o = (uint8_t)(reg - 0x71);
    const uint8_t *b = (const uint8_t *)&logCur;
    // Layout im Speicher: ms(4) dir(1) nobj(1) hdr(2) obj(28) = 36 Byte, wie im Vertrag
    return b[o];
}

static uint16_t hdr(uint8_t type, uint8_t nobj)
{
    return (uint16_t)(type | ((uint16_t)sinkRev << 6) | (1u << 8) | (1u << 5) | ((uint16_t)nobj << 12));   // Quelle, DFP
}

uint8_t Src_ReadReg(uint8_t reg) { return reqBytes[reg - R_REQUEST_RDO]; }

void Src_Cmd(uint8_t cmd)
{
    switch(cmd) {
        case CMD_SRC_ENABLE:      flags |= F_ENABLE; break;
        case CMD_SRC_DISABLE:     flags |= F_DISABLE; break;
        case CMD_SEND_CAPS:       flags |= F_CAPS; break;
        case CMD_TRANSITION_DONE: flags |= F_DONE; break;
        case CMD_TRANSITION_FAIL: flags |= F_FAIL; break;
    }
}

// ---- Angebote: Teilmenge der Netzteil-Angebote, begrenzt auf V_MIN/V_MAX/I_MAX ----
static void buildCaps(void)
{
    const uint8_t *raw = Regs_RawPdos();
    uint16_t vmin = Regs_VMin(), vmax = Regs_VMax(), imax = Regs_IMax();
    uint8_t n = Regs_PdoCount();
    if(n > 7) n = 7;
    nCaps = 0;
    for(uint8_t i = 0; i < n; i++) {
        uint32_t p = raw[4 * i] | ((uint32_t)raw[4 * i + 1] << 8) | ((uint32_t)raw[4 * i + 2] << 16) | ((uint32_t)raw[4 * i + 3] << 24);
        uint8_t type = (uint8_t)(p >> 30);
        if(type == 0) {                                              // Fest
            uint16_t v = (uint16_t)(((p >> 10) & 0x3FF) * 50u), cur = (uint16_t)(p & 0x3FF);
            if(v < vmin || v > vmax) continue;
            if(cur > imax) cur = imax;
            uint32_t q = ((uint32_t)(v / 50) << 10) | cur;
            if(nCaps == 0) {
                if(v != 5000) continue;                              // das erste Angebot ist immer 5 V
                q |= (p & (1u << 27));                               // unbegrenzte Leistung wie oben, sonst keine Rollen/Tausch
            }
            caps[nCaps++] = q;
        } else if(type == 3 && ((p >> 28) & 3) == 0 && nCaps) {      // PPS
            uint16_t hi = (uint16_t)((p >> 17) & 0xFF), lo = (uint16_t)((p >> 8) & 0xFF), cur = (uint16_t)(p & 0x7F);
            if(hi > vmax / 100) hi = (uint16_t)(vmax / 100);
            if(lo < (vmin + 99) / 100) lo = (uint16_t)((vmin + 99) / 100);
            if(lo > hi) continue;
            if(cur > imax / 5) cur = (uint16_t)(imax / 5);           // 10 mA -> 50 mA
            caps[nCaps++] = 0xC0000000u | ((uint32_t)hi << 17) | ((uint32_t)lo << 8) | cur;
        }
    }
}

// ---- Senden aus der Hauptschleife (Komparator-Interrupt dabei gesperrt) ----
static int sendLocked(uint16_t h, const uint32_t *o)
{
    PFIC_DisableIRQ(CMP_IRQn);
    int r = PdPhy_Send(h, o);
    PFIC_EnableIRQ(CMP_IRQn);
    return r;
}

// ---- Nachrichten vom Geraet (Komparator-Interrupt) ----
static void ctrl(uint8_t type) { PdPhy_Send(hdr(type, 0), 0); }

static uint8_t validate(uint32_t rdo, uint16_t *mv, uint16_t *ma10)
{
    uint8_t pos = (uint8_t)((rdo >> 28) & 7);
    if(pos < 1 || pos > nCaps) return 0;
    uint32_t p = caps[pos - 1];
    if((p >> 30) == 0) {
        uint16_t op = (uint16_t)((rdo >> 10) & 0x3FF);               // 10 mA
        if(op > (p & 0x3FF)) return 0;
        *mv = (uint16_t)(((p >> 10) & 0x3FF) * 50u); *ma10 = op; reqPps = 0;
        return 1;
    }
    uint16_t v = (uint16_t)(((rdo >> 9) & 0xFFF) * 20u), op = (uint16_t)((rdo & 0x7F) * 5u);   // 20 mV, 50 mA -> 10 mA
    if(v < ((p >> 8) & 0xFF) * 100u || v > ((p >> 17) & 0xFF) * 100u) return 0;
    if(op > (p & 0x7F) * 5u) return 0;
    *mv = v; *ma10 = op; reqPps = 1;
    return 1;
}

static uint8_t hrTries;                                // Hard Resets wegen unbeantworteter Angebote (bis zum Request oder Abstecken)

static void onRx(uint16_t h, const uint32_t *obj)
{
    uint8_t type = PD_HDR_TYPE(h), n = PD_HDR_NOBJ(h);
    if(PD_HDR_REV(h) >= 1) sinkRev = (PD_HDR_REV(h) >= 2) ? 2 : 1;
    if(PD_HDR_EXT(h)) { ctrl(sinkRev >= 2 ? C_NOT_SUPPORTED : C_REJECT); return; }
    if(n) {
        if(type == D_REQUEST && n == 1 && psm >= ST_SEND_CAPS) {
            uint16_t mv, ma;
            if(validate(obj[0], &mv, &ma)) {
                ctrl(C_ACCEPT);
                hrTries = 0;
                reqBytes[0] = (uint8_t)obj[0]; reqBytes[1] = (uint8_t)(obj[0] >> 8);
                reqBytes[2] = (uint8_t)(obj[0] >> 16); reqBytes[3] = (uint8_t)(obj[0] >> 24);
                reqBytes[4] = (uint8_t)mv; reqBytes[5] = (uint8_t)(mv >> 8);
                reqBytes[6] = (uint8_t)ma; reqBytes[7] = (uint8_t)(ma >> 8);
                tReq = NOW();
                psm = ST_TRANSITION; tState = NOW();
                Regs_SetState(ST_TRANSITION);
                Regs_Event(EV_NEW_REQUEST);
            } else ctrl(C_REJECT);
        } else if(type != D_VDM || sinkRev >= 2) ctrl(sinkRev >= 2 ? C_NOT_SUPPORTED : C_REJECT);
        return;
    }
    switch(type) {
        case C_GET_SRC_CAP:
            PdPhy_Send(hdr(D_SRC_CAP, nCaps), caps);
            break;
        case C_SOFT_RESET:
            ctrl(C_ACCEPT);
            psm = ST_SEND_CAPS; tState = 0; capsTry = 0;             // Angebote erneut senden (Hauptschleife)
            Regs_SetState(ST_SEND_CAPS);
            break;
        case C_DR_SWAP: case C_PR_SWAP: case C_VCONN_SWAP: ctrl(C_REJECT); break;
        case C_PING: case C_GOODCRC: case C_ACCEPT: case C_REJECT: break;
        default: ctrl(sinkRev >= 2 ? C_NOT_SUPPORTED : C_REJECT); break;
    }
}

static void onLog(uint8_t tx, uint8_t sop, uint16_t header, const uint32_t *obj)
{
    if(!tx && sop == PD_SOP_HRESET) { hrRx = 1; note(0x10, 0); }
    else if(sop == PD_SOP) logPut(tx, header, obj, PD_HDR_NOBJ(header), 0);
}

// ---- Zustandswechsel ----
static void toIdle(uint8_t hold)
{
    Regs_Output(0);
    PdPhy_Listen(0);
    cc = 0; deb = 0; det = 0; candidate = 0;
    holdPolls = hold;
    psm = ST_UNATTACHED;
    if(Regs_State() != ST_LAB) Regs_SetState(ST_UNATTACHED);
}

static void hardReset(uint8_t why)
{
    note(0x11, ((uint32_t)why << 8) | psm);                                  // Hard Reset gesendet in Zustand psm
    PdPhy_SendHardReset();
    Regs_Event(EV_HARD_RESET);
    toIdle(50);                                       // VBUS 1 s aus, das Geraet startet neu
}

uint8_t Src_Enabled(void) { return enabled; }

void Src_Init(void)
{
    // Der PD-Interrupt (Empfang, Dekodieren, Antworten) ist lang. Der I2C-Interrupt bekommt hoehere Prioritaet und darf ihn
    // unterbrechen (nur das Senden selbst sperrt I2C, PD_MASK_IRQ). Sonst liefert der Slave dem Master verschobene Bytes.
    PFIC_SetPriority(CMP_IRQn, 1);
    PFIC_SetPriority(I2C_IRQn, 0);
    PdPhy_Init(onRx, onLog);
    PdPhy_SetRole(1);
    PdPhy_Listen(0);
}

void Src_Poll(void)
{
    if(logHead != logTail) Regs_Event(EV_LOG);                   // Rest wartet noch
    PFIC_DisableIRQ(I2C_IRQn);
    uint8_t f = flags;
    flags = 0;
    PFIC_EnableIRQ(I2C_IRQn);
    if(f) {
        if(f & F_ENABLE)  { enabled = 1; if(psm != ST_UNATTACHED) toIdle(0); }
        if(f & F_DISABLE) { enabled = 0; if(cc || psm != ST_UNATTACHED) toIdle(0); }
        if(!enabled) return;
        if(f & F_CAPS)    { buildCaps(); if(psm >= ST_SEND_CAPS) { psm = ST_SEND_CAPS; tState = 0; capsTry = 0; Regs_SetState(ST_SEND_CAPS); } }
        if((f & F_DONE) && psm == ST_TRANSITION) {
            if(sendLocked(hdr(C_PS_RDY, 0), 0) == 0) { psm = ST_READY; Regs_SetState(ST_READY); }
            else hardReset(1);
        }
        if((f & F_FAIL) && psm == ST_TRANSITION) hardReset(2);        // Entscheidung Firmware: Hard Reset (SCHNITTSTELLEN 3)
    }
    if(!enabled) return;
    if(hrRx) { hrRx = 0; Regs_Event(EV_HARD_RESET); toIdle(50); return; }
    uint32_t now = NOW();
    if(now - tPoll < MS(20)) return;
    tPoll = now;
    if(PdPhy_Busy()) return;                          // mitten in einem Nachrichtenaustausch: nichts umschalten

    switch(psm) {
        case ST_UNATTACHED: {
            if(holdPolls) { holdPolls--; return; }
            uint8_t c1 = PdPhy_CcClass(1), c2 = PdPhy_CcClass(2);
            uint8_t cand = (c1 == 1 && c2 != 1) ? 1 : (c2 == 1 && c1 != 1) ? 2 : 0;      // genau eine Leitung mit Rd
            if(!cand) { deb = 0; return; }
            if(cand != candidate) { candidate = cand; deb = 0; }
            if(++deb < 8) return;                         // 160 ms entprellt (tCCDebounce 100 bis 200 ms)
            cc = cand;
            note(0x01, ((uint32_t)c1 << 8) | c2);          // angesteckt: Klassen CC1/CC2
            buildCaps();
            PdPhy_SetRole(1);
            PdPhy_Listen(cc);
            Regs_Output(1);                               // VBUS an (5 V: der Master haelt oben 5 V, solange kein Geraet fragt)
            psm = ST_ATTACH_WAIT; tState = now; det = 0;
            Regs_SetState(ST_ATTACH_WAIT);
            Regs_Event(EV_ATTACH);
            break;
        }
        default: break;
    }
    if(psm == ST_UNATTACHED) return;

    // Abstecken: die Leitung mit Rd wird offen
    if(PdPhy_CcClass(cc) == 2) {
        if(++det >= 3) { hrTries = 0; note(0x02, cc); Regs_Event(EV_DETACH); toIdle(30); return; }
    } else det = 0;

    switch(psm) {
        case ST_ATTACH_WAIT:
            if(now - tState >= MS(150)) { psm = ST_SEND_CAPS; tState = 0; capsTry = 0; Regs_SetState(ST_SEND_CAPS); }
            break;
        case ST_SEND_CAPS:
            if(tState && now - tState < MS(150)) break;   // tTypeCSendSourceCap 100 bis 200 ms
            tState = now;
            if(!nCaps) { psm = ST_READY; Regs_SetState(ST_READY); break; }        // keine Angebote: 5 V ohne PD
            if(sendLocked(hdr(D_SRC_CAP, nCaps), caps) == 0) { if(psm == ST_SEND_CAPS) { psm = ST_WAIT_REQUEST; Regs_SetState(ST_WAIT_REQUEST); } tState = now; }
            else if(++capsTry == 8 && hrTries < 3) {            // Geraet antwortet nicht: wie ein Abstecken behandeln (Hard Reset, VBUS aus). Das Handy tat es von selbst erst nach ca. 30 s
                hrTries++; capsTry = 0; hardReset(5);
            }
            else if(capsTry >= 50) { note(0x03, nCaps); psm = ST_READY; Regs_SetState(ST_READY); } // Geraet spricht kein PD: bleibt bei 5 V
            break;
        case ST_WAIT_REQUEST:
            if(now - tState >= MS(2000)) { psm = ST_SEND_CAPS; tState = 0; capsTry = 0; Regs_SetState(ST_SEND_CAPS); }
            break;
        case ST_TRANSITION:
            if(now - tState >= MS(1500)) hardReset(3);     // Master antwortet nicht
            break;
        case ST_READY:
            if(reqPps && now - tReq >= MS(14000)) hardReset(4);      // PPS ohne Keepalive (tPPSTimeout 10 bis 15 s)
            break;
        default: break;
    }
}
