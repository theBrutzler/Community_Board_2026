// Anzeige (firmware/CLAUDE.md "OLED"): oben gross U und I, darunter Leistung, Vertrag, Status, letztes Ereignis.
// Vertrag/Sollwert gibt es noch nicht (PD-Stack fehlt), die Zeilen zeigen Platzhalter.
// An die App geht der DISPLAY-Rahmen Format 2 "Werte" (SCHNITTSTELLEN 4.3, 18 Byte): genau die Werte, aus denen das Bild
// gebaut wird, zu Beginn jeder Display-Runde einmal erfasst (Schnappschuss `snap`); alle 8 Seiten werden aus diesem
// Schnappschuss gerendert. Die App zeichnet das Bild selbst nach (app/src/oled.ts).
// ACHTUNG: Jede Aenderung an renderPage() (Texte, Positionen, Werte) ist eine Aenderung von Format 2 -> Aenderungsanfrage.
#include "CONFIG.h"
#include "lateram.h"
#include "taskreg.h"
#include "oled.h"
#include "ina226.h"
#include "i2c_bus.h"
#include "frame.h"
#include "ble_app.h"
#include "usb_cdc.h"
#include "lab.h"
#include "pd_sink.h"
#include "slave.h"
#include "ui.h"
#include "proto.h"

#define EVT_MEAS        0x0001
#define EVT_PAGE        0x0002
#define EVT_ROUND       0x0004
#define MEAS_PERIOD_MS  100            // 10 Hz laut SCHNITTSTELLEN 4.3
#define OLED_EVERY      3              // Display nur jede 3. Messung (300 ms)
#define PAGE_GAP        8              // 625 us -> 5 ms zwischen zwei Seiten

static tmosTaskID taskId = INVALID_TASK_ID;
LATE_RAM static uint8_t pageBuf[OLED_W];
static uint32_t   pageHash[OLED_PAGES];
static uint8_t    oledDirty = 0xFF;    // Seiten, die noch ins OLED muessen
static uint8_t    nextPage;
static uint8_t    oledOk, inaOk;
static InaMeas    meas;
static int8_t     lastInaErr;
static uint8_t    measTick;
static uint8_t    inaFails;
static uint8_t    curLimit;            // eingestellter Strom erreicht (LED CL, STATUS-Bit "Strombegrenzung aktiv")
#define CL_HYST_MA 50                  // erst darunter wieder aus, sonst flackert die Anzeige an der Schwelle

// nach jeder Messung: nur im Labormodus bei eingeschaltetem Ausgang
static void updateCurLimit(void)
{
    int32_t set = Lab_ISet();
    uint8_t now = 0;
    if(set && Slave_OutputOn() && inaOk) now = (meas.ma >= (curLimit ? set - CL_HYST_MA : set));
    if(now != curLimit) { curLimit = now; Proto_RequestStatus(); }
}

uint8_t Ui_CurrentLimit(void) { return curLimit; }

// Schnappschuss der angezeigten Werte (Beginn der Display-Runde) = Inhalt des DISPLAY-Rahmens Format 2
#define DS_INA   0x01
#define DS_LAB   0x02
#define DS_BLE   0x04
#define DS_AUTH  0x08
#define DS_USB   0x10
#define DS_OUT   0x20
static struct {
    uint8_t  st;
    uint16_t mv;
    int16_t  ma;
    uint32_t mw;
    uint16_t uset, iset;
    int8_t   rssi, inaErr;
    uint16_t i2cErr;
    uint16_t cv, ca;               // Vertrag am Eingang (nur OLED, nicht im DISPLAY-Rahmen)
    uint8_t  cpps, cok;
} snap;
#define DISP_LEN 23
LATE_RAM static uint8_t lastSent[2][DISP_LEN];         // zuletzt gesendeter Rahmen je Weg: [0] USB, [1] BLE
static uint8_t    sendForce = 0x03;              // Bit 0 USB, Bit 1 BLE: naechste Runde auf jeden Fall senden

static void takeSnap(void)
{
    snap.st = (uint8_t)((inaOk ? DS_INA : 0) | (Lab_Active() ? DS_LAB : 0) | (BleApp_Connected() ? DS_BLE : 0) |
                        (BleApp_Authorized() ? DS_AUTH : 0) | (UsbCdc_Configured() ? DS_USB : 0) | (Slave_OutputOn() ? DS_OUT : 0));
    snap.mv = meas.mv;
    snap.ma = (int16_t)(meas.ma > 32767 ? 32767 : (meas.ma < -32767 ? -32767 : meas.ma));
    snap.mw = meas.mw;
    snap.uset = Lab_USet();
    snap.iset = Lab_ISet();
    snap.rssi = BleApp_Rssi();
    snap.cok = Pd_Contract(&snap.cv, &snap.ca); snap.cpps = Pd_ContractPps();
    snap.inaErr = lastInaErr;
    snap.i2cErr = i2c_error_count;
}

static void buildFrame(uint8_t *d)
{
    d[0] = 2;                                                  // Format 2 = Werte
    d[1] = snap.st;
    d[2] = (uint8_t)snap.mv;            d[3] = (uint8_t)(snap.mv >> 8);
    d[4] = (uint8_t)snap.ma;            d[5] = (uint8_t)((uint16_t)snap.ma >> 8);
    d[6] = (uint8_t)snap.mw;            d[7] = (uint8_t)(snap.mw >> 8);
    d[8] = (uint8_t)(snap.mw >> 16);    d[9] = (uint8_t)(snap.mw >> 24);
    d[10] = (uint8_t)snap.uset;         d[11] = (uint8_t)(snap.uset >> 8);
    d[12] = (uint8_t)snap.iset;         d[13] = (uint8_t)(snap.iset >> 8);
    d[14] = (uint8_t)snap.rssi;
    d[15] = (uint8_t)snap.inaErr;
    d[16] = (uint8_t)snap.i2cErr;       d[17] = (uint8_t)(snap.i2cErr >> 8);
    d[18] = (uint8_t)snap.cv;           d[19] = (uint8_t)(snap.cv >> 8);        // Vertrag am Eingang (04.12. + 11.12.2026)
    d[20] = (uint8_t)snap.ca;           d[21] = (uint8_t)(snap.ca >> 8);
    d[22] = snap.cok ? (snap.cpps ? 2 : 1) : 0;
}

// Am Ende der Display-Runde: Rahmen je Weg senden, wenn er sich geaendert hat oder erzwungen ist.
// Passt er nicht in den Sendepuffer, bleibt er offen und wird in der naechsten Runde erneut versucht.
static void sendDisplay(void)
{
    uint8_t d[DISP_LEN];
    buildFrame(d);
    uint8_t active[2] = {UsbCdc_Configured(), BleApp_Connected()};
    for(uint8_t c = 0; c < 2; c++) {
        uint8_t bit = (uint8_t)(1u << c);
        if(!active[c]) { sendForce |= bit; continue; }        // niemand da: nach dem Verbinden auf jeden Fall senden
        uint8_t same = !(sendForce & bit);
        for(uint8_t i = 0; same && i < DISP_LEN; i++) if(d[i] != lastSent[c][i]) same = 0;
        if(same) continue;
        if(Frame_SendCh(c ? CH_BLE : CH_USB, FT_DISPLAY, d, DISP_LEN) == 0) {
            for(uint8_t i = 0; i < DISP_LEN; i++) lastSent[c][i] = d[i];
            sendForce &= (uint8_t)~bit;
        }
    }
}

// Diagnose fuers Scan-Log
volatile uint8_t  ui_oled_ok;          // OLED zuletzt erfolgreich beschrieben
volatile uint16_t ui_oled_init_fail, ui_oled_page_fail;
volatile int8_t   ui_oled_last_err;

// "12.34" aus Wert in Tausendsteln, dec Nachkommastellen (1..3)
static char *fmtMilli(char *p, int32_t milli, uint8_t dec)
{
    if(milli < 0) { *p++ = '-'; milli = -milli; }
    uint32_t ip = (uint32_t)milli / 1000, fp = (uint32_t)milli % 1000;
    char tmp[10]; uint8_t n = 0;
    do { tmp[n++] = (char)('0' + ip % 10); ip /= 10; } while(ip);
    while(n) *p++ = tmp[--n];
    *p++ = '.';
    static const uint16_t div[] = {100, 10, 1};
    for(uint8_t i = 0; i < dec; i++) *p++ = (char)('0' + (fp / div[i]) % 10);
    *p = 0;
    return p;
}

static char *cat(char *p, const char *s) { while(*s) *p++ = *s++; *p = 0; return p; }

static char *fmtInt(char *p, int32_t v)
{
    char tmp[11]; uint8_t n = 0;
    uint32_t u = (v < 0) ? (uint32_t)(-v) : (uint32_t)v;
    if(v < 0) *p++ = '-';
    do { tmp[n++] = (char)('0' + u % 10); u /= 10; } while(u);
    while(n) *p++ = tmp[--n];
    *p = 0;
    return p;
}

static void renderPage(uint8_t page)
{
    char line[20], *p = line;
    uint8_t ina = snap.st & DS_INA;
    Oled_Clear(pageBuf);
    switch(page) {
        case 0: case 1:                                    // Spannung gross
            if(ina) { p = fmtMilli(p, snap.mv, 2); cat(p, "V"); } else cat(p, "--.--V");
            Oled_TextBig(pageBuf, 0, line, page & 1);
            break;
        case 2: case 3:                                    // Strom gross
            if(ina) { p = fmtMilli(p, snap.ma, 3); cat(p, "A"); } else cat(p, "-.---A");
            Oled_TextBig(pageBuf, 0, line, page & 1);
            break;
        case 4:
            p = cat(p, "P ");
            if(ina) { p = fmtMilli(p, (int32_t)snap.mw, 2); cat(p, " W"); } else cat(p, "--");
            Oled_Text(pageBuf, 0, line);
            break;
        case 5:
            if(snap.st & DS_LAB) {                             // "LABOR 12.3V 1.5A"
                p = cat(p, "LABOR ");
                p = fmtMilli(p, snap.uset, 1); p = cat(p, "V ");
                p = fmtMilli(p, snap.iset, 1); cat(p, "A");
                Oled_Text(pageBuf, 0, line);
            } else {
                if(snap.cok) {                                 // "Fest 9.0V 2.0A" / "PPS 9.0V 2.0A"
                    p = cat(p, snap.cpps ? "PPS " : "Fest ");
                    p = fmtMilli(p, snap.cv, 1); p = cat(p, "V ");
                    p = fmtMilli(p, snap.ca, 1); cat(p, "A");
                    Oled_Text(pageBuf, 0, line);
                } else Oled_Text(pageBuf, 0, "Vertrag: --");
            }
            break;
        case 6:
            if((snap.st & DS_BLE) && !(snap.st & DS_AUTH)) {
                cat(p, "BT: U- druecken!");                      // neue Verbindung wartet auf die Bestaetigung am Board
            } else {
                p = cat(p, "BT ");
                if(snap.st & DS_BLE) { p = fmtInt(p, snap.rssi); } else p = cat(p, "aus");
                p = cat(p, " USB ");
                cat(p, (snap.st & DS_USB) ? "an" : "aus");
            }
            Oled_Text(pageBuf, 0, line);
            break;
        case 7:
            if(!ina) { p = cat(p, "INA Fehler "); fmtInt(p, snap.inaErr); }
            else if(snap.i2cErr) { p = cat(p, "I2C-Fehler "); fmtInt(p, snap.i2cErr); }
            else if(snap.st & DS_OUT) cat(p, "AUSGANG AN");
            else cat(p, "bereit");
            Oled_Text(pageBuf, 0, line);
            break;
    }
    // Nur bei geaenderter Seite ins OLED
    uint32_t h = 2166136261u;                                  // FNV-1a ueber die 128 Bytes
    for(uint8_t i = 0; i < OLED_W; i++) h = (h ^ pageBuf[i]) * 16777619u;
    uint8_t bit = (uint8_t)(1u << page);
    if(h != pageHash[page]) { pageHash[page] = h; oledDirty |= bit; }
    if(oledOk && (oledDirty & bit)) {
        if(Oled_WritePage(page, pageBuf) == 0) oledDirty &= (uint8_t)~bit; else { oledOk = 0; ui_oled_page_fail++; ui_oled_last_err = i2c_last_error; }
    }
}

uint8_t Ui_InaReady(void) { return inaOk; }

// Auf GET_FULL_STATE: DISPLAY-Rahmen an diesen Weg (CH_USB oder CH_BLE) auf jeden Fall senden, Runde sofort starten
void Ui_RequestFullDisplay(uint8_t ch)
{
    if(ch & CH_USB) sendForce |= 0x01;
    if(ch & CH_BLE) sendForce |= 0x02;
    if(taskId != INVALID_TASK_ID) tmos_set_event(taskId, EVT_ROUND);
}

static void sendMeas(void)
{
    // MEAS (SCHNITTSTELLEN 4.3): U mV u16, I mA u16, U_soll mV u16, I_soll mA u16 (Sollwerte noch 0)
    uint16_t ma = (meas.ma < 0) ? 0 : (meas.ma > 65535 ? 65535 : (uint16_t)meas.ma);
    uint16_t us = Lab_USet(), is = Lab_ISet();               // Sollwerte, 0 ausserhalb des Labormodus
    uint8_t d[8] = {(uint8_t)meas.mv, (uint8_t)(meas.mv >> 8), (uint8_t)ma, (uint8_t)(ma >> 8),
                    (uint8_t)us, (uint8_t)(us >> 8), (uint8_t)is, (uint8_t)(is >> 8)};
    Frame_Send(FT_MEAS, d, sizeof(d));
}

static uint16_t processEvent(uint8_t task_id, uint16_t events)
{
    (void)task_id;
    if(events & EVT_MEAS) {
        if(!inaOk) {
            int r = Ina226_Init();
            inaOk = (r == 0);
            if(r) lastInaErr = (int8_t)r;
        }
        if(inaOk) {
            int r = Ina226_Read(&meas);
            if(r) {
                lastInaErr = (int8_t)r;
                if(++inaFails >= 5) inaOk = 0;                   // erst nach 5 Fehlern in Folge als Fehler anzeigen (letzte Werte bleiben stehen)
            } else {
                inaFails = 0;
                sendMeas();
            }
        }
        updateCurLimit();
        if(!oledOk) {
            oledOk = (Oled_Init() == 0);
            if(oledOk) oledDirty = 0xFF;                         // frisch initialisiert: alle Seiten neu ins OLED
            else { ui_oled_init_fail++; ui_oled_last_err = i2c_last_error; }
        }
        ui_oled_ok = oledOk;
        if(nextPage >= OLED_PAGES && (++measTick % OLED_EVERY) == 0) {   // neue Runde nur, wenn die letzte fertig ist
            nextPage = 0;
            tmos_set_event(taskId, EVT_PAGE);                   // auch ohne OLED: das Bild geht trotzdem an die App
        }
        return events ^ EVT_MEAS;
    }
    if(events & EVT_ROUND) {                                    // Runde sofort starten (GET_FULL_STATE, Wiederholung)
        if(nextPage >= OLED_PAGES) { nextPage = 0; tmos_set_event(taskId, EVT_PAGE); }
        return events ^ EVT_ROUND;
    }
    if(events & EVT_PAGE) {
        if(nextPage < OLED_PAGES) {
            if(nextPage == 0) takeSnap();                       // alle Seiten und der Rahmen aus demselben Augenblick
            renderPage(nextPage++);
            if(nextPage < OLED_PAGES) tmos_start_task(taskId, EVT_PAGE, PAGE_GAP);
#ifndef NO_DISPFRAMES
            else sendDisplay();
#endif
        } else {
            nextPage = OLED_PAGES;
        }
        return events ^ EVT_PAGE;
    }
    return 0;
}

void Ui_Init(void)
{
    nextPage = OLED_PAGES;
    taskId = TaskReg(processEvent);
    tmos_start_reload_task(taskId, EVT_MEAS, MS1_TO_SYSTEM_TIME(MEAS_PERIOD_MS));
}
