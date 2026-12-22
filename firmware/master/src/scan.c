#include "CONFIG.h"
#include "taskreg.h"
#include "board.h"
#include "i2c_bus.h"
#include "frame.h"
#include "ble_app.h"
#include "usb_cdc.h"
#include "scan.h"
#include "ui.h"
#include "stage.h"

#define SCAN_EVT        0x0001
#define SCAN_STEP_EVT   0x0002
#define SCAN_PERIOD_MS  5000

static tmosTaskID taskId = INVALID_TASK_ID;
extern uint16_t BleHeap_HighWater(void), BleHeap_Size(void);   // main.c
static uint32_t   runs;

// Erwartete Teilnehmer (SCHNITTSTELLEN 2.1)
static const struct { uint8_t addr; const char *name; } known[] = {
    {0x20, "XL9535"}, {0x30, "Slave"}, {0x3C, "OLED"}, {0x40, "INA226"},
};

static const char *nameOf(uint8_t a)
{
    for(uint8_t i = 0; i < sizeof(known) / sizeof(known[0]); i++)
        if(known[i].addr == a) return known[i].name;
    return 0;
}

// Scan in Haeppchen: je TMOS-Ereignis nur SCAN_STEP Adressen, damit ein haengender Bus den Scheduler nie lange blockiert
#define SCAN_STEP 8
static uint8_t found[16], nf, nextAddr;

static void report(void)
{
    LogLine *l = Ll_Begin();
    Ll_Str(l, "I2C-Scan #"); Ll_Dec(l, (int32_t)runs);
    { extern uint16_t slave_bad_reads; Ll_Str(l, " [Slave-Fehlantworten "); Ll_Dec(l, slave_bad_reads); Ll_Str(l, "]"); }
    Ll_Str(l, ": "); Ll_Dec(l, nf); Ll_Str(l, " Geraet(e):");
    for(uint8_t i = 0; i < nf; i++) {
        Ll_Str(l, " "); Ll_Hex8(l, found[i]);
        const char *n = nameOf(found[i]);
        if(n) { Ll_Str(l, " "); Ll_Str(l, n); }
        if(i + 1 < nf) Ll_Str(l, ",");
    }
    Ll_Send(l);

    // Fehlende erwartete Teilnehmer, Status
    Ll_Init(l);
    Ll_Str(l, "fehlt:");
    uint8_t missing = 0;
    for(uint8_t k = 0; k < sizeof(known) / sizeof(known[0]); k++) {
        uint8_t ok = 0;
        for(uint8_t i = 0; i < nf; i++) if(found[i] == known[k].addr) ok = 1;
        if(!ok) { Ll_Str(l, " "); Ll_Hex8(l, known[k].addr); Ll_Str(l, " "); Ll_Str(l, known[k].name); missing++; }
    }
    if(!missing) Ll_Str(l, " nichts");
    Ll_Str(l, " | BLE "); Ll_Str(l, BleApp_Connected() ? "verbunden" : "aus");
    if(BleApp_Connected()) { Ll_Str(l, " RSSI "); Ll_Dec(l, BleApp_Rssi()); Ll_Str(l, " dBm"); }
    Ll_Str(l, " | I2C-Fehler "); Ll_Dec(l, i2c_error_count);
    if(i2c_recover_count) { Ll_Str(l, " (Bus befreit "); Ll_Dec(l, i2c_recover_count); Ll_Str(l, "x)"); }
    Ll_Str(l, " | Stack frei min "); Ll_Dec(l, (int32_t)Stack_FreeMin()); Ll_Str(l, " B");
    Ll_Str(l, " | BLE-Heap "); Ll_Dec(l, BleHeap_HighWater()); Ll_Str(l, "/"); Ll_Dec(l, BleHeap_Size());
    if(BleApp_FramesDropped()) { Ll_Str(l, " | BLE verworfen "); Ll_Dec(l, BleApp_FramesDropped()); }
    Ll_Send(l);
    // OLED-Zustand und Tasks: nur beim ersten Lauf oder wenn etwas nicht stimmt
    if(runs == 1 || !ui_oled_ok || ui_oled_init_fail || ui_oled_page_fail || task_reg_failed) {
        Ll_Init(l);
        Ll_Str(l, "OLED "); Ll_Str(l, ui_oled_ok ? "ok" : "AUS");
        Ll_Str(l, " | Init-Fehler "); Ll_Dec(l, ui_oled_init_fail);
        Ll_Str(l, " | Seiten-Fehler "); Ll_Dec(l, ui_oled_page_fail);
        Ll_Str(l, " | letzter Code "); Ll_Dec(l, ui_oled_last_err);
        Ll_Str(l, " | Tasks angemeldet "); Ll_Dec(l, task_reg_ok);
        if(task_reg_failed) { Ll_Str(l, " FEHLGESCHLAGEN "); Ll_Dec(l, task_reg_failed); }
        Ll_Send(l);
    }
    if(nf < 3) {                                                 // nur bei Fehlern: Buszustand
        Ll_Init(l);
        Ll_Str(l, "I2C-Pegel (SCL/SDA, 1 = frei): Start ");
        Ll_Dec(l, i2c_pins_boot & 1); Ll_Str(l, "/"); Ll_Dec(l, (i2c_pins_boot >> 1) & 1);
        Ll_Str(l, ", nach Befreiung "); Ll_Dec(l, i2c_pins_after & 1); Ll_Str(l, "/"); Ll_Dec(l, (i2c_pins_after >> 1) & 1);
        Ll_Str(l, ", letzter Fehlercode "); Ll_Dec(l, i2c_last_error);
        Ll_Send(l);
    }
}

static uint16_t processEvent(uint8_t task_id, uint16_t events)
{
    (void)task_id;
    if(events & SCAN_EVT) {
        if(runs == 0) Log_Text("PD-Board Master gestartet");
        runs++;
        nf = 0; nextAddr = 0x08;
        tmos_set_event(taskId, SCAN_STEP_EVT);
        return events ^ SCAN_EVT;
    }
    if(events & SCAN_STEP_EVT) {
        for(uint8_t k = 0; k < SCAN_STEP && nextAddr <= 0x77; k++, nextAddr++) {
            if(I2cBus_Probe(nextAddr) && nf < sizeof(found)) found[nf++] = nextAddr;
        }
        if(nextAddr <= 0x77) tmos_set_event(taskId, SCAN_STEP_EVT);      // weiter im naechsten Ereignis
        else report();
        return events ^ SCAN_STEP_EVT;
    }
    return 0;
}

void Scan_Init(void)
{
    taskId = TaskReg(processEvent);
    tmos_start_reload_task(taskId, SCAN_EVT, MS1_TO_SYSTEM_TIME(SCAN_PERIOD_MS));
}
