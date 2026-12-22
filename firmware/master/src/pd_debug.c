#include "CH57x_common.h"
#include "frame.h"
#include "stage.h"
#include "pd_phy.h"
#include "pd_sink.h"
#include "pd_debug.h"

static uint16_t t100, tSelf, tRaw;
static uint8_t  rawPos, selfCc = 1, selfSeqSeen;
static uint16_t quietTicks, bursts;
static uint8_t  lastPos, hrDone;

static void kv(LogLine *l, const char *k, int32_t v) { Ll_Str(l, k); Ll_Dec(l, v); }

// Eigene Aussendung, wie sie der Komparator gesehen hat (Soll: je 64 Flanken, kurz ca. 167, lang ca. 333 Takte)
static void selfLine(const char *what)
{
    LogLine *l = Ll_Begin();
    Ll_Str(l, what);
    kv(l, ": CC", pdDbg.selfCc);
    kv(l, " Flanken=", pdDbg.selfN);
    kv(l, " kurz H/L=", pdDbg.selfShort[1]); kv(l, "/", pdDbg.selfShort[0]);
    kv(l, " lang H/L=", pdDbg.selfLong[1]);  kv(l, "/", pdDbg.selfLong[0]);
    Ll_Send(l);
}

static void status(void)
{
    PdStats s;
    PdPhy_Stats(&s);
    LogLine *l = Ll_Begin();
    kv(l, "DBG quelle=", Pd_HasSource());
    kv(l, " irq=", pdDbg.irqs);
    kv(l, " flanken=", pdDbg.edges);
    kv(l, " puffer=", bursts);                              // Schuebe im Flankenpuffer, auch ohne Interrupt
    kv(l, " ok=", s.rxOk); kv(l, " bad=", s.rxBad);
    kv(l, " tx=", s.txOk); kv(l, " retry=", s.txRetry);
    kv(l, " hr=", s.hardResets);
    kv(l, " gc_us=", pdDbg.gcA); kv(l, "/", pdDbg.gcB); kv(l, "/", pdDbg.gcUs); kv(l, " max=", pdDbg.gcMax);
    kv(l, " stack=", Stack_FreeMin());
    if(!PdPhy_Busy()) { kv(l, " CC1=", PdPhy_Voltage(1)); kv(l, " CC2=", PdPhy_Voltage(2)); Ll_Str(l, " mV"); }
    Ll_Send(l);
}

// Rohintervalle (Timer-Takte zu 10 ns) vom Anfang einer empfangenen Nachricht, 16 je Zeile
static void raw(void)
{
    LogLine *l = Ll_Begin();
    kv(l, "RAW r=", pdDbg.capResult);
    kv(l, " @", rawPos);
    Ll_Str(l, ":");
    for(uint8_t i = 0; i < 16 && rawPos < pdDbg.capN; i++) {
        kv(l, " ", pdDbg.cap[rawPos++] * 4);                 // 1020 = Pause
    }
    Ll_Send(l);
}

// Netzteil da, aber nie eine Nachricht: einmal je Anstecken Hard Reset senden. Ein PD-Netzteil beginnt dann neu
// (VBUS aus/ein, Source_Capabilities). Achtung: haengt das Board nur an diesem Netzteil, startet es dabei neu.
static void probe(void)
{
    uint8_t pos = PdPhy_RingPos();
    if(((pos - lastPos) & 63) > 8) bursts++;
    lastPos = pos;
    if(!Pd_HasSource()) { quietTicks = 0; hrDone = 0; return; }
    PdStats s;
    PdPhy_Stats(&s);
    if(hrDone || s.rxOk) return;
    if(++quietTicks < 500) return;                          // 5 s
    hrDone = 1;
    Log_Text("DBG: 5 s ohne Nachricht, sende Hard Reset");
    PdPhy_SendHardReset();
}

void PdDebug_Tick10ms(void)
{
    probe();
    if(t100) t100--;
    if(tSelf < 300) tSelf++;
    if(tRaw) tRaw--;
    if(!t100) { t100 = 100; status(); return; }
    if(pdDbg.capReady && !tRaw) {
        if(rawPos < pdDbg.capN) { raw(); tRaw = 5; return; }
        rawPos = 0; pdDbg.capReady = 0; tRaw = 150;          // naechster Mitschnitt fruehestens nach 1,5 s
        return;
    }
    if(!Pd_HasSource() && tSelf >= 300) {                    // ohne Netzteil: Sende- und Empfangsweg selbst pruefen
        tSelf = 0;
        PdPhy_SelfTest(selfCc);
        selfSeqSeen = pdDbg.selfSeq;
        selfLine("SELBSTTEST");
        selfCc ^= 3;
        return;
    }
    if(Pd_HasSource() && pdDbg.selfSeq != selfSeqSeen && tSelf >= 100) {
        tSelf = 0;
        selfSeqSeen = pdDbg.selfSeq;
        selfLine("TX-KONTROLLE");
    }
}
