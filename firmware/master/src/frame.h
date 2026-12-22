// Rahmen des App-Protokolls (SCHNITTSTELLEN 4.2): 0xA5 | Typ | Laenge | Nutzdaten | CRC-8
// CRC-8: Polynom 0x07, Start 0x00, ueber Typ, Laenge und Nutzdaten.
#ifndef FRAME_H
#define FRAME_H
#include <stdint.h>

#define FRAME_START    0xA5
#define FT_MEAS        0x01
#define FT_STATUS      0x02
#define FT_SRC_CAPS    0x03
#define FT_PD_LOG      0x04
#define FT_DEBUG       0x05
#define FT_DISPLAY     0x06
#define FT_LOG_TEXT    0x07
#define FT_KEY         0x08
#define FT_CMD         0x80
#define FT_ACK         0x81

// Wege, ueber die ein Rahmen gehen soll (Bitmaske)
#define CH_USB 1
#define CH_BLE 2
#ifdef PD_DEBUG
#define CH_DBG 4                 // Debug-Bruecke im Slave (nur make -C master dbg): LOG_TEXT, PD_LOG, SRC_CAPS
#define CH_ALL 7
#else
#define CH_ALL 3
#endif

uint8_t Frame_Crc8(uint8_t crc, const uint8_t *p, uint16_t len);
// Rahmen an alle verbundenen Wege (USB-CDC, BLE) senden. 0 = gesendet, sonst verworfen (Puffer voll / kein Host)
int Frame_Send(uint8_t type, const uint8_t *payload, uint8_t len);
// Wie Frame_Send, aber nur an die Wege in ch (CH_USB, CH_BLE). Antworten gehen an den Weg, ueber den der Befehl kam.
int Frame_SendCh(uint8_t ch, uint8_t type, const uint8_t *payload, uint8_t len);

// LOG_TEXT mit einfachem Zusammenbau ohne printf (Puffer max. 120 Zeichen)
void Log_Text(const char *s);
typedef struct { char buf[121]; uint8_t n; } LogLine;
void Ll_Init(LogLine *l);
// Gemeinsame Log-Zeile (statt 121 B auf dem Stack je Aufrufer). Nur in TMOS-Tasks/Hauptschleife benutzen, nicht im
// Interrupt, und nie zwei zugleich: Ll_Begin() leert sie, Ll_Send() schickt sie ab.
LogLine *Ll_Begin(void);
void Ll_Str(LogLine *l, const char *s);
void Ll_Hex8(LogLine *l, uint8_t v);       // "0x3C"
void Ll_Hex16(LogLine *l, uint16_t v);     // "0x0600"
void Ll_Dec(LogLine *l, int32_t v);
void Ll_Send(LogLine *l);

#endif
