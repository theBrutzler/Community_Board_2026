#include "CONFIG.h"
#include "lateram.h"
#include "taskreg.h"
#include "frame.h"
#include "proto.h"
#include "leds.h"
#include "ble_app.h"
#include "usb_cdc.h"
#include "stage.h"
#include "ui.h"
#include "keys.h"
#include "lab.h"
#include "slave.h"
#include "slaveupd.h"
#include "bootcfg.h"
#include "pd_sink.h"
#include "vps.h"
#ifdef PD_DEBUG
#include "pd_debug.h"
#endif

#define EVT_POLL        0x0001
#define POLL_MS         10
#define STATUS_PERIOD   5              // Pruefungen zu 1 s: Lebenszeichen alle 5 s, wenn sich nichts aendert
#define MAX_PAYLOAD_USB 72             // USB: auch CMD SLAVE_WRITE (Folgenummer, Befehl, Offset, 64 Byte Daten)
#define MAX_PAYLOAD_BLE 16             // BLE: nur kurze Befehle; laengere Rahmen werden uebersprungen

// CMD-Befehle (SCHNITTSTELLEN 4.3)
#define C_SET_V          0x01
#define C_SET_I          0x02
#define C_OUTPUT_ON      0x03
#define C_OUTPUT_OFF     0x04
#define C_LAB_ENTER      0x05
#define C_LAB_EXIT       0x06
#define C_GET_FULL_STATE 0x07
#define C_GET_DEBUG      0x08
#define C_KEY            0x09     // Taste der App: Taste u8 (KEY_*), Art u8 (0 kurz, 1 lang)
#define C_MASTER_BOOT    0x0F     // Neustart in den USB-Bootloader (nur USB, SCHNITTSTELLEN 4.7)

// ---- Rahmenempfaenger (Bytestrom -> ganze, CRC-gepruefte Rahmen) ----
typedef struct {
    uint8_t  state;        // 0 Start, 1 Typ, 2 Laenge, 3 Daten, 4 CRC, 5 ueberspringen
    uint8_t  type, len, idx, crc, cap;
    uint8_t  *buf;
    uint16_t skip;
} Rx;

LATE_RAM static uint8_t bufUsb[MAX_PAYLOAD_USB];
static uint8_t bufBle[MAX_PAYLOAD_BLE];
static Rx rxUsb = {.cap = MAX_PAYLOAD_USB, .buf = bufUsb}, rxBle = {.cap = MAX_PAYLOAD_BLE, .buf = bufBle};
static uint16_t crcErrors;

static uint8_t crcStep(uint8_t crc, uint8_t b) { return Frame_Crc8(crc, &b, 1); }

static void handleFrame(uint8_t ch, uint8_t type, const uint8_t *d, uint8_t len);

static void feed(Rx *r, uint8_t ch, uint8_t b)
{
    switch(r->state) {
        case 0: if(b == FRAME_START) r->state = 1; break;
        case 1: r->type = b; r->crc = crcStep(0, b); r->state = 2; break;
        case 2:
            r->len = b; r->crc = crcStep(r->crc, b); r->idx = 0;
            if(b > r->cap) { r->skip = (uint16_t)b + 1; r->state = 5; }   // Daten und CRC ueberspringen
            else r->state = b ? 3 : 4;
            break;
        case 3:
            r->buf[r->idx++] = b; r->crc = crcStep(r->crc, b);
            if(r->idx >= r->len) r->state = 4;
            break;
        case 4:
            r->state = 0;
            if(b == r->crc) handleFrame(ch, r->type, r->buf, r->len);
            else { crcErrors++; if(b == FRAME_START) r->state = 1; }       // Neustart, falls das Byte ein neuer Rahmenanfang ist
            break;
        case 5:
            if(--r->skip == 0) r->state = 0;
            break;
    }
}

// ---- USB: Bytes aus dem Interrupt puffern, im TMOS-Task auswerten ----
// Flusskontrolle: Hat der Ring weniger als ein USB-Paket (64 B) frei, nimmt EP2 OUT nichts mehr an (NAK),
// bis der Task ihn geleert hat. So gehen auch bei langen Rahmen (Slave-Update) keine Bytes verloren.
#define URX_SIZE 128
LATE_RAM static volatile uint8_t  urx[URX_SIZE];
static volatile uint8_t  urxHead, urxTail, urxHeld;
static uint8_t urxFree(void) { return (uint8_t)((urxTail - urxHead - 1) & (URX_SIZE - 1)); }

void Proto_UsbRx(const uint8_t *data, uint8_t len)
{
    for(uint8_t i = 0; i < len; i++) {
        uint8_t n = (uint8_t)((urxHead + 1) & (URX_SIZE - 1));
        if(n == urxTail) break;                  // voll (sollte mit der Flusskontrolle nicht vorkommen)
        urx[urxHead] = data[i];
        urxHead = n;
    }
    if(urxFree() < 64) { urxHeld = 1; UsbCdc_RxHold(1); }
}

void Proto_BleRx(uint16_t conn, const uint8_t *data, uint16_t len)
{
    (void)conn;
    for(uint16_t i = 0; i < len; i++) feed(&rxBle, CH_BLE, data[i]);
}

// ---- Antworten ----
static uint8_t authorized(uint8_t ch)
{
    // USB-Verbindungen sind sofort autorisiert, BLE erst nach Tastendruck am Board (Spannung minus, SCHNITTSTELLEN 4.4).
    return (ch == CH_USB) || (ch == CH_BLE && BleApp_Authorized());
}

void Proto_SendAck(uint8_t ch, uint8_t seq, uint8_t result);
static void sendAck(uint8_t ch, uint8_t seq, uint8_t result) { Proto_SendAck(ch, seq, result); }
void Proto_SendAck(uint8_t ch, uint8_t seq, uint8_t result)
{
    uint8_t d[2] = {seq, result};
    Frame_SendCh(ch, FT_ACK, d, 2);
}

static uint8_t buildStatus(uint8_t ch, uint8_t *d)
{
    uint16_t flags = authorized(ch) ? ST_AUTHORIZED : 0;
    if(Slave_OutputOn()) flags |= ST_OUTPUT_ON;
    if(Lab_Active()) flags |= ST_LAB;
    if(Ui_CurrentLimit()) flags |= ST_CURR_LIMIT;
    if(Pd_HasSource()) flags |= ST_SOURCE;
    uint16_t mv, ma;
    Pd_Contract(&mv, &ma);                                   // ohne Vertrag 0/0
    d[0] = (uint8_t)flags; d[1] = (uint8_t)(flags >> 8);
    d[2] = Pd_ContractPps();                                 // Vertragsart: 0 = Fest, 1 = PPS
    d[3] = (uint8_t)mv; d[4] = (uint8_t)(mv >> 8);           // Vertrag U mV
    d[5] = (uint8_t)ma; d[6] = (uint8_t)(ma >> 8);           // Vertrag I mA
    d[7] = (uint8_t)BleApp_Rssi();                           // BT-RSSI (i8), 0 = unbekannt
    return 8;
}

static void sendStatus(uint8_t ch)
{
    uint8_t d[8];
    Frame_SendCh(ch, FT_STATUS, d, buildStatus(ch, d));
}

static void sendCaps(uint8_t ch)
{
    uint8_t d[1 + 4 * 7];                                    // Anzahl, PDOs wie vom Netzteil gesendet
    uint32_t pdo[7];
    d[0] = Pd_SrcCaps(pdo);
    for(uint8_t i = 0; i < d[0]; i++)
        for(uint8_t k = 0; k < 4; k++) d[1 + 4 * i + k] = (uint8_t)(pdo[i] >> (8 * k));
    Frame_SendCh(ch, FT_SRC_CAPS, d, (uint8_t)(1 + 4 * d[0]));
}

static uint32_t ticks;                                       // 10-ms-Ticks seit dem Start
static volatile uint8_t statusNow;

void Proto_RequestStatus(void) { statusNow = 1; }

static void sendDebug(uint8_t ch)
{
    // 16 Byte Master + 16 Byte Slave (SCHNITTSTELLEN 2.2/4.3). "Freier RAM" ist hier der kleinste freie Stack-Abstand.
    uint8_t d[32] = {0};
    extern uint32_t _eusrstack;
    extern uint32_t _end;
    uint16_t stackSize = (uint16_t)((uint32_t)&_eusrstack - (uint32_t)&_end);
    uint16_t freeMin = (uint16_t)Stack_FreeMin();
    uint16_t used = (stackSize > freeMin) ? (uint16_t)(stackSize - freeMin) : 0;
    uint32_t secs = ticks / (1000 / POLL_MS);
    d[0] = (uint8_t)freeMin;  d[1] = (uint8_t)(freeMin >> 8);       // freier RAM u16 (hier: Stack)
    d[2] = (uint8_t)used;     d[3] = (uint8_t)(used >> 8);          // max. Stack u16
    d[4] = 0;                                                       // CPU-Last: noch nicht gemessen
    d[8] = (uint8_t)secs;  d[9] = (uint8_t)(secs >> 8); d[10] = (uint8_t)(secs >> 16); d[11] = (uint8_t)(secs >> 24);
    uint16_t retries = Pd_Retries();
    d[12] = (uint8_t)retries; d[13] = (uint8_t)(retries >> 8);     // PD-Wiederholungen
    Slave_Debug(&d[16]);
    Frame_SendCh(ch, FT_DEBUG, d, 32);
}

static uint8_t bootPending;                              // >0: Ticks bis zum Neustart in den Bootloader

static void handleFrame(uint8_t ch, uint8_t type, const uint8_t *d, uint8_t len)
{
    if(type != FT_CMD || len < 2) return;                    // nur CMD (Folgenummer, Befehl, Parameter) ist fuer den Master
    uint8_t seq = d[0], cmd = d[1];
    switch(cmd) {
        case C_GET_FULL_STATE:                               // reine Abfrage: ohne Autorisierung erlaubt (harmlos)
            sendAck(ch, seq, ACK_OK);
            sendStatus(ch);
            sendCaps(ch);
            Ui_RequestFullDisplay(ch);                       // dazu das ganze Display-Bild
            Keys_ResendState();                              // und den Tastenzustand
            Pd_LogRewind(ch);                                // und den gespeicherten PD-Mitschnitt
            break;
        case C_GET_DEBUG:
            sendAck(ch, seq, ACK_OK);
            sendDebug(ch);
            break;
        case C_SET_V: case C_SET_I: case C_OUTPUT_ON: case C_OUTPUT_OFF: case C_LAB_ENTER: case C_LAB_EXIT: case C_KEY: {
            // Steuerbefehle: erst Autorisierung, dann Funktion
            if(!authorized(ch)) { sendAck(ch, seq, ACK_NOT_AUTH); break; }
            uint8_t r = ACK_NOT_ALLOWED;
            uint16_t val = (len >= 4) ? (uint16_t)(d[2] | (d[3] << 8)) : 0;
            switch(cmd) {
                case C_SET_V:     r = (len >= 4) ? Lab_SetU(val) : ACK_LIMIT; break;
                case C_SET_I:     r = (len >= 4) ? Lab_SetI(val) : ACK_LIMIT; break;
                case C_LAB_ENTER: Lab_Enter(); r = ACK_OK; break;
                case C_LAB_EXIT:  Lab_Exit();  r = ACK_OK; break;
                case C_KEY:       r = (len >= 4 && d[2] < KEY_COUNT) ? Lab_Key(d[2], d[3] ? KIND_LONG : KIND_SHORT) : ACK_NOT_ALLOWED; break;
                case C_OUTPUT_ON:  r = Lab_Output(1); break;
                case C_OUTPUT_OFF: r = Lab_Output(0); break;
                default: break;
            }
            sendAck(ch, seq, r);
            Proto_RequestStatus();                                 // Labor-Flag/Sollwerte an die App
            break;
        }
        case C_MASTER_BOOT:                                  // Neustart in den USB-Bootloader (SCHNITTSTELLEN 4.7), nur USB
            if(ch != CH_USB) { sendAck(ch, seq, ACK_NOT_ALLOWED); break; }
            if(Lab_Active()) Lab_Exit();                     // Ausgang aus, Labormodus verlassen
            Lab_Output(0);
            sendAck(ch, seq, ACK_OK);
            Log_Text("Neustart in den USB-Bootloader");
            bootPending = 5;                                 // 50 ms: ACK und Log noch abschicken
            break;
        default:
            if(SlaveUpd_IsCmd(cmd)) { SlaveUpd_Cmd(ch, seq, cmd, d + 2, (uint8_t)(len - 2)); break; }   // ACK kommt aus slaveupd.c
            sendAck(ch, seq, ACK_NOT_ALLOWED);               // unbekannter Befehl
            break;
    }
}

// ---- Task: USB-Bytes auswerten, Lebenszeichen ----
static tmosTaskID taskId = INVALID_TASK_ID;
static uint8_t    lastStatus[2][8];
static uint16_t   sinceStatus[2];
static uint8_t    capsSent;                // zuletzt gemeldeter Stand der Source_Capabilities

static void statusKeepalive(uint8_t ch, uint8_t idx, uint8_t present)
{
    uint8_t d[8];
    uint8_t n = buildStatus(ch, d);
    if(!present) { sinceStatus[idx] = STATUS_PERIOD; return; }       // beim naechsten Verbinden sofort senden
    if(++sinceStatus[idx] >= STATUS_PERIOD || memcmp(d, lastStatus[idx], n) != 0) {
        memcpy(lastStatus[idx], d, n);
        sinceStatus[idx] = 0;
        Frame_SendCh(ch, FT_STATUS, d, n);
    }
}

static uint16_t processEvent(uint8_t task_id, uint16_t events)
{
    (void)task_id;
    if(events & EVT_POLL) {
        ticks++;
        if(bootPending && --bootPending == 0) {
            Leds_Off();                                             // der Bootloader steuert den Expander nicht
            R8_GLOB_RESET_KEEP = BOOT_KEEP_MAGIC;                   // Startcode des Bootloaders bleibt dann im Bootloader
            SYS_ResetExecute();
        }
        if((ticks & 1) == 0) Keys_Poll();                          // alle 20 ms die Tasten abfragen
        Slave_Poll10ms();                                          // Slave abfragen (zugleich dessen Watchdog)
        SlaveUpd_Tick10ms();                                       // Slave-Update: auf den Slave warten, ACK senden
        while(urxTail != urxHead) {
            uint8_t b = urx[urxTail];
            urxTail = (uint8_t)((urxTail + 1) & (URX_SIZE - 1));
            feed(&rxUsb, CH_USB, b);
        }
        if(urxHeld) {                                                    // Ring leer: wieder annehmen (Pruefung ohne USB-Interrupt)
            PFIC_DisableIRQ(USB_IRQn);
            if(urxFree() >= 64) { urxHeld = 0; UsbCdc_RxHold(0); }     // RxHold gibt den Interrupt wieder frei
            else PFIC_EnableIRQ(USB_IRQn);
        }
        Pd_Poll10ms();                                             // CC-Erkennung, PD-Meldungen
        Vps_Poll10ms();                                            // virtuelles Netzteil am Ausgangsport
        if(UsbCdc_Configured()) Pd_LogSend(CH_USB); else Pd_LogSkip(CH_USB);   // Mitschnitt: ein Eintrag je Tick
        if(BleApp_Connected())  Pd_LogSend(CH_BLE); else Pd_LogSkip(CH_BLE);
#ifdef PD_DEBUG
        if(Slave_Ready()) { Pd_LogSend(CH_DBG); PdDebug_Tick10ms(); }
#endif
        if(capsSent != Pd_CapsSeq()) {
            capsSent = Pd_CapsSeq();
#ifdef PD_DEBUG
            sendCaps(CH_DBG);
#endif
            if(UsbCdc_Configured()) sendCaps(CH_USB);
            if(BleApp_Connected())  sendCaps(CH_BLE);
            Proto_RequestStatus();
        }
        // STATUS bei Aenderung und als Lebenszeichen, je Weg mit dessen Autorisierung
        if(statusNow || (ticks % 100) == 0) {                        // einmal pro Sekunde und auf Anforderung pruefen
            statusNow = 0;
            statusKeepalive(CH_USB, 0, UsbCdc_Configured());
            statusKeepalive(CH_BLE, 1, BleApp_Connected());
        }
        return events ^ EVT_POLL;
    }
    return 0;
}

void Proto_Init(void)
{
    taskId = TaskReg(processEvent);
    tmos_start_reload_task(taskId, EVT_POLL, MS1_TO_SYSTEM_TIME(POLL_MS));
}
