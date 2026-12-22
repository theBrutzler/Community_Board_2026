// Ersatz fuer CH57x_common.h im PC-Test der Bootloader (run.py): simuliertes Flash mit Stromausfall.
#ifndef SIM_H
#define SIM_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <windows.h>
#define __attribute__(x)
#define __HIGH_CODE
#define __INTERRUPT
#define SIM        0x10000000u            // simulierte Flash-Adresse 0
#define FLASH_SIZE 0x3C000u

static uint8_t  R8_GLOB_RESET_KEEP;
static uint16_t R16_PIN_ALTERNATE, R16_PIN_ALTERNATE_H, R16_I2C_STAR1, R16_I2C_STAR2, R16_I2C_DATAR, R16_I2C_CTRL1;
enum { RB_PIN_DEBUG_EN = 1, RB_I2C_PIN = 2, RB_I2C_TRA = 4, RB_I2C_RxNE = 8, RB_I2C_ADDR = 16, RB_I2C_AF = 32, RB_I2C_BTF = 64,
       RB_I2C_TxE = 128, RB_I2C_STOPF = 256, RB_I2C_PE = 512, RB_I2C_ACK = 1024, RB_I2C_OVR = 2048, RB_I2C_BERR = 4096,
       RB_I2C_ARLO = 8192, RB_I2C_STOP = 16384, RB_I2C_BUSY = 2 };
#define HSECFG_Capacitance(x)
#define SetSysClock(x)
#define SYS_ResetExecute()
#define PFIC_EnableIRQ(x)
#define PFIC_DisableIRQ(x)
#define mDelayuS(x)
#define mDelaymS(x)
#define GPIOA_ModeCfg(a, b)
#define GPIOA_SetBits(x)
#define GPIOA_ResetBits(x)
#define I2C_Init(a, b, c, d, e, f)
#define I2C_ITConfig(a, b)
#define I2C_SoftwareResetCmd(a)

// ---- Flash-Modell ----
static uint8_t *fl;                       // = (uint8_t *)SIM
static uint8_t  used[FLASH_SIZE / 4];     // Wort seit dem letzten Loeschen beschrieben?
static uint32_t protectedBelow;           // darunter liegt der Bootloader: nie anfassen
static long     ops, failAt;              // Stromausfall bei Operation failAt (0 = nie)
static int      partial;                  // 0: die unterbrochene Operation tat nichts, 1: halb ausgefuehrt
static jmp_buf  powerOff;

static void die(const char *s) { printf("FEHLER: %s (Operation %ld, Abbruch bei %ld)\n", s, ops, failAt); exit(1); }

static int FLASH_ROM_ERASE(uint32_t a, uint32_t n)
{
    uint32_t o = a - SIM;
    if(o < protectedBelow || o + n > FLASH_SIZE || (o & 4095) || (n & 4095)) die("Loeschen ausserhalb der erlaubten Flaeche");
    for(uint32_t s = o; s < o + n; s += 4096) {
        if(failAt && ++ops == failAt) {
            if(partial) for(int i = 0; i < 4096; i++) fl[s + i] |= (uint8_t)rand();
            longjmp(powerOff, 1);
        }
        memset(fl + s, 0xFF, 4096);
        memset(used + s / 4, 0, 1024);
    }
    return 0;
}

static int FLASH_ROM_WRITE(uint32_t a, void *buf, uint32_t n)
{
    uint32_t o = a - SIM;
    if(o < protectedBelow || o + n > FLASH_SIZE || (o & 3) || (n & 3)) die("Schreiben ausserhalb der erlaubten Flaeche");
    for(uint32_t i = 0; i < n; i += 4) {
        uint32_t v; memcpy(&v, (uint8_t *)buf + i, 4);
        if(used[(o + i) / 4]) die("Flash-Wort zweimal programmiert");
        if(failAt && ++ops == failAt) {
            if(partial) { v |= (uint32_t)rand() * 65599u; memcpy(fl + o + i, &v, 4); used[(o + i) / 4] = 1; }
            longjmp(powerOff, 1);
        }
        memcpy(fl + o + i, &v, 4);
        used[(o + i) / 4] = 1;
    }
    return 0;
}

static void flashInit(void)
{
    fl = (uint8_t *)VirtualAlloc((void *)(uintptr_t)SIM, FLASH_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if(fl != (uint8_t *)(uintptr_t)SIM) die("Speicher fuer das Flash nicht an der festen Adresse");
    memset(fl, 0xFF, FLASH_SIZE);
}

static uint32_t zcrc(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while(n--) { c ^= *p++; for(int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
    return c ^ 0xFFFFFFFFu;
}
#endif
