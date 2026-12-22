// GATT-Dienst "PD-Board UART" nach dem Muster des Nordic UART Service (SCHNITTSTELLEN 4.1).
//   Dienst 01640001-432b-4cdc-825c-77bc63fb491c
//   RX     01640002-...  App -> Master, Write / Write Without Response
//   TX     01640003-...  Master -> App, Notify
// Beide Richtungen tragen den Bytestrom des App-Protokolls (Rahmen 0xA5 ..., SCHNITTSTELLEN 4.2).
#ifndef BLE_UART_H
#define BLE_UART_H
#include <stdint.h>

// 128-Bit-UUID, Byte-Reihenfolge wie BLE (little-endian), idx = 16-Bit-Kennung im ersten Block
#define PDB_UUID128(idx) { 0x1c, 0x49, 0xfb, 0x63, 0xbc, 0x77, 0x5c, 0x82, \
                           0xdc, 0x4c, 0x2b, 0x43, (uint8_t)((idx) & 0xFF), (uint8_t)((idx) >> 8), 0x64, 0x01 }
#define PDB_UUID_SERVICE 0x0001
#define PDB_UUID_RX      0x0002
#define PDB_UUID_TX      0x0003

typedef void (*BleUart_RxHandler)(uint16_t connHandle, const uint8_t *data, uint16_t len);

// Dienst beim GATT-Server anmelden. 0 = ok (bStatus_t)
uint8_t BleUart_AddService(BleUart_RxHandler onRx);
// Bytes an die App senden (Notify). Teilt in Stuecke zu (MTU - 3).
// Rueckgabe: Anzahl gesendeter Bytes (0, wenn Notify nicht eingeschaltet oder kein Puffer frei).
uint16_t BleUart_Send(uint16_t connHandle, uint16_t mtu, const uint8_t *data, uint16_t len);
// Genau ein Notify-Paket (len <= MTU - 3) senden. 0 = gesendet, sonst Fehlercode (kein Puffer frei, Warteschlange voll ...).
// Bei einem Fehler wurde nichts gesendet, der Aufrufer versucht es spaeter erneut.
uint8_t BleUart_NotifyChunk(uint16_t connHandle, const uint8_t *data, uint8_t len);
// 1, wenn die App Notify auf TX eingeschaltet hat
uint8_t BleUart_NotifyOn(uint16_t connHandle);

#endif
