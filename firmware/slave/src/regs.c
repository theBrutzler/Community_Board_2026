#include "CH57x_common.h"
#include "board.h"
#include "regs.h"
#include "src_pd.h"
#include "pd_phy.h"

static volatile uint8_t  event, state, outStatus;
static volatile uint8_t  lastCmd;
static uint8_t  iMax[2], vMin[2], vMax[2], pdoCount;
static uint8_t  pdos[28];
static uint8_t  buzzFreq[2], buzzDur;
static volatile uint32_t ms;
static volatile uint32_t lastTouch;
static volatile uint16_t buzzLeft;                   // verbleibende Zehntelsekunden-Ticks in ms
static uint16_t unsupported;
static volatile uint16_t stackFree, stackUsed;
static volatile uint8_t bootReq;                     // CMD BOOTLOADER: Neustart aus der Hauptschleife (nicht mitten in der I2C-Uebertragung)                         // Befehle, die der Slave noch nicht kann (PD-Teil fehlt)

// ---- Ausgang (Lastschalter) ----
static void out_set(uint8_t on)
{
    if(on) { GPIOA_SetBits(PIN_LS_EN);   outStatus |= OS_OUTPUT_ON; }
    else   { GPIOA_ResetBits(PIN_LS_EN); outStatus &= (uint8_t)~OS_OUTPUT_ON; }
}

// ---- Summer: TMR im PWM-Betrieb auf PA9 (TMR0/PWM0). ACHTUNG: Es gibt nur einen Timer. Fuer das PD-Capture muss der
// Summer spaeter auf eine andere Quelle wechseln (SCHNITTSTELLEN 1.8). ----
static void buzz_off(void)
{
    TMR_PWMDisable();
    R8_TMR_CTRL_MOD = RB_TMR_ALL_CLEAR;
    GPIOA_ResetBits(PIN_BUZZER);
    GPIOA_ModeCfg(PIN_BUZZER, GPIO_ModeOut_PP_5mA);
    PdPhy_Rearm();                                 // der Timer gehoert wieder dem PD-Empfang
}

static void buzz_on(uint16_t hz, uint16_t dur_ms)
{
    if(hz < 100 || hz > 10000 || dur_ms == 0) { buzz_off(); return; }
    uint32_t cyc = 60000000u / hz;                 // Systemtakt 60 MHz (main.c)
    GPIOA_ModeCfg(PIN_BUZZER, GPIO_ModeOut_PP_5mA);
    R8_TMR_CTRL_DMA = 0;                           // waehrend des Tons kein Capture (gleicher Timer)
    // PWM0 auf PA9 legen: RB_TMR_PIN = 11 (Datenblatt, R16_PIN_ALTERNATE_H Bit 7:6). Ohne Remap kommt PWM0 an PA7 (= CC2-Komparator)!
    R16_PIN_ALTERNATE_H |= RB_TMR_PIN;
    TMR_PWMInit(High_Level, PWM_Times_1);
    TMR_PWMCycleCfg(cyc);
    TMR_PWMActDataWidth(cyc / 2);
    TMR_PWMEnable();
    R8_TMR_CTRL_MOD |= RB_TMR_COUNT_EN;
    buzzLeft = dur_ms;
}

void Regs_Init(void)
{
    event = 0; state = ST_UNATTACHED;
    outStatus = DISCH_AVAILABLE ? 0 : OS_DISCH_MISSING;
    // Ausgangswert zuerst (aus), dann Richtung: kein Glitch auf dem Lastschalter
    GPIOA_ResetBits(PIN_LS_EN);
    GPIOA_ModeCfg(PIN_LS_EN, GPIO_ModeOut_PP_5mA);
    // DISCH_EN bleibt Eingang (siehe board.h)
    GPIOA_ModeCfg(PIN_DISCH_EN, GPIO_ModeIN_Floating);
    buzz_off();
}

void Regs_SetStack(uint16_t freeMin, uint16_t used) { stackFree = freeMin; stackUsed = used; }
void Regs_Touch(void) { lastTouch = ms; }
uint8_t Regs_BootRequested(void) { return bootReq; }

void    Regs_SetState(uint8_t s) { state = s; }
uint8_t Regs_State(void) { return state; }
// EVENT wird im I2C-Interrupt beim Lesen geloescht. Ein ungeschuetztes "event |= bits" aus der Hauptschleife kann dabei den
// gerade geloeschten Wert wieder zurueckschreiben (Ereignis kommt doppelt). Deshalb I2C-Interrupt kurz sperren.
void    Regs_Event(uint8_t bits) { PFIC_DisableIRQ(I2C_IRQn); event |= bits; PFIC_EnableIRQ(I2C_IRQn); }
void    Regs_Output(uint8_t on)
{
    if(on && (outStatus & OS_WD_TRIPPED)) return;
    out_set(on);
}
uint8_t Regs_OutputOn(void) { return (outStatus & OS_OUTPUT_ON) != 0; }
uint8_t Regs_PdoCount(void) { return pdoCount; }
const uint8_t *Regs_RawPdos(void) { return pdos; }
uint16_t Regs_IMax(void) { return (uint16_t)(iMax[0] | (iMax[1] << 8)); }
uint16_t Regs_VMin(void) { return (uint16_t)(vMin[0] | (vMin[1] << 8)); }
uint16_t Regs_VMax(void) { return (uint16_t)(vMax[0] | (vMax[1] << 8)); }

static void doCmd(uint8_t c)
{
    lastCmd = c;
    switch(c) {
        case CMD_OUTPUT_OFF:     out_set(0); break;
        case CMD_LAB_ENTER:      Src_Cmd(CMD_SRC_DISABLE); state = ST_LAB; break;
        case CMD_LAB_EXIT:       out_set(0); state = ST_UNATTACHED; break;
        case CMD_LAB_OUTPUT_ON:
            if(state == ST_LAB && !(outStatus & OS_WD_TRIPPED)) out_set(1);
            else event |= EV_ERROR;                                  // nicht im Labormodus oder Watchdog ausgeloest
            break;
        case CMD_ALERT_ACK:      outStatus &= (uint8_t)~(OS_WD_TRIPPED | OS_ALERT); break;
        case CMD_BOOTLOADER:     out_set(0); bootReq = 1; break;       // PD und Summer stoppt die Hauptschleife (nicht aus dem Interrupt)
        case CMD_SEND_CAPS: case CMD_TRANSITION_DONE: case CMD_TRANSITION_FAIL:
        case CMD_SRC_ENABLE: case CMD_SRC_DISABLE:
            Src_Cmd(c);                                              // nur Merker, die Arbeit macht die Hauptschleife
            break;
        default:
            unsupported++; event |= EV_ERROR;
            break;
    }
}

uint8_t Regs_Read(uint8_t reg)
{
    if(reg >= R_SRC_PDO && reg < R_SRC_PDO + 28) return pdos[reg - R_SRC_PDO];
    if(reg >= 0x71 && reg <= 0x94) return Src_LogReg(reg);
    switch(reg) {
        case R_FW_VERSION: return FW_VERSION;
        case R_EVENT:      { uint8_t e = event; event = 0; return e; }   // beim Lesen geloescht
        case R_STATE:      return state;
        case R_CMD:        return lastCmd;
        case 0x04: case 0x05: return iMax[reg - 0x04];
        case 0x06: case 0x07: return vMin[reg - 0x06];
        case 0x08: case 0x09: return vMax[reg - 0x08];
        case R_PDO_COUNT:  return pdoCount;
        case R_OUT_STATUS: return (uint8_t)(outStatus | (Src_Enabled() ? OS_SRC_ENABLED : 0));
        case 0x70: return Src_LogReg(reg);
        case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
            return Src_ReadReg(reg);                                 // REQUEST_RDO, REQ_V, REQ_I
        case R_BUZZ_FREQ: case R_BUZZ_FREQ + 1: return buzzFreq[reg - R_BUZZ_FREQ];
        case R_BUZZ_DUR:   return buzzDur;
        // DEBUG 0x50..0x5F: freier RAM u16, max. Stack u16, CPU-Last u8, Reserve u8, Laufzeit s u32, Retries u16, GoodCRC zu spaet u16, Hard Resets u8, Reserve u8
        case 0x50: return (uint8_t)stackFree;                        // "freier RAM": kleinster freier Stack-Abstand (wie Master)
        case 0x51: return (uint8_t)(stackFree >> 8);
        case 0x52: return (uint8_t)stackUsed;
        case 0x53: return (uint8_t)(stackUsed >> 8);
        case 0x58: return (uint8_t)(ms / 1000);
        case 0x59: return (uint8_t)((ms / 1000) >> 8);
        case 0x5A: return (uint8_t)((ms / 1000) >> 16);
        case 0x5B: return (uint8_t)((ms / 1000) >> 24);
        case 0x5F: return (uint8_t)unsupported;                      // (Reserve) Zaehler nicht unterstuetzter Befehle
        default:           return 0;
    }
}

void Regs_Write(uint8_t reg, uint8_t val)
{
    if(reg >= R_SRC_PDO && reg < R_SRC_PDO + 28) { pdos[reg - R_SRC_PDO] = val; return; }
    switch(reg) {
        case R_CMD:        doCmd(val); break;
        case 0x04: case 0x05: iMax[reg - 0x04] = val; break;
        case 0x06: case 0x07: vMin[reg - 0x06] = val; break;
        case 0x08: case 0x09: vMax[reg - 0x08] = val; break;
        case R_PDO_COUNT:  pdoCount = val; break;
        case R_BUZZ_FREQ: case R_BUZZ_FREQ + 1: buzzFreq[reg - R_BUZZ_FREQ] = val; break;
        case R_BUZZ_DUR:
            buzzDur = val;
            buzz_on((uint16_t)(buzzFreq[0] | (buzzFreq[1] << 8)), (uint16_t)val * 10);    // Schreiben startet den Ton
            break;
        default: break;                                              // Rest ist nur lesbar oder Reserve
    }
}

void Regs_Tick1ms(void)
{
    ms++;
    if(buzzLeft && --buzzLeft == 0) buzz_off();
    // Master-Watchdog: Ausgang nur an, solange der Master den Slave regelmaessig abfragt (Master pollt alle 10 ms)
    if((outStatus & OS_OUTPUT_ON) && (ms - lastTouch) > WATCHDOG_MS) {
        out_set(0);
        outStatus |= OS_WD_TRIPPED;
        Regs_Event(EV_ERROR);
    }
}
