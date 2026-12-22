#include "CONFIG.h"
#include "i2c_bus.h"
#include "font8x8.h"
#include "oled.h"

// Standard-Initialisierung SSD1306 128x64 mit interner Ladungspumpe
static const uint8_t initSeq[] = {
    0xAE,             // Anzeige aus
    0xD5, 0x80,       // Taktteiler
    0xA8, 0x3F,       // Multiplex 64
    0xD3, 0x00,       // kein Versatz
    0x40,             // Startzeile 0
    0x8D, 0x14,       // Ladungspumpe an
    0x20, 0x02,       // Seitenadressierung
    0xA1,             // Segmente gespiegelt
    0xC8,             // COM-Richtung umgekehrt
    0xDA, 0x12,       // COM-Pins
    0x81, 0xCF,       // Kontrast
    0xD9, 0xF1,       // Vorladung
    0xDB, 0x40,       // VCOMH
    0xA4,             // Anzeige aus RAM
    0xA6,             // nicht invertiert
    0xAF,             // Anzeige an
};

int Oled_Init(void)
{
    return I2cBus_WritePrefixed(OLED_ADDR, 0x00, initSeq, sizeof(initSeq));
}

int Oled_WritePage(uint8_t page, const uint8_t *buf)
{
    uint8_t cmd[3] = {(uint8_t)(0xB0 | (page & 7)), 0x00, 0x10};   // Seite, Spalte 0
    int r = I2cBus_WritePrefixed(OLED_ADDR, 0x00, cmd, 3);
    if(r) return r;
    return I2cBus_WritePrefixed(OLED_ADDR, 0x40, buf, OLED_W);
}

void Oled_Clear(uint8_t *buf)
{
    for(uint8_t i = 0; i < OLED_W; i++) buf[i] = 0;
}

static const uint8_t *glyph(char c)
{
    uint8_t u = (uint8_t)c;
    if(u < 0x20 || u > 0x7F) u = '?';
    return font8x8[u - 0x20];
}

uint8_t Oled_Text(uint8_t *buf, uint8_t x, const char *s)
{
    while(*s && x <= OLED_W - 8) {
        const uint8_t *g = glyph(*s++);
        for(uint8_t i = 0; i < 8; i++) buf[x++] = g[i];
    }
    return x;
}

// Ein Bitnibble (4 Zeilen) auf 8 Zeilen strecken
static uint8_t stretch(uint8_t nib)
{
    uint8_t r = 0;
    for(uint8_t i = 0; i < 4; i++) if(nib & (1 << i)) r |= (uint8_t)(3 << (2 * i));
    return r;
}

uint8_t Oled_TextBig(uint8_t *buf, uint8_t x, const char *s, uint8_t half)
{
    while(*s && x <= OLED_W - 16) {
        const uint8_t *g = glyph(*s++);
        for(uint8_t i = 0; i < 8; i++) {
            uint8_t v = stretch(half ? (g[i] >> 4) : (g[i] & 0x0F));
            buf[x++] = v;
            buf[x++] = v;
        }
    }
    return x;
}

