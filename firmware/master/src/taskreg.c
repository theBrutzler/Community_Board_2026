#include "taskreg.h"

volatile uint8_t task_reg_ok, task_reg_failed;

tmosTaskID TaskReg(pTaskEventHandlerFn fn)
{
    tmosTaskID id = TMOS_ProcessEventRegister(fn);
    if(id == INVALID_TASK_ID) task_reg_failed++; else task_reg_ok++;
    return id;
}
