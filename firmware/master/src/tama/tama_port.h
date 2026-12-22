// Arduino-/Adafruit-GFX-Ersatz fuer den Tamaguino-Port (nur was tamaguino.c braucht).
// Grafik in einen 1-KB-Framebuffer (liegt im ungenutzten BLE-Heap, BLE laeuft im Tamaguino-Modus nicht).
// Braucht C11 (_Generic) fuer print/println.
#ifndef TAMA_PORT_H
#define TAMA_PORT_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

// Einstieg: kehrt nie zurueck (setup(), dann loop() endlos)
void Tamaguino_Run(void);
// Neustart des Spiels per Chip-Reset. Die Marke in R8_GLOB_RESET_KEEP sorgt dafuer, dass main()
// danach wieder Tamaguino startet, auch ohne gedrueckte Taste 2.
#define TAMA_KEEP_MAGIC 0x7A
void tama_restart(void);
// Aus der normalen Firmware heraus: Neustart in Tamaguino (Marke setzen, Chip-Reset)
void Tama_Start(void);

// --- Arduino ---
#define INPUT   0
#define OUTPUT  1
#define LOW     0
#define HIGH    1
#define PROGMEM
#define F(s)    (s)
#define memcpy_P memcpy
// AVR-Kniff im Original: liest 2 Bytes aus dem Menue-Text und vergleicht mit NULL (leerer Eintrag).
// Byteweise lesen, weil der CH572 keine unausgerichteten 16-Bit-Zugriffe mag.
#define pgm_read_word(p) ((const char *)(uintptr_t)(((const uint8_t *)(p))[0] | (((const uint8_t *)(p))[1] << 8)))
// Arduino round() liefert hier einen Ganzzahlwert (wird als Index und mit % benutzt)
#define round(x) ((long)(((x) >= 0) ? ((x) + 0.5f) : ((x) - 0.5f)))

void pinMode(int pin, int mode);
int  digitalRead(int pin);           // Tamaguino-Pins 9/8/7 -> Board-Tasten 1/2/3, 1 = gedrueckt
void digitalWrite(int pin, int val); // ohne Wirkung (Original: LED an Pin 13)
int  analogRead(int pin);            // Zufallsstart
void delay(unsigned long ms);
void randomSeed(unsigned long s);
long random(long lo, long hi);
void tone(int pin, unsigned int freq, unsigned long ms);   // Master hat keinen Summer: ohne Wirkung
void noTone(int pin);

// --- Adafruit-GFX/SSD1306 ---
#define GFX_W 128
#define GFX_H 64
#define BLACK   0
#define WHITE   1
#define INVERSE 2
#define SSD1306_SWITCHCAPVCC 0x02

bool gfx_begin(int vcc, int addr);
void gfx_display(void);
void gfx_clearDisplay(void);
void gfx_drawPixel(int x, int y, int c);
void gfx_fillRect(int x, int y, int w, int h, int c);
void gfx_drawRect(int x, int y, int w, int h, int c);
void gfx_drawCircle(int x0, int y0, int r, int c);
void gfx_fillCircle(int x0, int y0, int r, int c);
void gfx_drawBitmap(int x, int y, const uint8_t *bmp, int w, int h, int c);
void gfx_setCursor(int x, int y);
void gfx_setTextSize(int s);
void gfx_setTextColor2(int fg, int bg);
#define GFX_SEL2(_1, _2, NAME, ...) NAME
#define gfx_setTextColor1(c) gfx_setTextColor2((c), (c))       // gleiche Farbe = transparenter Hintergrund (wie Adafruit)
#define gfx_setTextColor(...) GFX_SEL2(__VA_ARGS__, gfx_setTextColor2, gfx_setTextColor1)(__VA_ARGS__)

void gfx_print_str(const char *s);
void gfx_print_long(long v);
void gfx_print_float(double v, int digits);
#define gfx_print1(x) _Generic((x), char *: gfx_print_str, const char *: gfx_print_str, \
                                float: gfx_print_float2, double: gfx_print_float2, default: gfx_print_long)(x)
#define gfx_print(...) GFX_SEL2(__VA_ARGS__, gfx_print_float, gfx_print1)(__VA_ARGS__)
#define gfx_println(...) do { gfx_print(__VA_ARGS__); gfx_print_str("\n"); } while(0)
void gfx_print_float2(double v);   // Arduino-Standard: 2 Nachkommastellen


// --- C++-Eigenheiten des Arduino-Codes in C abbilden ---
#include <iso646.h>          // "and", "or", "not"
#undef  NULL
#define NULL 0               // Original nutzt NULL auch als Zahl (char/int), wie in C++
// Funktionen, die im Original erst nach ihrer Verwendung definiert sind
void  setup(void);
void  loop(void);
void  drawBar(float value);
char *getItem(int menu, int index);
int   countPoops(void);
void  resetPoops(void);

#endif
