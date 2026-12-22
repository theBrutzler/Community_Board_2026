// BLE-Peripheral des Masters: Werbung, eine Verbindung, UART-Dienst (ble_uart.h), RSSI.
// Kein Pairing/Bonding: Autorisierung spaeter per Tastendruck am Board (SCHNITTSTELLEN 4.4).
#ifndef BLE_APP_H
#define BLE_APP_H
#include <stdint.h>

void     BleApp_Init(void);                              // nach GAPRole_PeripheralInit() aufrufen
uint8_t  BleApp_Connected(void);
int8_t   BleApp_Rssi(void);                              // letzter Wert in dBm, 0 = unbekannt
// Ganzen Rahmen (Kopf 3 Byte, Nutzdaten, CRC) an die App senden. Er wird komplett in den Sendepuffer gelegt oder, wenn dort
// nicht genug Platz ist (oder die App Notify nicht eingeschaltet hat), als Ganzes verworfen: Es werden nie Teile gesendet.
// Gesendet wird in Stuecken (MTU - 3, hoechstens 20 Byte) aus dem TMOS-Task, ein Stueck erst, wenn der Stack wieder Platz hat.
// 0 = eingereiht, -1 = verworfen.
int      BleApp_SendFrame(const uint8_t *head3, const uint8_t *payload, uint8_t len, uint8_t crc);
uint8_t  BleApp_Authorized(void);                        // 1, wenn die aktuelle Verbindung am Board bestaetigt wurde
void     BleApp_Authorize(void);                         // Verbindung autorisieren (Taste am Board), gilt bis zum Verbindungsende
uint16_t BleApp_FramesDropped(void);                     // Zaehler verworfener Rahmen seit dem Start

#endif
