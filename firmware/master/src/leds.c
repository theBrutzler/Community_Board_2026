#include "CONFIG.h"
#include "taskreg.h"
#include "HAL.h"
#include "board.h"
#include "xl9535.h"
#include "slave.h"
#include "lab.h"
#include "ui.h"
#include "leds.h"

#define EVT_LEDS     0x0001
#define PERIOD_MS    50
#define REFRESH      40            // alle 2 s auch ohne Aenderung schreiben (falls der Expander neu gestartet ist)
#define L_STATUS     0x01          // interne Marke; die anderen Bits wie in Port 1

static uint8_t inited, shown, age;

static uint8_t wanted(void)
{
    uint8_t w = 0;
    if(Ui_InaReady() && Slave_Ready() && !Slave_Watchdog()) w |= L_STATUS;
    if(Slave_OutputOn())  w |= XL_P1_LED_OUT;
    if(Lab_Active())      w |= XL_P1_LED_LAB;
    if(Ui_CurrentLimit()) w |= XL_P1_LED_CL;
    return w;
}

static uint8_t apply(uint8_t w)    // 1 = geschrieben
{
    if(Xl9535_Leds(w & XL_P1_LED_MASK)) return 0;            // alle drei in einem Zug, kein Zwischenzustand
    return Xl9535_StatusLed(w & L_STATUS) == 0;
}

static uint16_t processEvent(tmosTaskID task_id, uint16_t events)
{
    (void)task_id;
    if(events & EVT_LEDS) {
        if(!inited) { inited = (Xl9535_Init() == 0); shown = 0xFF; }    // Expander (noch) nicht bereit: erneut versuchen
        if(inited) {
            uint8_t w = wanted();
            if(w != shown || ++age >= REFRESH) {
                uint8_t ok = apply(w);
                shown = ok ? w : 0xFF;
                if(!ok) inited = 0;
                age = 0;
            }
        }
        return events ^ EVT_LEDS;
    }
    return 0;
}

void Leds_Off(void)
{
    apply(0);
    shown = 0;
}

void Leds_Init(void)
{
    I2cMaster_Init();
    inited = (Xl9535_Init() == 0);
    shown = 0xFF;
    tmos_start_reload_task(TaskReg(processEvent), EVT_LEDS, MS1_TO_SYSTEM_TIME(PERIOD_MS));
}
