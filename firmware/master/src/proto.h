// App-Protokoll auf dem Master (SCHNITTSTELLEN 4): Befehle der App (CMD) empfangen, mit ACK beantworten, STATUS,
// SRC_CAPS und DEBUG senden. Gleicher Bytestrom ueber USB-CDC und BLE, je Weg ein eigener Rahmenempfaenger.
// PD: Netzteil, Vertrag, Source_Capabilities und Mitschnitt kommen von pd_sink.c. Steuerbefehle ueber BLE ohne
// Autorisierung werden mit "nicht autorisiert" (3) beantwortet.
#ifndef PROTO_H
#define PROTO_H
#include <stdint.h>

// STATUS-Flags (SCHNITTSTELLEN 4.3, Reihenfolge wie in der Auflistung)
#define ST_SOURCE      (1u << 0)   // Netzteil da
#define ST_DEVICE      (1u << 1)   // Geraet da
#define ST_CABLE_5A    (1u << 2)
#define ST_OUTPUT_ON   (1u << 3)
#define ST_LAB         (1u << 4)   // Labormodus
#define ST_CURR_LIMIT  (1u << 5)
#define ST_AUTHORIZED  (1u << 6)

// ACK-Ergebnisse
#define ACK_OK            0
#define ACK_LIMIT         1
#define ACK_NOT_ALLOWED   2
#define ACK_NOT_AUTH      3

void Proto_Init(void);
void Proto_RequestStatus(void);                                  // STATUS bald senden (z. B. nach Autorisierung)                                          // TMOS-Task starten
void Proto_UsbRx(const uint8_t *data, uint8_t len);             // aus dem USB-Interrupt: nur puffern
void Proto_BleRx(uint16_t conn, const uint8_t *data, uint16_t len);   // aus dem BLE-Schreibzugriff (TMOS-Kontext)

#endif
