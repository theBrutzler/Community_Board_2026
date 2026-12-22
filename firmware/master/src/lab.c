#include "CONFIG.h"
#include "frame.h"
#include "proto.h"
#include "slave.h"
#include "pd_sink.h"
#include "ui.h"
#include "lab.h"

#define U_MIN   5000       // mV, Software-Untergrenze (festgelegt, nicht aendern)
#define U_MAX   20000      // mV
#define I_MIN   100        // mA
#define I_MAX   5000       // mA, Board-Grenze (Kabel/Vertrag koennen weniger erlauben)
#define U_STEP  100
#define I_STEP  100
#define U_START 5000
#define I_START 1000

static uint8_t  active;
static uint16_t uSet, iSet;

uint8_t  Lab_Active(void) { return active; }
uint16_t Lab_USet(void)   { return active ? uSet : 0; }
uint16_t Lab_ISet(void)   { return active ? iSet : 0; }

void Lab_Enter(void)
{
    if(active) return;
    active = 1; uSet = U_START; iSet = I_START;
    Slave_Cmd(SC_ALERT_ACK);                                   // alten Watchdog-/Alarmzustand loeschen
    Slave_Cmd(SC_LAB_ENTER);
    Pd_SetTarget(uSet, iSet);
    Log_Text("Labormodus ein (Sollwert 5.0 V, 1.0 A, Ausgang aus)");
    Proto_RequestStatus();
}

void Lab_Exit(void)
{
    if(!active) return;
    active = 0;
    Slave_Cmd(SC_OUTPUT_OFF);                                  // Ausgang zuerst aus, dann Modus verlassen
    Slave_Cmd(SC_LAB_EXIT);
    Pd_SetTarget(5000, 0);                                     // zurueck auf 5 V
    Log_Text("Labormodus aus, Ausgang aus");
    Proto_RequestStatus();
}

// Ausgang ein/aus ueber den Slave. Ein: nur im Labormodus, mit Slave und bereitem INA226-Schutz (Alarm 30 mV, Latch).
uint8_t Lab_Output(uint8_t on)
{
    if(!on) {                                                  // aus ist immer erlaubt
        if(Slave_Present() && Slave_OutputOn()) { Slave_Cmd(SC_OUTPUT_OFF); Slave_Beep(600, 10); Log_Text("Ausgang aus"); }
        return ACK_OK;
    }
    if(!active)            return ACK_NOT_ALLOWED;
    if(!Slave_Present())   { Log_Text("Ausgang: Slave antwortet nicht"); return ACK_NOT_ALLOWED; }
    if(!Ui_InaReady())     { Log_Text("Ausgang: INA226-Schutz nicht bereit"); return ACK_NOT_ALLOWED; }
    if(Slave_Watchdog())   { Log_Text("Ausgang: Slave-Watchdog war ausgeloest, Labormodus neu starten"); return ACK_NOT_ALLOWED; }
    if(Pd_CapsKnown()) {                                       // erst durchschalten, wenn der Vertrag die Sollspannung hat
        uint16_t cv, ca;
        if(!Pd_Contract(&cv, &ca) || cv != uSet) { Log_Text("Ausgang: Vertrag noch nicht auf Sollspannung"); return ACK_NOT_ALLOWED; }
    }
    if(Slave_Cmd(SC_LAB_OUTPUT_ON) != 0) return ACK_NOT_ALLOWED;
    Slave_Beep(1200, 10);
    Log_Text("Ausgang ein");
    return ACK_OK;
}

uint8_t Lab_SetU(uint16_t mv)
{
    if(!active) return ACK_NOT_ALLOWED;
    if(mv < U_MIN || mv > U_MAX) return ACK_LIMIT;
    if(!Pd_Offered(mv)) return ACK_LIMIT;                      // das Netzteil bietet diese Spannung nicht an
    uSet = mv;
    Pd_SetTarget(uSet, iSet);
    return ACK_OK;
}

uint8_t Lab_SetI(uint16_t ma)
{
    if(!active) return ACK_NOT_ALLOWED;
    if(ma < I_MIN || ma > I_MAX) return ACK_LIMIT;
    iSet = ma;
    Pd_SetTarget(uSet, iSet);                                  // bei PPS ist der Strom die Begrenzung des Netzteils
    return ACK_OK;
}

uint8_t Lab_Key(uint8_t key, uint8_t kind)
{
    switch(key) {
        case KEY_VPLUS:
        case KEY_VMINUS: {
            if(!active) return ACK_NOT_ALLOWED;
            int8_t dir = (key == KEY_VPLUS) ? 1 : -1;
            int32_t v = (int32_t)uSet + dir * U_STEP;
            if(Pd_CapsKnown()) v = Pd_NextVoltage(uSet, dir, U_MIN, U_MAX);   // nur angebotene Spannungen
            if(v < U_MIN || v > U_MAX) return ACK_LIMIT;           // am Anschlag
            uSet = (uint16_t)v;
            Pd_SetTarget(uSet, iSet);
            return ACK_OK;
        }
        case KEY_IPLUS:
        case KEY_IMINUS: {
            if(!active) return ACK_NOT_ALLOWED;
            int32_t v = (int32_t)iSet + ((key == KEY_IPLUS) ? I_STEP : -I_STEP);
            if(v < I_MIN || v > I_MAX) return ACK_LIMIT;
            iSet = (uint16_t)v;
            Pd_SetTarget(uSet, iSet);
            return ACK_OK;
        }
        case KEY_LAB:
            if(kind == KIND_LONG) {                                // langer Druck: Labormodus ein/aus
                if(active) Lab_Exit(); else Lab_Enter();
                return ACK_OK;
            }
            // kurzer Druck im Labormodus: Ausgang ein/aus
            if(!active) return ACK_NOT_ALLOWED;
            return Lab_Output(Slave_OutputOn() ? 0 : 1);
        default:
            return ACK_NOT_ALLOWED;
    }
}
