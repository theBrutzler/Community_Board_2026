// USB-Bootloader des Masters (liegt ab 0x0000, die Master-Firmware ab APP_BASE, src/bootcfg.h).
// Nimmt die Firmware ueber den virtuellen COM-Port (USB-CDC an der Eingangsbuchse) entgegen, damit die Web-App sie per
// Web Serial ohne Boot-Taste und ohne WinUSB-Treiber schreiben kann. Protokoll: Rahmen und CMD/ACK wie im App-Protokoll
// (SCHNITTSTELLEN 4.2/4.3), Ablauf in SCHNITTSTELLEN 4.7. Aufbau wie der I2C-Bootloader des Slaves (slave/boot/boot.c).
// Der Werks-Bootloader im ROM (USB, Boot-Taste) bleibt unberuehrt und ist immer die Rettung.
//
// Start (boot/startup_boot.S): Marke BOOT_KEEP_MAGIC (von der Firmware per CMD MASTER_BOOT) oder keine Gueltigkeitsmarke
// an META_ADDR -> Bootloader bleibt aktiv, sonst sofort Sprung in die Firmware.
//
// Abbruchfest: ERASE loescht zuerst die Gueltigkeitsmarke, FINISH schreibt sie als Letztes (nach CRC ueber das Flash).
// Strom weg, Kabel gezogen oder Programm beendet an beliebiger Stelle -> keine Marke -> Bootloader, Update neu starten.
//
// Flash-Regeln (am Slave gelernt, 04.12.2026): Jedes Flash-Wort wird zwischen zwei Loeschungen genau einmal
// programmiert. Nach einem Schreibfehler geht es nur mit neuem ERASE weiter. Der erste Block (Offset 0) bleibt bis
// FINISH im RAM. Nach jedem Schreiben wird das Flash mit dem Puffer verglichen. Der Bootloader selbst (unter
// META_ADDR) wird nie geloescht oder beschrieben.
#include "CH57x_common.h"
#include "usb_cdc.h"
#include "../src/bootcfg.h"

// Rahmen (SCHNITTSTELLEN 4.2): 0xA5 | Typ | Laenge | Nutzdaten | CRC-8 (Polynom 0x07 ueber Typ, Laenge, Nutzdaten)
#define FRAME_START  0xA5
#define FT_LOG_TEXT  0x07
#define FT_BOOT_INFO 0x09
#define FT_CMD       0x80
#define FT_ACK       0x81

#define C_GET_FULL_STATE 0x07
#define C_MASTER_BOOT    0x0F
#define C_MASTER_ERASE   0x10
#define C_MASTER_WRITE   0x11
#define C_MASTER_FINISH  0x12
#define C_MASTER_RUN     0x13

#define ACK_OK          0
#define ACK_NOT_ALLOWED 2
#define ACK_FLASH       6
#define ACK_CRC         7

#define BLOCK_MAX 128                            // Daten je MASTER_WRITE (Vielfaches von 4)
#define APP_MAX   (APP_END - APP_BASE)

// ---- Empfang: Bytes aus dem USB-Interrupt in einen Ring, Auswertung in der Hauptschleife (mit Flusskontrolle) ----
#define RX_SIZE 256
static volatile uint8_t  rx[RX_SIZE];
static volatile uint16_t rxHead, rxTail;
static volatile uint8_t  rxHeld;
static uint16_t rxFree(void) { return (uint16_t)((rxTail - rxHead - 1) & (RX_SIZE - 1)); }

static void onUsbRx(const uint8_t *d, uint8_t n)          // im USB-Interrupt
{
    for(uint8_t i = 0; i < n; i++) {
        uint16_t h = (uint16_t)((rxHead + 1) & (RX_SIZE - 1));
        if(h == rxTail) break;
        rx[rxHead] = d[i];
        rxHead = h;
    }
    if(rxFree() < 64) { rxHeld = 1; UsbCdc_RxHold(1); }  // naechstes Paket erst annehmen, wenn Platz ist
}

static int rxGet(void)
{
    if(rxTail == rxHead) {
        if(rxHeld) {
            PFIC_DisableIRQ(USB_IRQn);
            if(rxFree() >= 64) { rxHeld = 0; UsbCdc_RxHold(0); } else PFIC_EnableIRQ(USB_IRQn);
        }
        return -1;
    }
    uint8_t b = rx[rxTail];
    rxTail = (uint16_t)((rxTail + 1) & (RX_SIZE - 1));
    return b;
}

// ---- Senden ----
static uint8_t crc8(uint8_t c, const uint8_t *p, uint16_t n)
{
    while(n--) {
        c ^= *p++;
        for(uint8_t i = 0; i < 8; i++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
    }
    return c;
}

static void sendFrame(uint8_t type, const uint8_t *d, uint8_t n)
{
    if(!UsbCdc_Configured()) return;
    uint8_t h[3] = {FRAME_START, type, n};
    uint8_t c = crc8(crc8(0, &h[1], 2), d, n);
    for(uint32_t t = 0; UsbCdc_Free() < (uint16_t)(n + 4u); t++) {   // warten, bis Platz ist (max. ca. 100 ms)
        if(t > 100000u || !UsbCdc_Configured()) return;
        mDelayuS(1);
    }
    UsbCdc_Write(h, 3);
    UsbCdc_Write(d, n);
    UsbCdc_Write(&c, 1);
}

static void sendAck(uint8_t seq, uint8_t r) { uint8_t d[2] = {seq, r}; sendFrame(FT_ACK, d, 2); }

static void logText(const char *s)
{
    uint8_t n = 0;
    while(s[n] && n < 120) n++;
    sendFrame(FT_LOG_TEXT, (const uint8_t *)s, n);
}

// ---- Flash ----
static __attribute__((aligned(4))) uint8_t first[BLOCK_MAX];   // erster Block, wird erst bei FINISH geschrieben
static __attribute__((aligned(4))) uint8_t blk[BLOCK_MAX];     // Schreibpuffer (FLASH_ROM_WRITE braucht RAM, ausgerichtet)
static uint8_t  firstLen;
static uint32_t appLen, appCrc, nextOff;          // aus ERASE; nextOff = naechster erwarteter Offset
static uint32_t runCrc;                           // CRC ueber die bisher empfangenen Bloecke (in Reihenfolge)
static uint8_t  erased;                           // 1 = Update laeuft (geloescht, Schreiben erlaubt)
static uint8_t  finished;                         // 1 = FINISH war erfolgreich (wiederholtes FINISH: ok)

static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

// CRC-32 (zlib) mit 16er-Tabelle, aus dem RAM: die bitweise Variante aus dem Flash brauchte fuer 126 KB zu lange,
// FINISH bekam am Board keine Antwort innerhalb von 5 s (04.12.2026).
static const uint32_t crcTab[16] = {
    0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
    0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
static uint32_t crcTabRam[16];

__HIGH_CODE static uint32_t crc32(uint32_t c, const uint8_t *p, uint32_t n)
{
    while(n--) {
        c ^= *p++;
        c = (c >> 4) ^ crcTabRam[c & 15];
        c = (c >> 4) ^ crcTabRam[c & 15];
    }
    return c;
}

static uint8_t flashSame(uint32_t a, const uint8_t *d, uint32_t n)
{
    const volatile uint8_t *f = (const volatile uint8_t *)a;
    while(n--) if(*f++ != *d++) return 0;
    return 1;
}

static uint8_t memSame(const uint8_t *a, const uint8_t *b, uint32_t n) { while(n--) if(*a++ != *b++) return 0; return 1; }

static uint8_t appValid(void) { return *(volatile uint32_t *)META_ADDR == META_MAGIC; }

static void sendInfo(void)
{
    // BOOT_INFO: Version u8, APP_BASE u32, max. Laenge u32, Firmware gueltig u8, max. Daten je WRITE u8
    uint8_t d[11] = {BOOT_VERSION,
                     (uint8_t)APP_BASE, (uint8_t)(APP_BASE >> 8), (uint8_t)(APP_BASE >> 16), (uint8_t)(APP_BASE >> 24),
                     (uint8_t)APP_MAX, (uint8_t)(APP_MAX >> 8), (uint8_t)(APP_MAX >> 16), (uint8_t)(APP_MAX >> 24),
                     appValid(), BLOCK_MAX};
    sendFrame(FT_BOOT_INFO, d, sizeof(d));
}

static void runApp(void)
{
    for(uint16_t t = 0; t < 50; t++) mDelaymS(1);  // ACK noch abschicken lassen
    R8_GLOB_RESET_KEEP = 0;                         // Startcode springt dann in die Firmware (boot_check)
    SYS_ResetExecute();
}

static uint8_t cmdErase(const uint8_t *p, uint8_t n)
{
    if(n != 8) return ACK_NOT_ALLOWED;
    uint32_t len = rd32(p), crc = rd32(p + 4);
    if(len == 0 || len > APP_MAX || (len & 3)) return ACK_NOT_ALLOWED;
    erased = 0; finished = 0;
    // Zuerst die Gueltigkeitsmarke: Ab hier fuehrt jeder Abbruch in den Bootloader.
    if(FLASH_ROM_ERASE(META_ADDR, 4096) != 0 || appValid()) { logText("Bootloader: Loeschen der Marke fehlgeschlagen"); return ACK_FLASH; }
    for(uint32_t a = 0; a < len; a += 4096)                       // Sektor fuer Sektor: dazwischen laeuft USB weiter
        if(FLASH_ROM_ERASE(APP_BASE + a, 4096) != 0) { logText("Bootloader: Loeschen fehlgeschlagen"); return ACK_FLASH; }
    appLen = len; appCrc = crc; nextOff = 0; firstLen = 0; erased = 1; runCrc = 0xFFFFFFFFu;
    return ACK_OK;
}

static uint8_t cmdWrite(const uint8_t *p, uint8_t n)
{
    if(!erased || n < 8 || n - 4 > BLOCK_MAX || ((n - 4) & 3)) return ACK_NOT_ALLOWED;
    uint32_t off = rd32(p);
    uint8_t  len = (uint8_t)(n - 4);
    const uint8_t *d = p + 4;
    if(off + len > appLen) return ACK_NOT_ALLOWED;
    if(off < nextOff) {                                            // Wiederholung (ACK ging verloren): nur pruefen, nie doppelt schreiben
        if(off == 0) return (len == firstLen && memSame(first, d, len)) ? ACK_OK : ACK_NOT_ALLOWED;
        return flashSame(APP_BASE + off, d, len) ? ACK_OK : ACK_NOT_ALLOWED;
    }
    if(off != nextOff) return ACK_NOT_ALLOWED;                     // Bloecke lueckenlos und aufsteigend
    if(off == 0) {
        for(uint8_t i = 0; i < len; i++) first[i] = d[i];
        firstLen = len;
    } else {
        for(uint8_t i = 0; i < len; i++) blk[i] = d[i];
        if(FLASH_ROM_WRITE(APP_BASE + off, blk, len) != 0 || !flashSame(APP_BASE + off, blk, len)) {
            logText("Bootloader: Schreiben fehlgeschlagen, neu loeschen");
            erased = 0;                                            // nie ein zweites Mal auf dieselben Worte schreiben
            return ACK_FLASH;
        }
    }
    runCrc = crc32(runCrc, d, len);                                // laufende CRC: FINISH muss das Flash nicht zweimal lesen
    nextOff = off + len;
    return ACK_OK;
}

static uint8_t cmdFinish(void)
{
    if(finished) return ACK_OK;                                    // ACK ging verloren
    if(!erased || firstLen == 0 || nextOff != appLen) return ACK_NOT_ALLOWED;
    erased = 0;                                                    // ab hier: ein Versuch, sonst neues ERASE
    if((runCrc ^ 0xFFFFFFFFu) != appCrc) { logText("Bootloader: CRC der empfangenen Daten falsch"); return ACK_CRC; }
    if(FLASH_ROM_WRITE(APP_BASE, first, firstLen) != 0 || !flashSame(APP_BASE, first, firstLen)) {
        logText("Bootloader: Schreiben des ersten Blocks fehlgeschlagen");
        return ACK_FLASH;
    }
    // Schlusspruefung: ganze Firmware so, wie sie im Flash steht
    if((crc32(0xFFFFFFFFu, (const uint8_t *)APP_BASE, appLen) ^ 0xFFFFFFFFu) != appCrc) { logText("Bootloader: CRC im Flash falsch"); return ACK_CRC; }
    // Erst jetzt die Gueltigkeitsmarke
    uint32_t *m = (uint32_t *)blk;
    m[0] = META_MAGIC; m[1] = appLen; m[2] = appCrc; m[3] = ~appLen;
    if(FLASH_ROM_WRITE(META_ADDR, blk, 16) != 0 || !flashSame(META_ADDR, blk, 16)) { logText("Bootloader: Marke nicht geschrieben"); return ACK_FLASH; }
    finished = 1;
    return ACK_OK;
}

static void handleCmd(const uint8_t *d, uint8_t n)
{
    if(n < 2) return;
    uint8_t seq = d[0], cmd = d[1];
    const uint8_t *p = d + 2;
    uint8_t pn = (uint8_t)(n - 2);
    switch(cmd) {
        case C_GET_FULL_STATE: sendAck(seq, ACK_OK); sendInfo(); break;
        case C_MASTER_BOOT:    sendAck(seq, ACK_OK); break;          // schon im Bootloader
        case C_MASTER_ERASE:   sendAck(seq, cmdErase(p, pn)); break;
        case C_MASTER_WRITE:   sendAck(seq, cmdWrite(p, pn)); break;
        case C_MASTER_FINISH:  sendAck(seq, cmdFinish()); break;
        case C_MASTER_RUN:
            if(!appValid()) { sendAck(seq, ACK_NOT_ALLOWED); break; }             // keine oder halb geschriebene Firmware
            sendAck(seq, ACK_OK);
            runApp();
            break;
        default: sendAck(seq, ACK_NOT_ALLOWED); break;               // alles andere kann der Bootloader nicht
    }
}

// ---- Rahmen-Empfaenger ----
static uint8_t fBuf[255];

int main(void)
{
    // Hier ist schon entschieden, dass der Bootloader aktiv bleibt (startup_boot.S, boot_check).
    R8_GLOB_RESET_KEEP = 0;                         // naechster Neustart (Aus/Ein, Reset) startet wieder die Firmware
    R16_PIN_ALTERNATE &= ~RB_PIN_DEBUG_EN;          // PA0/PA1 sind USB
    HSECFG_Capacitance(HSECap_18p);
    SetSysClock(CLK_SOURCE_HSE_PLL_100MHz);         // wie die Firmware (USB-Takt aus der PLL)
    for(uint8_t i = 0; i < 16; i++) crcTabRam[i] = crcTab[i];
    UsbCdc_Init(onUsbRx);

    uint8_t st = 0, type = 0, len = 0, idx = 0, crc = 0;
    uint32_t idle = 0;
    for(;;) {
        int b = rxGet();
        if(b < 0) {
            // Abbruch mitten in einem Rahmen (Programm beendet): nach ca. 200 ms Stille neu auf den Rahmenanfang warten,
            // sonst verschluckt der halbe Rahmen die ersten Befehle des naechsten Versuchs.
            if(st) { mDelayuS(10); if(++idle >= 20000) st = 0; }
            continue;
        }
        idle = 0;
        switch(st) {
            case 0: if(b == FRAME_START) st = 1; break;
            case 1: type = (uint8_t)b; crc = crc8(0, &type, 1); st = 2; break;
            case 2: len = (uint8_t)b; { uint8_t l = len; crc = crc8(crc, &l, 1); } idx = 0; st = len ? 3 : 4; break;
            case 3: fBuf[idx++] = (uint8_t)b; { uint8_t x = (uint8_t)b; crc = crc8(crc, &x, 1); } if(idx >= len) st = 4; break;
            case 4:
                st = 0;
                if((uint8_t)b == crc) { if(type == FT_CMD) handleCmd(fBuf, len); }
                else if(b == FRAME_START) st = 1;
                break;
        }
    }
}
