// TMOS-Tasks anmelden und Fehlschlaege zaehlen. TMOS_ProcessEventRegister liefert 0xFF, wenn kein Platz mehr ist
// (01.12.2026 am Board: der 7. Task, die Anzeige, lief deshalb nie an). Alles Weitere in der Firmware bitte darueber anmelden.
#ifndef TASKREG_H
#define TASKREG_H
#include "CONFIG.h"
tmosTaskID TaskReg(pTaskEventHandlerFn fn);
extern volatile uint8_t task_reg_ok, task_reg_failed;
#endif
