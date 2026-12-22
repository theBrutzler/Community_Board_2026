#include "CH57x_common.h"
#if __has_include("lateram.h")
#include "lateram.h"            // Master: Puffer in den nach dem Start freien RAM
#else
#define LATE_RAM __attribute__((aligned(4)))
#endif
#include "pd_phy.h"

// Pins (SCHNITTSTELLEN 1.1): CC1 = PA3 (CMP_P0), CC2 = PA7 (CMP_P1), TX_DATA = PA4, OE1/OE2 = PA10/PA11 (low = treiben)
#define PIN_CC1   GPIO_Pin_3
#define PIN_CC2   GPIO_Pin_7
#define PIN_TXD   GPIO_Pin_4
#define PIN_OE1   GPIO_Pin_10
#define PIN_OE2   GPIO_Pin_11

// Komparator (Datenblatt 14.2): Bit 3 = Plus-Eingang PA7 statt PA3, Bit 2 = Minus = interne Referenz (so auch
// CH57x_cmp.h cmp_sw_1/3; der Kommentar in CH572SFR.h ist vertauscht). Stufe n = (n+1) * 50 mV, hinter Teiler 1:2.
#define CMP_BASE(cc, lvl)  ((uint8_t)(((lvl) << 4) | ((cc) == 2 ? 0x0C : 0x04) | RB_CMP_CAP | RB_CMP_EN))
#define LVL_100   1
#define LVL_BMC   4        // 250 mV = 0,5 V an CC (SCHNITTSTELLEN 1.3)
#define LVL_350   6
#define LVL_600   11

#define TICKS_US     (FREQ_SYS / 1000000u)       // SysTick und TMR laufen mit dem Systemtakt
#define THR          (240u * TICKS_US / 100u)    // Grenze kurz/lang: 2,4 us
#define HALF_A       (TICKS_US * 5u / 3u)        // halbe Bitzeit 1,667 us (300 kbit/s)

#define RING_N   64                              // Flanken-Puffer: ca. 100 us Reserve, falls der Interrupt spaet kommt
LATE_RAM static volatile uint32_t ring[RING_N];
LATE_RAM static uint8_t txSym[PD_MAX_SYM];
static uint16_t rd;
static PdDec    dec;
static uint8_t  ccSel, rxRev = 1, lastTxId, roleBits;    // roleBits: Quelle = Power Role (Bit 8) + DFP (Bit 5)
static int8_t   lastRxId = -1;
static PdRxHandler  onRx;
static PdLogHandler onLog;
static PdStats  st;
static volatile uint32_t lastActivity;

#define NOW() (SysTick->CNTL)

#ifdef PD_DEBUG
PdDebug pdDbg;
static uint8_t capOn;
#endif

__HIGH_CODE static uint16_t dmaPos(void)
{
    uint16_t p = (uint16_t)((uint16_t)(R16_TMR_DMA_NOW - (uint16_t)(uint32_t)ring) >> 2);
    return (p < RING_N) ? p : 0;
}

// Bis eine Nachricht fertig ist oder die Leitung ruht. firstWait: wie lange auf die erste Flanke warten (us)
__HIGH_CODE static int receive(uint32_t firstWaitUs, uint32_t *tEnd)
{
    uint32_t last = NOW(), begin = last, idle = firstWaitUs * TICKS_US;
    PdDec_Reset(&dec);
    for(;;) {
        if(rd != dmaPos()) {
            uint32_t t = ring[rd] & 0x01FFFFFFu;               // Bit 25 = Pegel, darunter die Dauer
            rd = (uint16_t)((rd + 1 == RING_N) ? 0 : rd + 1);
            last = NOW();
#ifdef PD_DEBUG
            pdDbg.edges++;
            if(capOn && pdDbg.capN < PD_CAP_N) pdDbg.cap[pdDbg.capN++] = (uint8_t)(t >= 1020 ? 255 : t >> 2);
#endif
            int r = PdDec_Interval(&dec, t, THR);
            if(t < 2 * THR) idle = 20 * TICKS_US;              // innerhalb eines Rahmens: Luecke > 20 us = Ende
            if(r != PD_NONE) { *tEnd = last; return r; }
        } else if(NOW() - last > idle) return PD_NONE;
        if(NOW() - begin > 4000 * TICKS_US) return PD_NONE;    // Notbremse: dauerndes Rauschen
    }
}

// BMC senden: jede Bitzeit beginnt mit einer Flanke, eine 1 hat eine zweite in der Mitte. Eine Schleife ueber die
// halben Bitzeiten (1,667 us im Mittel), danach abschliessende Flanke und Rueckkehr auf low.
__HIGH_CODE static void transmit(uint8_t nsym)
{
    uint32_t oe = (ccSel == 2) ? PIN_OE2 : PIN_OE1;
    uint16_t halves = (uint16_t)(2 * (64 + 5 * nsym));
    uint8_t level = 0, k = 0;
#ifdef PD_MASK_IRQ
    PFIC_DisableIRQ(PD_MASK_IRQ);                              // Slave: I2C-Interrupt darf die Bitzeiten nicht stoeren (SCL wird gedehnt)
#endif
    R32_PA_CLR = PIN_TXD;
    R32_PA_CLR = oe;                                           // Sendestufe an, Leitung low
    uint32_t next = NOW() + HALF_A;
    for(uint16_t i = 0; i < halves + PD_TAIL; i++) {
        uint8_t edge = PdEnc_Edge(txSym, i, halves, level);
        while((int32_t)(NOW() - next) < 0);
        if(edge) { level ^= 1; if(level) R32_PA_SET = PIN_TXD; else R32_PA_CLR = PIN_TXD; }
        if(++k == 3) k = 0;
        next += HALF_A + (k ? 1u : 0u);
    }
    R32_PA_SET = oe;                                           // hochohmig
    R32_PA_CLR = PIN_TXD;
#ifdef PD_MASK_IRQ
    PFIC_EnableIRQ(PD_MASK_IRQ);
#endif
}

// Mittlere kurze/lange Intervalle aus den letzten Flanken im Puffer (Diagnose Pulsbreitenverzerrung)
static void measure(void)
{
    uint32_t sumS = 0, sumL = 0, nS = 0, nL = 0;
    uint16_t i = rd;
    for(uint8_t k = 0; k < 40; k++) {
        i = (uint16_t)(i ? i - 1 : RING_N - 1);
        uint32_t t = ring[i] & 0x01FFFFFFu;
        if(t > THR / 4 && t < THR) { sumS += t; nS++; }
        else if(t >= THR && t < 2 * THR) { sumL += t; nL++; }
    }
    if(nS && nL) { st.shortAvg = (uint16_t)(sumS / nS); st.longAvg = (uint16_t)(sumL / nL); }
}

__HIGH_CODE static void resync(void)
{
    rd = dmaPos();
    R8_CMP_CTRL_2 |= RB_CMP_IF;                                // Flanken der eigenen Aussendung verwerfen
}

__HIGH_CODE static void waitUntil(uint32_t t) { while((int32_t)(NOW() - t) < 0); }

#ifdef PD_DEBUG
// Sieht der Komparator die eigene Aussendung? Vorher Puffer leeren, danach gueltige Intervalle je Pegel mitteln
static void selfClear(void) { for(uint8_t i = 0; i < RING_N; i++) ring[i] = 0; }
static void selfCheck(void)
{
    uint32_t sum[4] = {0}, num[4] = {0};
    uint8_t n = 0;
    for(uint8_t i = 0; i < RING_N; i++) {
        uint32_t v = ring[i], t = v & 0x01FFFFFFu;
        if(t <= THR / 4 || t >= 2 * THR) continue;
        uint8_t k = (uint8_t)(((v >> 25) & 1) | (t >= THR ? 2 : 0));
        sum[k] += t; num[k]++; n++;
    }
    for(uint8_t k = 0; k < 2; k++) {
        pdDbg.selfShort[k] = (uint16_t)(num[k] ? sum[k] / num[k] : 0);
        pdDbg.selfLong[k]  = (uint16_t)(num[k + 2] ? sum[k + 2] / num[k + 2] : 0);
    }
    pdDbg.selfN = n; pdDbg.selfCc = ccSel; pdDbg.selfSeq++;
}
#else
#define selfClear()
#define selfCheck()
#endif

static void sendGoodCrc(uint8_t id, uint32_t tEnd)
{
    uint16_t h = (uint16_t)(1u | ((uint16_t)rxRev << 6) | ((uint16_t)id << 9) | (roleBits ? 0x0120u : 0u));   // Typ 1, Rolle
    uint8_t n = PdEnc_Symbols(txSym, PD_SOP, h, 0);
    selfClear();
#ifdef PD_DEBUG
    pdDbg.gcB = (uint16_t)((NOW() - tEnd) / TICKS_US);
#endif
    waitUntil(tEnd + 30 * TICKS_US);                           // tInterFrameGap >= 25 us, tTransmit <= 195 us
#ifdef PD_DEBUG
    pdDbg.gcUs = (uint16_t)((NOW() - tEnd) / TICKS_US);
    if(pdDbg.gcUs > pdDbg.gcMax) pdDbg.gcMax = pdDbg.gcUs;
#endif
    transmit(n);
    resync();
    selfCheck();
    if(onLog) onLog(1, PD_SOP, h, 0);
}

static uint16_t objFrom(const PdDec *d, uint32_t *obj)
{
    uint16_t h = (uint16_t)(d->data[0] | (d->data[1] << 8));
    uint8_t n = PD_HDR_NOBJ(h);
    if(n > PD_MAX_OBJ || d->len < 2 + 4 * n) n = 0;
    for(uint8_t i = 0; i < n; i++) {
        const uint8_t *p = &d->data[2 + 4 * i];
        obj[i] = p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }
    return h;
}

int PdPhy_Send(uint16_t header, const uint32_t *obj)
{
    uint8_t id = lastTxId;
    header = (uint16_t)((header & ~(7u << 9)) | ((uint16_t)id << 9));
    lastTxId = (uint8_t)((id + 1) & 7);
    uint8_t tries = (PD_HDR_REV(header) >= 2) ? 3 : 4;         // nRetryCount: PD 3.0 = 2, PD 2.0 = 3
    for(uint8_t a = 0; a < tries; a++) {
        uint8_t n = PdEnc_Symbols(txSym, PD_SOP, header, obj);
        selfClear();
        waitUntil(NOW() + 30 * TICKS_US);
        transmit(n);
        resync();
        selfCheck();
        if(onLog) onLog(1, PD_SOP, header, obj);
        if(a) st.txRetry++;
        uint32_t tEnd;
        if(receive(900, &tEnd) == PD_MSG && dec.sop == PD_SOP) {
            uint16_t h = (uint16_t)(dec.data[0] | (dec.data[1] << 8));
            if(PD_HDR_TYPE(h) == 1 && PD_HDR_NOBJ(h) == 0 && PD_HDR_ID(h) == id) {
                resync();
                st.txOk++;
                if(onLog) onLog(0, PD_SOP, h, 0);
                return 0;
            }
        }
        resync();
    }
    return -1;
}

// Der Handler selbst darf aus dem Flash laufen: die Flanken stehen per DMA im Puffer, zeitkritisch sind nur
// receive() und transmit() im RAM.
__INTERRUPT
void CMP_IRQHandler(void)
{
    R8_CMP_CTRL_1 &= (uint8_t)~RB_CMP_IE;
    uint32_t tEnd = 0;
#ifdef PD_DEBUG
    pdDbg.irqs++;
    capOn = !pdDbg.capReady;
    if(capOn) pdDbg.capN = 0;
#endif
    int r = receive(20, &tEnd);
#ifdef PD_DEBUG
    uint32_t lateT = NOW();
#endif
#ifdef PD_DEBUG
    if(capOn) {                                                // nur echte Nachrichtenanfaenge behalten
        capOn = 0;
        if(pdDbg.capN >= 8) { pdDbg.capResult = (int8_t)r; pdDbg.capReady = 1; }
    }
#endif
    lastActivity = NOW();
    if(r == PD_HARD_RESET) {
        st.hardResets++;
        lastRxId = -1; lastTxId = 0;
        if(onLog) onLog(0, PD_SOP_HRESET, 0, 0);
    } else if(r == PD_MSG) {
        st.rxOk++;
        static uint32_t obj[PD_MAX_OBJ];                           // nicht auf dem Stack (RAM knapp)
        uint16_t h = (uint16_t)(dec.data[0] | (dec.data[1] << 8));
        uint8_t sop = dec.sop;
        uint8_t needAck = (sop == PD_SOP && !(PD_HDR_TYPE(h) == 1 && PD_HDR_NOBJ(h) == 0));
#ifdef PD_DEBUG
        pdDbg.gcA = (uint16_t)((lateT - tEnd) / TICKS_US);
#endif
        if(needAck) {                                              // GoodCRC zuerst: tTransmit max. 195 us
            if(PD_HDR_REV(h) < 3) rxRev = (PD_HDR_REV(h) >= 2) ? 2 : 1;
            sendGoodCrc(PD_HDR_ID(h), tEnd);
        }
        measure();
        h = objFrom(&dec, obj);
        if(needAck) {
            uint8_t softReset = (PD_HDR_TYPE(h) == 13 && PD_HDR_NOBJ(h) == 0);
            if(onLog) onLog(0, sop, h, obj);
            if(softReset) { lastRxId = -1; lastTxId = 0; }
            if(softReset || lastRxId != (int8_t)PD_HDR_ID(h)) {      // Wiederholungen nur bestaetigen
                lastRxId = (int8_t)PD_HDR_ID(h);
                if(onRx) onRx(h, obj);
            }
        } else if(onLog) onLog(0, sop, h, obj);                    // SOP' (Kabel) nur mitschreiben
    } else if(r == PD_BAD) st.rxBad++;
    resync();
    if(ccSel) R8_CMP_CTRL_1 |= RB_CMP_IE;
}

void PdPhy_Init(PdRxHandler rx, PdLogHandler log)
{
    onRx = rx; onLog = log;
    // Sendestufe zuerst sicher hochohmig
    GPIOA_SetBits(PIN_OE1 | PIN_OE2);
    GPIOA_ResetBits(PIN_TXD);
    GPIOA_ModeCfg(PIN_OE1 | PIN_OE2 | PIN_TXD, GPIO_ModeOut_PP_5mA);
    GPIOA_ModeCfg(PIN_CC1 | PIN_CC2, GPIO_ModeIN_Floating);

    // Zeitbasis: SysTick freilaufend mit HCLK (32 Bit). CH57x_BLEInit() hat ihn schon so gestartet (Zufallsquelle
    // der Bibliothek), dann bleibt er unveraendert.
    if(!(SysTick->CTLR & SysTick_CTLR_STE)) {
        SysTick->CNT = 0;
        SysTick->CMP = 0xFFFFFFFF;
        SysTick->CTLR = SysTick_CTLR_STCLK | SysTick_CTLR_STE;
    }

    R8_CMP_CTRL_1 = (uint8_t)(2u << 2);                        // Interrupt bei fallender Flanke, noch aus
    R8_CMP_CTRL_0 = CMP_BASE(1, LVL_BMC);

    PdPhy_Rearm();
}

void PdPhy_SetRole(uint8_t source) { roleBits = source ? 1 : 0; }

// Timer: Dauer zwischen zwei beliebigen Flanken, Quelle Komparator, DMA im Ring (Datenblatt 8.3.3)
void PdPhy_Rearm(void)
{
    R16_PIN_ALTERNATE_H &= (uint16_t)~(uint16_t)RB_TMR_PIN;               // Summer (PWM0 auf PA9) nicht mehr gewaehlt
    R8_TMR_CTRL_MOD = RB_TMR_ALL_CLEAR;
    R32_TMR_CNT_END = 0x01FFFFFF;                              // Zeitueberlauf erst nach ca. 0,3 s
    R16_TMR_DMA_BEG = (uint16_t)(uint32_t)ring;
    R16_TMR_DMA_END = (uint16_t)(uint32_t)&ring[RING_N];
    R8_TMR_CTRL_DMA = RB_TMR_DMA_ENABLE | RB_TMR_DMA_LOOP;
    R8_TMR_CTRL_MOD = (uint8_t)((1u << 6) | RB_TMR_COUNT_EN | RB_TMR_MODE_IN);
    rd = dmaPos();
}

static uint8_t above(uint8_t cc, uint8_t lvl)
{
    R8_CMP_CTRL_0 = CMP_BASE(cc, lvl);
    waitUntil(NOW() + 8 * TICKS_US);                           // Komparator max. 6 us
    return (R8_CMP_CTRL_3 & RB_APR_OUT_CMP) != 0;
}

uint8_t PdPhy_CcClass(uint8_t cc)
{
    PFIC_DisableIRQ(CMP_IRQn);
    uint8_t cls = !above(cc, 3) ? 0 : above(cc, 15) ? 2 : 1;   // 0,4 V und 1,6 V an CC = 0,2 V und 0,8 V am Komparator
    R8_CMP_CTRL_0 = CMP_BASE(ccSel ? ccSel : 1, LVL_BMC);
    waitUntil(NOW() + 8 * TICKS_US);
    resync();
    PFIC_ClearPendingIRQ(CMP_IRQn);
    if(ccSel) PFIC_EnableIRQ(CMP_IRQn);
    return cls;
}

uint8_t PdPhy_Detect(uint8_t *level)
{
    uint8_t found = 0, lvl = 0;
    PFIC_DisableIRQ(CMP_IRQn);
    for(uint8_t cc = 1; cc <= 2 && !found; cc++) {
        if(!above(cc, LVL_100)) continue;
        found = cc;
        lvl = above(cc, LVL_600) ? 3 : above(cc, LVL_350) ? 2 : 1;
    }
    R8_CMP_CTRL_0 = CMP_BASE(ccSel ? ccSel : 1, LVL_BMC);
    waitUntil(NOW() + 8 * TICKS_US);
    resync();
    PFIC_ClearPendingIRQ(CMP_IRQn);
    PFIC_EnableIRQ(CMP_IRQn);
    if(level) *level = lvl;
    return found;
}

void PdPhy_Listen(uint8_t cc)
{
    PFIC_DisableIRQ(CMP_IRQn);
    R8_CMP_CTRL_1 &= (uint8_t)~RB_CMP_IE;
    ccSel = cc;
    lastRxId = -1; lastTxId = 0;
    if(cc) {
        R8_CMP_CTRL_0 = CMP_BASE(cc, LVL_BMC);
        waitUntil(NOW() + 8 * TICKS_US);
        resync();
        PFIC_ClearPendingIRQ(CMP_IRQn);
        R8_CMP_CTRL_1 |= RB_CMP_IE;
        PFIC_EnableIRQ(CMP_IRQn);
    }
}

#ifdef PD_DEBUG
void PdPhy_SelfTest(uint8_t cc)
{
    uint8_t keep = ccSel;
    PFIC_DisableIRQ(CMP_IRQn);
    ccSel = cc;
    R8_CMP_CTRL_0 = CMP_BASE(cc, LVL_BMC);
    waitUntil(NOW() + 8 * TICKS_US);
    uint8_t n = PdEnc_Symbols(txSym, PD_SOP, 0x0041, 0);       // GoodCRC
    selfClear();
    transmit(n);
    selfCheck();
    ccSel = keep;
    R8_CMP_CTRL_0 = CMP_BASE(keep ? keep : 1, LVL_BMC);
    waitUntil(NOW() + 8 * TICKS_US);
    resync();
    PFIC_ClearPendingIRQ(CMP_IRQn);
    PFIC_EnableIRQ(CMP_IRQn);
}

uint8_t PdPhy_RingPos(void) { return (uint8_t)dmaPos(); }

uint16_t PdPhy_Voltage(uint8_t cc)
{
    uint16_t mv = 0;
    PFIC_DisableIRQ(CMP_IRQn);
    for(int8_t lvl = 15; lvl >= 0; lvl--)
        if(above(cc, (uint8_t)lvl)) { mv = (uint16_t)((lvl + 1) * 100); break; }     // Stufe * 50 mV, Teiler 1:2
    R8_CMP_CTRL_0 = CMP_BASE(ccSel ? ccSel : 1, LVL_BMC);
    waitUntil(NOW() + 8 * TICKS_US);
    resync();
    PFIC_ClearPendingIRQ(CMP_IRQn);
    PFIC_EnableIRQ(CMP_IRQn);
    return mv;
}
#endif

void PdPhy_ForgetRxId(void) { lastRxId = -1; }

void PdPhy_SendHardReset(void)
{
    if(!ccSel) return;
    PFIC_DisableIRQ(CMP_IRQn);
    txSym[0] = txSym[1] = txSym[2] = 0x07; txSym[3] = 0x19;    // RST-1 RST-1 RST-1 RST-2 (ohne CRC und EOP)
    transmit(4);
    lastRxId = -1; lastTxId = 0;
    resync();
    PFIC_ClearPendingIRQ(CMP_IRQn);
    PFIC_EnableIRQ(CMP_IRQn);
}
void PdPhy_Stats(PdStats *s) { *s = st; }
uint8_t PdPhy_Busy(void) { return NOW() - lastActivity < 5000 * TICKS_US; }
