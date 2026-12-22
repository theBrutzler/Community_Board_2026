// Arduino-/Adafruit-GFX-Ersatz fuer den Tamaguino-Port. Kreis- und Textroutinen nach dem Vorbild von
// Adafruit-GFX (BSD, LICENSE-Adafruit-GFX-BSD.txt), hier neu geschrieben.
#include "CONFIG.h"
#include "../i2c_bus.h"
#include "../oled.h"
#include "../xl9535.h"
#include "../board.h"
#include "glcdfont.h"
#include "tama_port.h"

extern void setup(void);
extern void loop(void);
extern uint32_t MEM_BUF[];                       // BLE-Heap (main.c), im Tamaguino-Modus frei

// Am Anfang von MEM_BUF liegen die Tamaguino-Variablen (Overlay in Link.ld), der Framebuffer dahinter.
#define FB_OFFSET 1024
#if (BLE_MEMHEAP_SIZE < FB_OFFSET + 1024)
#error BLE-Heap zu klein fuer Tamaguino-Variablen und Framebuffer
#endif
#define FB ((uint8_t *)MEM_BUF + FB_OFFSET)
extern uint8_t _tama_start[], _tama_dend[], _tama_end[], _tama_lma[];

// Board-Tasten (SCHNITTSTELLEN 1.1, Schaltplan mcu_master): Taste 1 PA2 nach 3V3 mit Pull-down (aktiv high),
// Taste 2 PA8 und Taste 3 PA9 nach GND ohne externen Widerstand (interner Pull-up, aktiv low).
#define KEY1 GPIO_Pin_2
#define KEY2 GPIO_Pin_8
#define KEY3 GPIO_Pin_9

// ---------- Arduino ----------
void pinMode(int pin, int mode) { (void)pin; (void)mode; }
void digitalWrite(int pin, int val) { (void)pin; (void)val; }
// Ton ueber den Summer am Slave (I2C 0x30, BUZZ_FREQ u16 + BUZZ_DUR in 10 ms, Schreiben der Dauer startet den Ton,
// SCHNITTSTELLEN 2.2). Der Slave spielt den Ton selbst ab, der Aufruf kehrt sofort zurueck (wie Arduino-tone()).
static void slaveTone(unsigned int freq, unsigned long ms)
{
    unsigned long d = (ms + 9) / 10;
    if(d == 0) d = 1;
    if(d > 255) d = 255;
    uint8_t b[4] = {0x40, (uint8_t)freq, (uint8_t)(freq >> 8), (uint8_t)d};
    I2cBus_Write(0x30, b, 4);
}
void tone(int pin, unsigned int freq, unsigned long ms) { (void)pin; slaveTone(freq, ms); }
void noTone(int pin) { (void)pin; slaveTone(0, 10); }           // Frequenz 0 = aus

// Zurueck zur Labornetzteil-Firmware: V- (Expander, im Spiel sonst unbenutzt) ca. 0,3 s halten. Hoechstens alle
// 100 ms abfragen (SysTick laeuft mit HCLK/8 = 12,5 MHz). Erst scharf, wenn V+ und V- nach dem Start einmal
// losgelassen waren (der Einstieg erfolgt mit V+ und V- gleichzeitig).
static void checkExit(void)
{
    static uint32_t lastT;
    static uint8_t armed, held;
    uint32_t now = SysTick->CNT;
    if((uint32_t)(now - lastT) < (FREQ_SYS / 8 / 10)) return;
    lastT = now;
    uint8_t v;
    if(Xl9535_Read(XL_REG_IN1, &v) != 0) return;
    uint8_t keys = (uint8_t)(~v & (XL_KEY_U_UP | XL_KEY_U_DN));
    if(keys == 0) { armed = 1; held = 0; return; }
    if(armed && (keys & XL_KEY_U_DN)) {
        if(++held >= 3) { R8_GLOB_RESET_KEEP = 0; SYS_ResetExecute(); }
    } else held = 0;
}

void Tama_Start(void)
{
    R8_GLOB_RESET_KEEP = TAMA_KEEP_MAGIC;
    SYS_ResetExecute();
}

int digitalRead(int pin)
{
    if(pin == 9) checkExit();                                   // einmal je loop()
    switch(pin) {
        case 9: return GPIOA_ReadPortPin(KEY1) ? HIGH : LOW;     // Tamaguino button1 -> Taste 1
        case 8: return GPIOA_ReadPortPin(KEY2) ? LOW : HIGH;     // button2 -> Taste 2
        case 7: return GPIOA_ReadPortPin(KEY3) ? LOW : HIGH;     // button3 -> Taste 3
        default: return LOW;
    }
}

int analogRead(int pin) { (void)pin; return (int)SysTick->CNT; }

void delay(unsigned long ms)
{
    while(ms > 10) { mDelaymS(10); ms -= 10; checkExit(); }      // V- auch waehrend langer Wartezeiten
    mDelaymS((uint16_t)ms);
}

static uint32_t rnd = 12345;
void randomSeed(unsigned long s) { rnd = (uint32_t)s | 1; }
long random(long lo, long hi)
{
    if(hi <= lo) return lo;
    rnd = rnd * 1103515245u + 12345u;
    return lo + (long)((rnd >> 8) % (uint32_t)(hi - lo));
}

// ---------- Grafik ----------
static int curX, curY, txtSize = 1, txtFg = WHITE, txtBg = WHITE;

bool gfx_begin(int vcc, int addr) { (void)vcc; (void)addr; return Oled_Init() == 0; }
void gfx_clearDisplay(void) { memset(FB, 0, 1024); }
void gfx_display(void)
{
    for(uint8_t p = 0; p < 8; p++) Oled_WritePage(p, FB + p * GFX_W);
}

void gfx_drawPixel(int x, int y, int c)
{
    if(x < 0 || y < 0 || x >= GFX_W || y >= GFX_H) return;
    uint8_t *b = &FB[x + (y >> 3) * GFX_W];
    uint8_t m = (uint8_t)(1 << (y & 7));
    if(c == WHITE) *b |= m; else if(c == BLACK) *b &= (uint8_t)~m; else *b ^= m;
}

void gfx_fillRect(int x, int y, int w, int h, int c)
{
    for(int i = x; i < x + w; i++)
        for(int j = y; j < y + h; j++) gfx_drawPixel(i, j, c);
}

void gfx_drawRect(int x, int y, int w, int h, int c)
{
    gfx_fillRect(x, y, w, 1, c);
    gfx_fillRect(x, y + h - 1, w, 1, c);
    gfx_fillRect(x, y, 1, h, c);
    gfx_fillRect(x + w - 1, y, 1, h, c);
}

void gfx_drawCircle(int x0, int y0, int r, int c)
{
    int f = 1 - r, dx = 1, dy = -2 * r, x = 0, y = r;
    gfx_drawPixel(x0, y0 + r, c); gfx_drawPixel(x0, y0 - r, c);
    gfx_drawPixel(x0 + r, y0, c); gfx_drawPixel(x0 - r, y0, c);
    while(x < y) {
        if(f >= 0) { y--; dy += 2; f += dy; }
        x++; dx += 2; f += dx;
        gfx_drawPixel(x0 + x, y0 + y, c); gfx_drawPixel(x0 - x, y0 + y, c);
        gfx_drawPixel(x0 + x, y0 - y, c); gfx_drawPixel(x0 - x, y0 - y, c);
        gfx_drawPixel(x0 + y, y0 + x, c); gfx_drawPixel(x0 - y, y0 + x, c);
        gfx_drawPixel(x0 + y, y0 - x, c); gfx_drawPixel(x0 - y, y0 - x, c);
    }
}

void gfx_fillCircle(int x0, int y0, int r, int c)
{
    for(int y = -r; y <= r; y++)
        for(int x = -r; x <= r; x++)
            if(x * x + y * y <= r * r + r) gfx_drawPixel(x0 + x, y0 + y, c);
}

void gfx_drawBitmap(int x, int y, const uint8_t *bmp, int w, int h, int c)
{
    int bw = (w + 7) / 8;
    for(int j = 0; j < h; j++)
        for(int i = 0; i < w; i++)
            if(bmp[j * bw + i / 8] & (0x80 >> (i & 7))) gfx_drawPixel(x + i, y + j, c);
}

void gfx_setCursor(int x, int y) { curX = x; curY = y; }
void gfx_setTextSize(int s) { txtSize = (s > 0) ? s : 1; }
void gfx_setTextColor2(int fg, int bg) { txtFg = fg; txtBg = bg; }

static void drawChar(int x, int y, unsigned char ch)
{
    for(int i = 0; i < 6; i++) {
        uint8_t line = (i < 5) ? glcdfont[ch * 5 + i] : 0;
        for(int j = 0; j < 8; j++, line >>= 1) {
            int col = (line & 1) ? txtFg : txtBg;
            if((line & 1) || txtBg != txtFg) {
                if(txtSize == 1) gfx_drawPixel(x + i, y + j, col);
                else gfx_fillRect(x + i * txtSize, y + j * txtSize, txtSize, txtSize, col);
            }
        }
    }
}

static void writeChar(char c)
{
    if(c == '\n') { curX = 0; curY += 8 * txtSize; return; }
    if(c == '\r') return;
    if(curX + 6 * txtSize > GFX_W) { curX = 0; curY += 8 * txtSize; }   // Umbruch wie Adafruit (wrap)
    drawChar(curX, curY, (unsigned char)c);
    curX += 6 * txtSize;
}

void gfx_print_str(const char *s) { while(*s) writeChar(*s++); }

void gfx_print_long(long v)
{
    char t[12]; int n = 0;
    unsigned long u = (v < 0) ? (unsigned long)(-v) : (unsigned long)v;
    if(v < 0) writeChar('-');
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while(u);
    while(n) writeChar(t[--n]);
}

void gfx_print_float(double v, int digits)
{
    if(v < 0) { writeChar('-'); v = -v; }
    double r = 0.5;
    for(int i = 0; i < digits; i++) r /= 10;
    v += r;
    unsigned long ip = (unsigned long)v;
    gfx_print_long((long)ip);
    if(digits > 0) writeChar('.');
    double rest = v - (double)ip;
    while(digits-- > 0) { rest *= 10; int d = (int)rest; writeChar((char)('0' + d)); rest -= d; }
}

void gfx_print_float2(double v) { gfx_print_float(v, 2); }

void tama_restart(void)
{
    R8_GLOB_RESET_KEEP = TAMA_KEEP_MAGIC;
    SYS_ResetExecute();
}

// ---------- Einstieg ----------
void Tamaguino_Run(void)
{
    // Variablen anlegen (liegen im BLE-Heap, der Startcode kennt sie nicht): Startwerte aus dem Flash, Rest 0
    memcpy(_tama_start, _tama_lma, (size_t)(_tama_dend - _tama_start));
    memset(_tama_dend, 0, (size_t)(_tama_end - _tama_dend));
    if(_tama_end - _tama_start > FB_OFFSET) for(;;) {}          // passt nicht vor den Framebuffer (Build pruefen)
    // Tasten: 1 mit externem Pull-down, 2/3 mit internem Pull-up
    GPIOA_ModeCfg(KEY1, GPIO_ModeIN_Floating);
    GPIOA_ModeCfg(KEY2 | KEY3, GPIO_ModeIN_PU);
    // Freilaufender SysTick nur als Zufallsquelle fuer randomSeed(analogRead(0))
    SysTick->CTLR = 0;
    SysTick->CNT = 0;
    SysTick->CTLR = SysTick_CTLR_STE;
    I2cBus_Init();
    setup();
    for(;;) loop();
}
