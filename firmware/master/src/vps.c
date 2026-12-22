#include "CONFIG.h"
#include "board.h"
#include "i2c_bus.h"
#include "xl9535.h"
#include "frame.h"
#include "slave.h"
#include "pd_sink.h"
#include "lab.h"
#include "ui.h"
#include "vps.h"

#define RP_12K_MASK  0x14           // P0_2 (RP1_12K_EN) und P0_4 (RP2_12K_EN), high = Rp ein, schaltet im Board das Rd ab (SCHNITTSTELLEN 1.5)
#define EV_NEW_REQUEST 0x01
#define EV_ATTACH      0x02
#define EV_DETACH      0x04
#define EV_HARD_RESET  0x08

#define OFFER_I_MAX 300             // 10 mA: 3 A, Grenze ohne Kabelinfo
#define TRANS_TICKS 45              // 450 ms bis TRANSITION_FAIL (SCHNITTSTELLEN 3)

static uint8_t on, capsSeq, pending;
static uint16_t pendTicks, pendMv, lostTicks;

uint8_t Vps_Active(void) { return on; }

static void rp(uint8_t en) { Xl9535_P0Set(RP_12K_MASK, en); }

static int writeOffers(void)
{
    uint32_t pdo[7];
    uint8_t n = Pd_SrcCaps(pdo);
    uint8_t d[1 + 7 + 0];
    d[0] = 0x04;                                         // I_MAX, V_MIN, V_MAX, (0x0A) PDO_COUNT
    d[1] = (uint8_t)OFFER_I_MAX; d[2] = OFFER_I_MAX >> 8;
    d[3] = (uint8_t)5000; d[4] = 5000 >> 8;
    d[5] = (uint8_t)20000; d[6] = 20000 >> 8;
    if(I2cBus_Write(SLAVE_ADDR, d, 7)) return -1;
    uint8_t c[2] = {0x0A, n};
    if(I2cBus_Write(SLAVE_ADDR, c, 2)) return -1;
    uint8_t p[1 + 28];
    p[0] = 0x10;
    for(uint8_t i = 0; i < 7; i++) {
        uint32_t v = (i < n) ? pdo[i] : 0;
        p[1 + 4 * i] = (uint8_t)v; p[2 + 4 * i] = (uint8_t)(v >> 8); p[3 + 4 * i] = (uint8_t)(v >> 16); p[4 + 4 * i] = (uint8_t)(v >> 24);
    }
    return I2cBus_Write(SLAVE_ADDR, p, 29);
}

static void stop(const char *why)
{
    if(on) { Slave_Cmd(SC_SRC_DISABLE); rp(0); on = 0; pending = 0; Log_Text(why); }
}

void Vps_Poll10ms(void)
{
    uint8_t why = (uint8_t)((Lab_Active() ? 1 : 0) | (Slave_Ready() ? 0 : 2) | (Slave_FwVersion() >= 4 ? 0 : 4) | (Ui_InaReady() ? 0 : 8) | (Pd_CapsKnown() ? 0 : 16));
    uint8_t ok = (why == 0);
    static uint8_t lastWhy = 0xFF; static uint16_t whyTick;
    if(why != lastWhy && ++whyTick >= 100) {                 // Aenderung der Gruende erst nach 1 s melden (kein Flattern)
        lastWhy = why; whyTick = 0;
        if(why) { LogLine *l = Ll_Begin(); Ll_Str(l, "Netzteilsimulation wartet, Gruende: "); if(why & 1) Ll_Str(l, "Labormodus "); if(why & 2) Ll_Str(l, "Slave nicht bereit "); if(why & 4) Ll_Str(l, "Slave-FW alt (v"); if(why & 4) { Ll_Dec(l, Slave_FwVersion()); Ll_Str(l, ") "); } if(why & 8) Ll_Str(l, "INA226 nicht bereit "); if(why & 16) Ll_Str(l, "keine Netzteil-Angebote "); Ll_Send(l); }
    } else if(why == lastWhy) whyTick = 0;
    if(!ok) { Slave_TakeEvents(); stop("Netzteilsimulation aus"); return; }

    if(Slave_Watchdog()) {                                   // Slave hat den Ausgang wegen fehlender Abfragen abgeschaltet: quittieren, sonst bleibt VBUS aus
        static uint8_t ackTick;
        if(++ackTick >= 50) { ackTick = 0; Slave_Cmd(SC_ALERT_ACK); Log_Text("Slave-Watchdog quittiert, Netzteilsimulation startet neu"); Slave_Cmd(SC_SRC_DISABLE); rp(0); on = 0; }
        return;
    }
    if(!on) {
        // Erst freigeben, wenn oben wieder 5 V anliegen: Ein neu angestecktes Geraet bekommt sonst sofort die alte Spannung (z. B. 9 V).
        uint16_t cv, ca;
        if(!(Pd_Contract(&cv, &ca) && cv == 5000)) {
            static uint16_t waitTick;
            Pd_SetTarget(5000, 0);
            if(++waitTick == 100) Log_Text("Netzteilsimulation wartet auf 5 V oben");
            if(waitTick > 1000) waitTick = 0;
            return;
        }
        if(writeOffers() != 0) return;                   // naechster Versuch im naechsten Tick
        capsSeq = Pd_CapsSeq();
        rp(1);
        if(Slave_Cmd(SC_SRC_ENABLE) != 0) { rp(0); return; }
        on = 1; pending = 0; lostTicks = 0;
        Slave_TakeEvents();
        Log_Text("Netzteilsimulation ein (Rp 1,5 A am Ausgang)");
        return;
    }
    if(!Slave_SrcEnabled()) {                            // Slave neu gestartet oder hat den Quellenbetrieb verloren: neu freigeben
        if(++lostTicks >= 40) { Log_Text("Slave hat den Quellenbetrieb verloren, neu freigeben"); rp(0); on = 0; pending = 0; }
        return;
    }
    lostTicks = 0;
    if(capsSeq != Pd_CapsSeq()) {                        // das echte Netzteil bietet etwas anderes an
        if(writeOffers() == 0) { capsSeq = Pd_CapsSeq(); Slave_Cmd(SC_SEND_CAPS); Log_Text("Netzteilsimulation: neue Angebote"); }
        return;
    }
    uint8_t ev = Slave_TakeEvents();
    if(ev & (EV_DETACH | EV_HARD_RESET)) {
        pending = 0;
        Log_Text((ev & EV_HARD_RESET) ? "Ausgang: Hard Reset" : "Ausgang: Geraet abgesteckt");
        Pd_SetTarget(5000, 0);                           // oben zurueck auf 5 V (Standard)
        Slave_Cmd(SC_SRC_DISABLE); rp(0); on = 0;        // Ausgang aus, Rp weg; neu freigeben, sobald oben 5 V stehen
        return;
    }
    if(ev & EV_ATTACH) Log_Text("Ausgang: Geraet angesteckt");
    if(ev & EV_NEW_REQUEST) {
        uint8_t r[4];
        if(I2cBus_ReadBytes(SLAVE_ADDR, 0x34, r, 4) == 0 && (uint16_t)(r[0] | (r[1] << 8)) >= 5000 && (uint16_t)(r[0] | (r[1] << 8)) <= 20000 && (uint16_t)(r[2] | (r[3] << 8)) <= 500) {
            pendMv = (uint16_t)(r[0] | (r[1] << 8));
            uint16_t ma = (uint16_t)((r[2] | (r[3] << 8)) * 10u);
            Pd_SetTarget(pendMv, ma);
            pending = 1; pendTicks = 0;
            LogLine *l = Ll_Begin(); Ll_Str(l, "Ausgang: Anfrage "); Ll_Dec(l, pendMv); Ll_Str(l, " mV, "); Ll_Dec(l, ma); Ll_Str(l, " mA"); Ll_Send(l);
        }
    }
    if(pending) {
        uint16_t cv, ca;
        if(Pd_Contract(&cv, &ca) && cv == pendMv) {
            if(Slave_Cmd(SC_TRANSITION_DONE) == 0) { pending = 0; Log_Text("Ausgang: Vertrag oben steht, PS_RDY"); }
        } else if(++pendTicks >= TRANS_TICKS) {
            Slave_Cmd(SC_TRANSITION_FAIL);
            pending = 0;
            Log_Text("Ausgang: oben keine Zusage, Hard Reset am Ausgang");
        }
    }
}
