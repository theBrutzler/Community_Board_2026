// SSD1306 128x64 an I2C 0x3C, ohne Framebuffer: Inhalt wird seitenweise (8 Seiten zu 128 x 8 Pixel) gerendert.
#ifndef OLED_H
#define OLED_H
#include <stdint.h>

#define OLED_ADDR   0x3C
#define OLED_W      128
#define OLED_PAGES  8

int  Oled_Init(void);                                   // 0 = ok
int  Oled_WritePage(uint8_t page, const uint8_t *buf);  // 128 Byte, 0 = ok

// Zeichnen in einen Seitenpuffer (128 Byte)
void Oled_Clear(uint8_t *buf);
// Text 8x8 ab Spalte x, gibt naechste Spalte zurueck
uint8_t Oled_Text(uint8_t *buf, uint8_t x, const char *s);
// Text doppelt gross (16x16), half = 0 obere, 1 untere Haelfte (zwei Seiten)
uint8_t Oled_TextBig(uint8_t *buf, uint8_t x, const char *s, uint8_t half);

#endif
