#ifndef UI_H
#define UI_H
#include <stdint.h>
// TMOS-Task Anzeige: INA226 alle 250 ms lesen, MEAS-Rahmen senden, OLED in Haeppchen (eine Seite pro 5 ms) aktualisieren.
void Ui_Init(void);
// Diagnose (Scan-Log): OLED-Zustand und Fehlerzaehler
extern volatile uint8_t  ui_oled_ok;
extern volatile uint16_t ui_oled_init_fail, ui_oled_page_fail;
extern volatile int8_t   ui_oled_last_err;
// DISPLAY-Rahmen (Format 2, Werte) an einen Weg auf jeden Fall senden: ch = CH_USB oder CH_BLE (aus frame.h)
void Ui_RequestFullDisplay(uint8_t ch);
uint8_t Ui_InaReady(void);          // INA226 konfiguriert (Hardware-Schutz scharf)
uint8_t Ui_CurrentLimit(void);      // eingestellter Strom erreicht
#endif
