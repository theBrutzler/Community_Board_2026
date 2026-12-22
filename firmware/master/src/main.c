// Master-Firmware (CH572D), Stand: BLE-UART-Dienst (Echo-Test), Status-LEDs am Expander, I2C-Scan + USB-CDC-Log, OLED mit INA226-Messwerten
#include <string.h>
#include "CONFIG.h"
#include "lateram.h"
#include "HAL.h"
#include "board.h"
#include "ble_app.h"
#include "leds.h"
#include "usb_cdc.h"
#include "scan.h"
#include "proto.h"
#include "ui.h"
#include "pd_sink.h"
#include "stage.h"
#ifndef NO_TAMA
#include "tama/tama_port.h"
#endif

// BLE-Heap. Liegt im Overlay .blebuf (Link.ld) zusammen mit den Tamaguino-Variablen; NOBITS-Abschnitt
// (das "#" beendet die von GCC angehaengten Abschnittsflags), wird nicht vom Startcode geloescht, daher memset in main().
__attribute__((aligned(4), section(".blebuf,\"aw\",@nobits#"))) uint32_t MEM_BUF[BLE_MEMHEAP_SIZE / 4];

#if(defined(BLE_MAC)) && (BLE_MAC == TRUE)
const uint8_t MacAddr[6] = {0x84, 0xC2, 0xE4, 0x03, 0x02, 0x02};
#endif

__HIGH_CODE
__attribute__((noinline))
void Main_Circulation()
{
    while(1) {
        TMOS_SystemProcess();
    }
}

// BLE-Heap-Hochwassermarke (Diagnose, Scan-Log): MEM_BUF startet mit 0; das hoechste Wort != 0 zeigt, bis wohin der
// Stack der BLE-Bibliothek den Heap je benutzt hat (Schaetzung: Daten, die zufaellig 0 sind, zaehlen nicht mit).
uint16_t BleHeap_HighWater(void)
{
    uint16_t n = sizeof(MEM_BUF) / 4;
    while(n && MEM_BUF[n - 1] == 0) n--;
    return (uint16_t)(n * 4);
}
uint16_t BleHeap_Size(void) { return sizeof(MEM_BUF); }

extern uint32_t _initcode_lma[], _initcode_vma[], _initcode_vend[], _lateram_start[], _lateram_end[];

void LateRam_LoadInit(void)
{
    const uint32_t *s = _initcode_lma;
    for(uint32_t *d = _initcode_vma; d < _initcode_vend; ) *d++ = *s++;
    __asm__ volatile("fence.i" ::: "memory");
}

void LateRam_Clear(void)
{
    for(uint32_t *d = _lateram_start; d < _lateram_end; ) *d++ = 0;
}

int main(void)
{
    Stack_Paint();                               // Diagnose: Stack-Verbrauch messen (Scan-Log)
    LateRam_LoadInit();                          // Startfunktionen ins RAM (lateram.h), vor SetSysClock
    FlashLock();                                 // wie WCH-Beispiel (SDK 25.11.2026): Flash-Schreibschutz
    R16_PIN_ALTERNATE &= ~RB_PIN_DEBUG_EN;       // Debug-Pins frei: PA0/PA1 sind USB
    HSECFG_Capacitance(HSECap_18p);              // TODO Hardware: Lastkapazitaet des 32-MHz-Quarzes pruefen
    SetSysClock(CLK_SOURCE_HSE_PLL_100MHz);
#ifndef NO_TAMA
    // Tamaguino statt Labornetzteil-Firmware (ohne BLE), wenn die Marke gesetzt ist: V+ und V- gleichzeitig
    // im Betrieb (keys.c) oder Neustart im Spiel. Keine Tastenabfrage beim Start mehr (PA8 hing frueher am I2C).
    if(R8_GLOB_RESET_KEEP == TAMA_KEEP_MAGIC) {
        R8_GLOB_RESET_KEEP = 0;                  // Marke vom Tamaguino-Neustart verbrauchen
        Tamaguino_Run();                         // kehrt nie zurueck
    }
#endif
    memset(MEM_BUF, 0, sizeof(MEM_BUF));          // wie zuvor als .bss: BLE-Heap geloescht uebergeben
    CH57x_BLEInit();
    HAL_Init();
    LateRam_Clear();                             // ab hier keine Startfunktionen mehr: Bereich gehoert den LATE_RAM-Puffern
    GAPRole_PeripheralInit();
    BleApp_Init();
    Leds_Init();            // startet auch den I2C-Bus
#ifndef NO_PROTO
    UsbCdc_Init(Proto_UsbRx);   // Empfang vom PC (CMD-Rahmen), ausgewertet in proto.c
    Proto_Init();
#else
    UsbCdc_Init(0);             // Diagnose-Variante ohne App-Protokoll
#endif
    Scan_Init();
    Ui_Init();              // OLED + INA226
    Pd_Init();              // PD-Senke am Eingang (Empfang im Komparator-Interrupt)
    Main_Circulation();
}
