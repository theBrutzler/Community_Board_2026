// USB-CDC-ACM-Geraet (virtueller COM-Port) an der Eingangsbuchse (PA0/PA1).
// Windows bindet usbser.sys automatisch. Web Serial in Chrome kann den Port oeffnen.
#ifndef USB_CDC_H
#define USB_CDC_H
#include <stdint.h>

// TODO Entwurf: VID/PID. 0x1209/0x0001 ist die pid.codes-Test-PID (nur fuer Entwicklung).
// Eigene PID bei pid.codes beantragen oder mit dem Projektinhaber klaeren, dann in SCHNITTSTELLEN eintragen.
#define USB_VID 0x1209
#define USB_PID 0x0001

typedef void (*UsbCdc_RxHandler)(const uint8_t *data, uint8_t len);   // laeuft im USB-Interrupt!

void     UsbCdc_Init(UsbCdc_RxHandler onRx);
uint8_t  UsbCdc_Configured(void);            // Host hat konfiguriert (Treiber geladen)
uint16_t UsbCdc_Free(void);                  // freier Platz im Sendepuffer
uint16_t UsbCdc_Write(const uint8_t *data, uint16_t len);   // in den Sendepuffer, Rueckgabe: uebernommene Bytes
// Empfang anhalten (1: EP2 OUT antwortet NAK, der Host wartet) / fortsetzen (0). Kein Byte geht verloren.
void     UsbCdc_RxHold(uint8_t hold);

#endif
