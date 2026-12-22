#include <string.h>
#include "CH57x_common.h"
#include "lateram.h"
#include "frame.h"
#include "pd_phy.h"
#include "pd_sink.h"

// Nachrichtentypen (USB-PD, Header Bit 4:0)
#define C_ACCEPT        3
#define C_REJECT        4
#define C_PING          5
#define C_PS_RDY        6
#define C_GET_SINK_CAP  8
#define C_DR_SWAP       9
#define C_PR_SWAP       10
#define C_VCONN_SWAP    11
#define C_WAIT          12
#define C_SOFT_RESET    13
#define C_NOT_SUPPORTED 16
#define D_SRC_CAP       1
#define D_REQUEST       2
#define D_SINK_CAP      4
#define D_VDM           15

#define SINK_CAP_5V1A   ((100u << 10) | 100u)    // Fest-PDO: 5 V (50-mV-Schritte), 1 A (10-mA-Schritte)

static uint8_t  rev = 2;                         // 1 = PD 2.0, 2 = PD 3.x (wird aus den Source_Capabilities uebernommen)
static uint32_t caps[PD_MAX_OBJ];
static uint8_t  nCaps;
static volatile uint8_t capsSeq;
static uint8_t  requested, accepted, contract;
// Gewuenschte Spannung/Strom (Labormodus setzt sie, sonst 5 V). wantMa 0 = so viel wie angeboten.
static volatile uint16_t wantMv = 5000, wantMa;
static uint16_t contractMv, contractMa, pendMv, pendMa, reqTimer, keepTimer, retryTimer;
static uint8_t  contractPps, pendPps, pendSilent;
static uint32_t contractRdo, pendRdo;
static volatile uint8_t evContract, evReset, evReject;

static uint8_t  ccNow, ccMiss, level, softTried;
static uint16_t sinceAttach, ticks;
static volatile uint32_t ms, msTick;             // Zeit seit Pd_Init, SysTick beim letzten Poll

// ---------- Mitschnitt ----------
// Eintraege im Ring: Laenge, Zeit u32, Richtung/SOP, Objektzahl, Header u16, Objekte
#define LOG_SIZE 256                             // Zweierpotenz
LATE_RAM static uint8_t logBuf[LOG_SIZE];
static volatile uint16_t logHead, logTail;       // fortlaufende Byte-Zaehler
static uint16_t cursor[3];                       // USB, BLE, Debug-Bruecke
static uint8_t chIndex(uint8_t ch) { return ch == CH_BLE ? 1 : ch == CH_USB ? 0 : 2; }

static void put(uint8_t b) { logBuf[logHead & (LOG_SIZE - 1)] = b; logHead++; }

static void onLog(uint8_t tx, uint8_t sop, uint16_t header, const uint32_t *obj)
{
    if(sop == PD_SOP_HRESET) { requested = accepted = contract = 0; evReset = 1; return; }
    uint8_t n = obj ? PD_HDR_NOBJ(header) : 0;
    uint8_t len = (uint8_t)(8 + 4 * n);
    while((uint16_t)(logHead - logTail) + 1 + len > LOG_SIZE)        // aelteste Eintraege verwerfen
        logTail = (uint16_t)(logTail + 1 + logBuf[logTail & (LOG_SIZE - 1)]);
    uint32_t t = ms + (SysTick->CNTL - msTick) / (FREQ_SYS / 1000u);
    put(len);
    for(uint8_t k = 0; k < 4; k++) put((uint8_t)(t >> (8 * k)));
    put((uint8_t)((tx ? 0x80 : 0) | sop));
    put(n);
    put((uint8_t)header);
    put((uint8_t)(header >> 8));
    for(uint8_t i = 0; i < n; i++)
        for(uint8_t k = 0; k < 4; k++) put((uint8_t)(obj[i] >> (8 * k)));
}

void Pd_LogRewind(uint8_t ch) { cursor[chIndex(ch)] = logTail; }
void Pd_LogSkip(uint8_t ch)   { cursor[chIndex(ch)] = logHead; }

void Pd_LogSend(uint8_t ch)
{
    uint8_t d[1 + 8 + 4 * PD_MAX_OBJ], len = 0;
    uint16_t *cur = &cursor[chIndex(ch)];
    PFIC_DisableIRQ(CMP_IRQn);
    uint16_t c = *cur;
    if((uint16_t)(logHead - c) > (uint16_t)(logHead - logTail)) c = logTail;   // ueberschrieben
    if(c != logHead) {
        len = logBuf[c & (LOG_SIZE - 1)];
        d[0] = 0;                                                     // Port 0 = Eingang
        for(uint8_t i = 0; i < len; i++) d[1 + i] = logBuf[(c + 1 + i) & (LOG_SIZE - 1)];
    }
    *cur = c;
    PFIC_EnableIRQ(CMP_IRQn);
    if(len && Frame_SendCh(ch, FT_PD_LOG, d, (uint8_t)(1 + len)) == 0) *cur = (uint16_t)(c + 1 + len);
}

// ---------- Senken-Ablauf (im Interrupt) ----------
static uint16_t header(uint8_t type, uint8_t nobj)
{
    return (uint16_t)(type | ((uint16_t)rev << 6) | ((uint16_t)nobj << 12));    // Senke, UFP
}

static int sendCtrl(uint8_t type) { return PdPhy_Send(header(type, 0), 0); }

static void notSupported(void) { sendCtrl(rev >= 2 ? C_NOT_SUPPORTED : C_REJECT); }

// Passendes Angebot zu mv/ma suchen: Fest mit genau dieser Spannung, sonst PPS mit mv im Bereich.
// Rueckgabe 0 = nichts passend. RDO, Spannung (mV) und Strom (mA) des Vertrags kommen zurueck.
static uint8_t pick(uint16_t mv, uint16_t ma, uint32_t *rdo, uint16_t *oMv, uint16_t *oMa, uint8_t *oPps)
{
    int8_t fix = -1, pps = -1;
    for(uint8_t i = 0; i < nCaps; i++) {
        uint32_t p = caps[i];
        uint8_t type = (uint8_t)(p >> 30);
        if(type == 0) {
            if(fix < 0 && ((p >> 10) & 0x3FF) * 50u == mv) fix = (int8_t)i;
        } else if(type == 3 && ((p >> 28) & 3) == 0) {                 // PPS
            uint16_t lo = (uint16_t)(((p >> 8) & 0xFF) * 100u), hi = (uint16_t)(((p >> 17) & 0xFF) * 100u);
            if(pps < 0 && mv >= lo && mv <= hi) pps = (int8_t)i;
        }
    }
    if(fix >= 0) {
        uint32_t cur = caps[fix] & 0x3FF;                              // 10-mA-Schritte
        if(cur > 300) cur = 300;                                       // hoechstens 3 A (Kabel unbekannt)
        *rdo = ((uint32_t)(fix + 1) << 28) | (1u << 24) | (cur << 10) | cur;
        *oMv = mv; *oMa = (uint16_t)(cur * 10); *oPps = 0;
        return 1;
    }
    if(pps >= 0) {
        uint16_t maxMa = (uint16_t)((caps[pps] & 0x7F) * 50u);
        uint16_t op = ma ? ma : maxMa;
        if(op > maxMa) op = maxMa;
        if(op < 50) op = 50;
        *rdo = ((uint32_t)(pps + 1) << 28) | (1u << 24) | ((uint32_t)(mv / 20) << 9) | (op / 50);
        *oMv = mv; *oMa = op; *oPps = 1;
        return 1;
    }
    return 0;
}

// Anfrage senden (im Interrupt oder bei gesperrtem Komparator-Interrupt). Nicht Angebotenes: 5 V.
static void doRequest(uint8_t silent)
{
    uint32_t rdo; uint16_t mv, ma; uint8_t pps;
    if(!pick(wantMv, wantMa, &rdo, &mv, &ma, &pps) && !pick(5000, 0, &rdo, &mv, &ma, &pps)) return;
    pendRdo = rdo; pendMv = mv; pendMa = ma; pendPps = pps; pendSilent = silent;
    requested = 1; accepted = 0; reqTimer = 100; keepTimer = 0;
    if(PdPhy_Send(header(D_REQUEST, 1), &rdo) != 0) PdPhy_ForgetRxId();    // Quelle wiederholt die Capabilities
}

static void onRx(uint16_t h, const uint32_t *obj)
{
    uint8_t type = PD_HDR_TYPE(h), n = PD_HDR_NOBJ(h);
    if(PD_HDR_EXT(h)) { if(rev >= 2) notSupported(); return; }
    if(n) {
        if(type == D_SRC_CAP) {
            rev = (PD_HDR_REV(h) >= 2) ? 2 : 1;
            if(n != nCaps || memcmp(caps, obj, 4u * n) != 0) capsSeq++;
            nCaps = n;
            for(uint8_t i = 0; i < n; i++) caps[i] = obj[i];
            doRequest(0);
        } else if(rev >= 2 || type != D_VDM) notSupported();
        return;
    }
    switch(type) {
        case C_ACCEPT:     if(requested) accepted = 1; break;
        case C_PS_RDY:
            if(accepted) {
                contract = 1; requested = accepted = 0;
                contractMv = pendMv; contractMa = pendMa; contractPps = pendPps; contractRdo = pendRdo;
                if(!pendSilent) evContract = 1;
            }
            break;
        case C_REJECT:
        case C_WAIT:
            if(requested) {
                requested = 0; evReject = type;
                if(contract) { wantMv = contractMv; wantMa = 0; }      // beim bestehenden Vertrag bleiben
            }
            break;
        case C_SOFT_RESET: requested = accepted = 0; sendCtrl(C_ACCEPT); break;
        case C_GET_SINK_CAP: { uint32_t pdo = SINK_CAP_5V1A; PdPhy_Send(header(D_SINK_CAP, 1), &pdo); break; }
        case C_DR_SWAP:
        case C_PR_SWAP:
        case C_VCONN_SWAP: sendCtrl(C_REJECT); break;
        case C_PING:
        case C_NOT_SUPPORTED:
        case 1:                                                      // GoodCRC
        case 2: break;                                               // GotoMin: wir ziehen ohnehin wenig
        default:           notSupported(); break;
    }
}

// ---------- Hauptschleife ----------
static void forget(void)
{
    requested = accepted = contract = 0;
    if(nCaps) { nCaps = 0; capsSeq++; }
    rev = 2; softTried = 0; sinceAttach = 0;
}

static void detect(void)
{
    uint8_t lvl;
    uint8_t cc = PdPhy_Detect(&lvl);
    if(!cc) {                                                        // erst nach 3 Fehlversuchen abgesteckt
        if(ccNow && ++ccMiss >= 3) {
            ccNow = 0; PdPhy_Listen(0); forget();
            Log_Text("PD: Netzteil abgesteckt");
        }
        return;
    }
    ccMiss = 0;
    level = lvl;
    if(cc == ccNow) return;
    ccNow = cc;
    forget();
    PdPhy_Listen(cc);
    LogLine *l = Ll_Begin();
    Ll_Str(l, "PD: Netzteil an CC"); Ll_Dec(l, cc);
    Ll_Str(l, lvl == 3 ? ", Rp 3 A" : lvl == 2 ? ", Rp 1,5 A" : ", Rp Standard");
    Ll_Send(l);
}

void Pd_Init(void)
{
    PdPhy_Init(onRx, onLog);
    msTick = SysTick->CNTL;
    detect();                                    // sofort zuhoeren, die Quelle sendet kurz nach dem Einschalten
}

static void messages(void)
{
    if(evContract) {
        evContract = 0;
        PdStats s; PdPhy_Stats(&s);
        LogLine *l = Ll_Begin();
        Ll_Str(l, contractPps ? "PD: Vertrag PPS " : "PD: Vertrag Fest "); Ll_Dec(l, contractMv);
        Ll_Str(l, " mV "); Ll_Dec(l, contractMa);
        Ll_Str(l, " mA, Intervalle kurz/lang "); Ll_Dec(l, s.shortAvg); Ll_Str(l, "/"); Ll_Dec(l, s.longAvg);
        Ll_Str(l, " Takte, Fehler "); Ll_Dec(l, s.rxBad);
        Ll_Send(l);
    }
    if(evReset)  { evReset = 0; Log_Text("PD: Hard Reset vom Netzteil"); }
    if(evReject) { evReject = 0; Log_Text("PD: Anfrage abgelehnt (Reject/Wait)"); }
}

void Pd_Poll10ms(void)
{
    ms += 10;
    msTick = SysTick->CNTL;
    messages();
    if(++ticks >= 50) {                          // alle 500 ms
        ticks = 0;
        if(!PdPhy_Busy()) detect();
    }
    // Nach 1,5 s noch keine Source_Capabilities (z. B. Neustart bei stehendem Vertrag): einmal Soft_Reset, darauf
    // schickt eine PD-Quelle ihre Capabilities erneut. Ein Netzteil ohne PD antwortet nicht.
    if(ccNow && !nCaps && !softTried && ++sinceAttach >= 150) {
        softTried = 1;
        PFIC_DisableIRQ(CMP_IRQn);
        sendCtrl(C_SOFT_RESET);
        PFIC_EnableIRQ(CMP_IRQn);
    }
    if(reqTimer && --reqTimer == 0) requested = accepted = 0;       // keine Antwort auf die Anfrage (1 s)
    // Wunsch geaendert, Vertrag noch nicht da oder PPS-Keepalive (spaetestens alle 10 s, hier 5 s). Immer nur eine
    // Anfrage zugleich: erst nach PS_RDY (oder Reject/Zeitablauf) die naechste.
    if(ccNow && nCaps && !requested && !accepted) {
        PFIC_DisableIRQ(CMP_IRQn);
        if(nCaps && !requested && !accepted) {
            uint32_t rdo; uint16_t m1, m2; uint8_t p;
            uint8_t ok = pick(wantMv, wantMa, &rdo, &m1, &m2, &p);
            if(contract) {
                if(ok && rdo != contractRdo) doRequest(0);
                else if(!ok && wantMv != contractMv) { wantMv = contractMv; wantMa = 0; }
                else if(contractPps && ++keepTimer >= 500) doRequest(1);
            } else if(++retryTimer >= 200) { retryTimer = 0; doRequest(0); }
        }
        PFIC_EnableIRQ(CMP_IRQn);
    }
}

void Pd_SetTarget(uint16_t mv, uint16_t ma) { wantMa = ma; wantMv = mv; }

uint8_t Pd_CapsKnown(void) { return nCaps != 0; }

uint8_t Pd_Offered(uint16_t mv)
{
    uint32_t rdo; uint16_t a, b; uint8_t c;
    PFIC_DisableIRQ(CMP_IRQn);
    uint8_t r = !nCaps || pick(mv, 0, &rdo, &a, &b, &c);
    PFIC_EnableIRQ(CMP_IRQn);
    return r;
}

// Naechste angebotene Spannung ueber (dir > 0) oder unter (dir < 0) cur, begrenzt auf lo..hi. 0 = keine.
// Fest: die Festspannungen; PPS: 100-mV-Schritte im Bereich, an den Grenzen weiter zur naechsten Festspannung.
uint16_t Pd_NextVoltage(uint16_t cur, int8_t dir, uint16_t lo, uint16_t hi)
{
    uint16_t best = 0;
    PFIC_DisableIRQ(CMP_IRQn);
    for(uint8_t i = 0; i < nCaps; i++) {
        uint32_t p = caps[i];
        uint16_t cand[3]; uint8_t n = 0;
        if((p >> 30) == 0) cand[n++] = (uint16_t)(((p >> 10) & 0x3FF) * 50u);
        else if((p >> 30) == 3 && ((p >> 28) & 3) == 0) {
            uint16_t pl = (uint16_t)(((p >> 8) & 0xFF) * 100u), ph = (uint16_t)(((p >> 17) & 0xFF) * 100u);
            uint16_t st = (uint16_t)(cur + dir * 100);
            if(st >= pl && st <= ph) cand[n++] = st;
            cand[n++] = pl; cand[n++] = ph;
        }
        for(uint8_t k = 0; k < n; k++) {
            uint16_t v = cand[k];
            if(v < lo || v > hi || (dir > 0 ? v <= cur : v >= cur)) continue;
            if(!best || (dir > 0 ? v < best : v > best)) best = v;
        }
    }
    PFIC_EnableIRQ(CMP_IRQn);
    return best;
}

uint8_t Pd_HasSource(void) { return ccNow != 0; }

uint8_t Pd_Contract(uint16_t *mv, uint16_t *ma)
{
    if(!contract) { *mv = 0; *ma = 0; return 0; }
    *mv = contractMv; *ma = contractMa;
    return 1;
}

uint8_t Pd_ContractPps(void) { return contract && contractPps; }

uint8_t Pd_SrcCaps(uint32_t *pdo)
{
    PFIC_DisableIRQ(CMP_IRQn);
    uint8_t n = nCaps;
    for(uint8_t i = 0; i < n; i++) pdo[i] = caps[i];
    PFIC_EnableIRQ(CMP_IRQn);
    return n;
}

uint8_t Pd_CapsSeq(void) { return capsSeq; }
uint16_t Pd_Retries(void) { PdStats s; PdPhy_Stats(&s); return s.txRetry; }
