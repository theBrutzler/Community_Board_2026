// Labormodus (Zustand) und Tastenfunktion, fuer die echten Tasten und fuer CMD KEY der App gleichermassen.
// Stand: Ausgang ueber den Slave-Controller (Lastschalter), noch ohne PD: durchgeschaltet wird, was am Eingang anliegt (z. B. 5 V).
// Sollwerte sind noch reiner Zustand und werden an die App gemeldet.
#ifndef LAB_H
#define LAB_H
#include <stdint.h>

// Tasten (Bit-Nummer, wie im KEY-Rahmen und in CMD KEY): SCHNITTSTELLEN 4.5
#define KEY_VPLUS   0
#define KEY_VMINUS  1
#define KEY_IPLUS   2
#define KEY_IMINUS  3
#define KEY_LAB     4      // LABOR-Taste (BTN_OUT)
#define KEY_COUNT   5
// Art des Drucks
#define KIND_SHORT  0      // kurzer Druck bzw. ein Schritt (Auto-Repeat)
#define KIND_LONG   1      // langer Druck (>= 1 s)

uint8_t  Lab_Active(void);
uint16_t Lab_USet(void);            // mV, 0 ausserhalb des Labormodus
uint16_t Lab_ISet(void);            // mA, 0 ausserhalb des Labormodus
void     Lab_Enter(void);
void     Lab_Exit(void);
// Setzt einen Sollwert ueber die App (CMD SET_V / SET_I). Rueckgabe: ACK-Ergebnis (0 ok, 1 Grenze, 2 nicht erlaubt)
uint8_t  Lab_SetU(uint16_t mv);
uint8_t  Lab_SetI(uint16_t ma);
// Taste ausfuehren (echte Taste oder CMD KEY). Rueckgabe: ACK-Ergebnis (0 ok, 1 Grenze erreicht, 2 nicht erlaubt)
uint8_t  Lab_Key(uint8_t key, uint8_t kind);
// Ausgang ein/aus ueber den Slave (CMD OUTPUT_ON/OFF der App und LABOR-Taste kurz). Rueckgabe: ACK-Ergebnis
uint8_t  Lab_Output(uint8_t on);

#endif
