// I2C-Bootloader des Slaves (liegt ab 0x0000, die Slave-Firmware ab APP_BASE).
// Der Master kann damit die Slave-Firmware ueber den I2C-Bus erneuern (Daten kommen vom PC ueber USB am Master).
// Der Werks-Bootloader im ROM (USB, Boot-Taste) bleibt davon unberuehrt und ist immer die Rettung.
//
// Start: Steht in R8_GLOB_RESET_KEEP die Marke BOOT_KEEP_MAGIC (von der Firmware per CMD BOOTLOADER gesetzt)
// oder fehlt die Gueltigkeitsmarke an META_ADDR, bleibt der Bootloader aktiv.
// Sonst springt er sofort in die Firmware.
//
// Abbruchfest: ERASE loescht zuerst die Gueltigkeitsmarke, FINISH schreibt sie als Letztes (nach CRC ueber das Flash).
// Strom weg oder Update beendet an beliebiger Stelle -> keine Marke -> Bootloader, Update neu starten. Der Bootloader
// selbst (unter APP_BASE) wird nie geloescht oder beschrieben. Haengt der I2C-Block, wird er neu gestartet.
//
// Register (I2C-Adresse 0x30, Registerzeiger wie in der Firmware, SCHNITTSTELLEN 2.2):
//   0x00 FW_VERSION  R  0xB2 (Bit 7 = Bootloader)
//   0x02 STATE       R  9 = BOOTLOADER
//   0x90 BL_CMD      W  1 ERASE, 2 WRITE, 3 FINISH, 4 RUN
//   0x91 BL_STATUS   R  0 bereit/ok, 1 beschaeftigt, 0x81 Adresse/Laenge falsch, 0x82 Flash-Fehler, 0x83 CRC falsch
//   0x92 BL_ADDR     W  u32, Offset in der Firmware (Vielfaches von 4); Schreiben leert den Datenpuffer
//   0x96 BL_LEN      W  u32, Laenge der ganzen Firmware (Vielfaches von 4)
//   0x9A BL_CRC      W  u32, CRC-32 (wie zlib) ueber die ganze Firmware
//   0x9E BL_DATA     W  Datenpuffer, bis 64 Byte je Block; der Zeiger bleibt auf 0x9E stehen
//   0x9F BL_COUNT    R  Bytes im Datenpuffer
//   0xA0..0xDF       R  Datenpuffer zuruecklesen (Diagnose)
//   0xE0 / 0xE1 / 0xE2 R Zaehler Overrun / Busfehler / empfangene Bytes (Diagnose)
#include "CH57x_common.h"
#include "../src/board.h"

#define BOOT_VERSION     0xB2
#define STATE_BOOTLOADER 9
#define BL_BUF_SIZE      64

#define R_FW_VERSION 0x00
#define R_STATE      0x02
#define R_BL_CMD     0x90
#define R_BL_STATUS  0x91
#define R_BL_ADDR    0x92
#define R_BL_LEN     0x96
#define R_BL_CRC     0x9A
#define R_BL_DATA    0x9E
#define R_BL_COUNT   0x9F
#define R_BL_BUFRD   0xA0                        // 0xA0..0xDF: Datenpuffer zuruecklesen (Diagnose)
#define R_DIAG_OVR   0xE0                        // Zaehler Overrun
#define R_DIAG_ERR   0xE1                        // Zaehler Bus-/Arbitrierungsfehler
#define R_DIAG_RX    0xE2                        // Zaehler empfangene Bytes (laeuft ueber)

#define BLS_OK       0x00
#define BLS_BUSY     0x01
#define BLS_BADARG   0x81
#define BLS_FLASH    0x82
#define BLS_CRC      0x83

#define APP_SIZE_MAX (META_ADDR - APP_BASE)      // bis zur Gueltigkeitsmarke

static volatile uint8_t  ptr, gotPtr;
static volatile uint8_t  status, pendCmd;
static volatile uint8_t  regs[12];               // ADDR(4) LEN(4) CRC(4), little-endian
static __attribute__((aligned(4))) uint8_t buf[BL_BUF_SIZE];
static volatile uint8_t  cnt;
static volatile uint8_t  ovrCount, errCount, rxBytes;   // Diagnose (0xE0..0xE2)
static __attribute__((aligned(4))) uint8_t first[BL_BUF_SIZE];   // erster Block der Firmware, wird erst bei FINISH geschrieben
static uint8_t firstLen;                         // 0 = erster Block fehlt noch
static uint32_t appLen, nextOff;                 // aus ERASE; nextOff = naechste erwartete Adresse
static uint8_t  erased, finished;                // Update laeuft / FINISH erfolgreich
static volatile uint8_t irqCount;                // Lebenszeichen des I2C-Blocks (Haenger-Erkennung)

static uint32_t reg32(uint8_t i) { return regs[i] | (regs[i + 1] << 8) | (regs[i + 2] << 16) | ((uint32_t)regs[i + 3] << 24); }

__HIGH_CODE static uint8_t rdReg(uint8_t r)
{
    switch(r) {
        case R_FW_VERSION: return BOOT_VERSION;
        case R_STATE:      return STATE_BOOTLOADER;
        case R_BL_STATUS:  return status;
        case R_BL_COUNT:   return cnt;
        case R_DIAG_OVR:   return ovrCount;
        case R_DIAG_ERR:   return errCount;
        case R_DIAG_RX:    return rxBytes;
        default:
            if(r >= R_BL_BUFRD && r < R_BL_BUFRD + BL_BUF_SIZE) return buf[r - R_BL_BUFRD];
            if(r >= R_BL_ADDR && r < R_BL_ADDR + 12) return regs[r - R_BL_ADDR];
            return 0;
    }
}

__HIGH_CODE static void wrReg(uint8_t r, uint8_t v)
{
    if(r == R_BL_CMD) { if(status != BLS_BUSY) { pendCmd = v; status = BLS_BUSY; } return; }
    if(r == R_BL_DATA) { if(cnt < BL_BUF_SIZE) buf[cnt++] = v; return; }
    if(r >= R_BL_ADDR && r < R_BL_ADDR + 12) {
        regs[r - R_BL_ADDR] = v;
        if(r == R_BL_ADDR) cnt = 0;                // neue Adresse: neuer Block
    }
}

// Laeuft aus dem RAM (__HIGH_CODE) und greift direkt auf die Register zu: kurze, gleichmaessige Reaktionszeit.
// Reihenfolge: zuerst ein noch liegendes Empfangsbyte der alten Uebertragung abholen, dann ADDR (neue Uebertragung)
// auswerten. Richtung nur ueber TRA (STAR2), nicht ueber TxE (TxE kann von einer vorigen Leseuebertragung stehen).
__INTERRUPT __HIGH_CODE
void I2C_IRQHandler(void)
{
    uint16_t s1 = R16_I2C_STAR1;
    uint16_t s2 = R16_I2C_STAR2;                     // STAR1 + STAR2 lesen loescht ADDR
    uint8_t  tra = (s2 & RB_I2C_TRA) != 0;
    irqCount++;

    if(s1 & RB_I2C_RxNE) {                           // Empfangsbyte abholen (ggf. noch von der alten Uebertragung)
        uint8_t b = (uint8_t)R16_I2C_DATAR;
        if(!gotPtr) { ptr = b; gotPtr = 1; }
        else { wrReg(ptr, b); if(ptr != R_BL_DATA) ptr++; }     // BL_DATA: Zeiger bleibt stehen
        rxBytes++;
    }
    if((s1 & RB_I2C_ADDR) && !tra) gotPtr = 0;      // neue Schreibuebertragung: naechstes Byte ist der Registerzeiger
                                                     // (ADDR haelt SCL, das erste Byte kann noch nicht da sein)
    if(tra) {                                        // Master liest
        if(s1 & RB_I2C_AF) R16_I2C_STAR1 = (uint16_t)~RB_I2C_AF;
        else if(s1 & (RB_I2C_BTF | RB_I2C_TxE)) { R16_I2C_DATAR = rdReg(ptr); ptr++; }
    } else {
        if(s1 & RB_I2C_STOPF) R16_I2C_CTRL1 |= RB_I2C_PE;          // STOPF loeschen
        if(s1 & RB_I2C_AF) R16_I2C_STAR1 = (uint16_t)~RB_I2C_AF;
    }
    R16_I2C_CTRL1 |= RB_I2C_ACK;
    if(s1 & (RB_I2C_OVR | RB_I2C_BERR | RB_I2C_ARLO)) {
        if(s1 & RB_I2C_OVR) ovrCount++; else errCount++;
        if(s1 & RB_I2C_BERR) R16_I2C_CTRL1 |= RB_I2C_STOP;      // wie WCH-Beispiel: Leitungen freigeben
        R16_I2C_STAR1 = (uint16_t)~(s1 & (RB_I2C_OVR | RB_I2C_BERR | RB_I2C_ARLO));
    }
}

static uint32_t crc32Update(uint32_t c, const uint8_t *p, uint32_t n)
{
    while(n--) {
        c ^= *p++;
        for(uint8_t k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return c;
}

static uint8_t appValid(void) { return *(volatile uint32_t *)META_ADDR == META_MAGIC; }

// Firmware starten: Software-Reset ohne Marke. Der Startcode (startup_boot.S, boot_check) springt dann im Machine-Mode
// in die Firmware. Ein direkter Sprung aus main() geht nicht, main() laeuft im User-Mode (WCH-Startcode, mstatus.MPP = 0).
static void runApp(void)
{
    R8_GLOB_RESET_KEEP = 0;
    SYS_ResetExecute();
}

// Flash mit RAM-Daten vergleichen (nach jedem Schreiben)
static uint8_t flashSame(uint32_t a, const uint8_t *d, uint32_t n)
{
    const volatile uint8_t *f = (const volatile uint8_t *)a;
    while(n--) if(*f++ != *d++) return 0;
    return 1;
}

static uint32_t flashCrc(uint32_t len) { return crc32Update(0xFFFFFFFFu, (const uint8_t *)APP_BASE, len) ^ 0xFFFFFFFFu; }

// Hinweis: Jedes Flash-Wort wird zwischen zwei Loeschungen genau einmal programmiert. Frueher wurde das erste Wort erst
// als 0xFFFFFFFF und bei FINISH ein zweites Mal geschrieben; danach lief die Firmware nicht (Board, 03.12.2026, auch nach
// Aus/Ein nicht). Vermutung: Doppelprogrammierung ist beim CH572 nicht erlaubt (Pruefbits o. ae., nicht nachgewiesen).
// Deshalb wird jetzt der ganze erste Block im RAM gehalten und erst nach erfolgreicher CRC-Pruefung geschrieben.
static uint8_t doCmd(uint8_t c)
{
    uint32_t addr = reg32(0), len = reg32(4);
    switch(c) {
        case 1: {                                   // ERASE: erst die Marke, dann die Firmware-Flaeche fuer len Bytes
            if(len == 0 || len > APP_SIZE_MAX || (len & 3)) return BLS_BADARG;
            erased = 0; finished = 0; firstLen = 0;
            if(FLASH_ROM_ERASE(META_ADDR, 4096) != 0 || appValid()) return BLS_FLASH;
            for(uint32_t a = 0; a < len; a += 4096)
                if(FLASH_ROM_ERASE(APP_BASE + a, 4096) != 0) return BLS_FLASH;
            appLen = len; nextOff = 0; erased = 1;
            return BLS_OK;
        }
        case 2: {                                   // WRITE: Datenpuffer an addr, lueckenlos und aufsteigend
            uint8_t n = cnt;
            if(!erased || n == 0 || (n & 3) || (addr & 3)) return BLS_BADARG;
            if(addr < nextOff) {                    // Wiederholung (ACK ging verloren): nur vergleichen, nie doppelt schreiben
                uint8_t same;
                if(addr == 0) { same = (n == firstLen); for(uint8_t i = 0; same && i < n; i++) same = (first[i] == buf[i]); }
                else same = (n <= nextOff - addr) && flashSame(APP_BASE + addr, buf, n);
                cnt = 0;
                return same ? BLS_OK : BLS_BADARG;
            }
            if(addr != nextOff || n > appLen - nextOff) return BLS_BADARG;
            if(addr == 0) {                         // erster Block: nur merken, kommt bei FINISH
                for(uint8_t i = 0; i < n; i++) first[i] = buf[i];
                firstLen = n;
            } else if(FLASH_ROM_WRITE(APP_BASE + addr, buf, n) != 0 || !flashSame(APP_BASE + addr, buf, n)) {
                erased = 0;                         // neues ERASE noetig
                return BLS_FLASH;
            }
            nextOff += n;
            cnt = 0;
            return BLS_OK;
        }
        case 3: {                                   // FINISH: CRC pruefen, ersten Block, nochmal pruefen, Marke
            uint32_t want = reg32(8);
            if(finished) return BLS_OK;             // Wiederholung
            if(!erased || firstLen == 0 || nextOff != appLen) return BLS_BADARG;
            erased = 0;                             // ein Versuch, sonst neues ERASE
            uint32_t c = crc32Update(0xFFFFFFFFu, first, firstLen);
            c = crc32Update(c, (const uint8_t *)(APP_BASE + firstLen), appLen - firstLen);
            if((c ^ 0xFFFFFFFFu) != want) return BLS_CRC;
            if(FLASH_ROM_WRITE(APP_BASE, first, firstLen) != 0) return BLS_FLASH;
            if(!flashSame(APP_BASE, first, firstLen)) return BLS_FLASH;
            if(flashCrc(appLen) != want) return BLS_CRC;   // ganze Firmware so, wie sie jetzt im Flash steht
            uint32_t *m = (uint32_t *)first;
            m[0] = META_MAGIC; m[1] = appLen; m[2] = want; m[3] = ~appLen;
            if(FLASH_ROM_WRITE(META_ADDR, first, 16) != 0 || !flashSame(META_ADDR, first, 16)) return BLS_FLASH;
            finished = 1;
            return BLS_OK;
        }
        case 4:                                     // RUN
            if(!appValid()) return BLS_BADARG;
            mDelaymS(2);                            // I2C-Uebertragung des Masters zu Ende laufen lassen
            runApp();
            return BLS_OK;
        default:
            return BLS_BADARG;
    }
}

// I2C-Block (neu) starten: auch aus der Haenger-Erkennung in der Hauptschleife
static void i2cStart(void)
{
    PFIC_DisableIRQ(I2C_IRQn);
    I2C_SoftwareResetCmd(ENABLE);
    I2C_SoftwareResetCmd(DISABLE);
    I2C_Init(I2C_Mode_I2C, I2C_SPEED_HZ, I2C_DutyCycle_16_9, I2C_Ack_Enable, I2C_AckAddr_7bit, I2C_OWN_ADDR_REG);
    I2C_ITConfig(I2C_IT_BUF, ENABLE);
    I2C_ITConfig(I2C_IT_EVT, ENABLE);
    I2C_ITConfig(I2C_IT_ERR, ENABLE);
    gotPtr = 0;
    PFIC_EnableIRQ(I2C_IRQn);
}

int main(void)
{
    // Hier ist schon entschieden, dass der Bootloader aktiv bleibt (startup_boot.S, boot_check).
    R8_GLOB_RESET_KEEP = 0;

    R16_PIN_ALTERNATE &= ~RB_PIN_DEBUG_EN;
    HSECFG_Capacitance(HSECap_18p);
    SetSysClock(CLK_SOURCE_HSE_PLL_60MHz);
    // Leistungspfad sicher: Lastschalter aus, Summer aus, DISCH_EN Eingang (wie Regs_Init)
    GPIOA_ResetBits(PIN_LS_EN | PIN_BUZZER);
    GPIOA_ModeCfg(PIN_LS_EN | PIN_BUZZER, GPIO_ModeOut_PP_5mA);
    GPIOA_ModeCfg(PIN_DISCH_EN, GPIO_ModeIN_Floating);

    // Lebenszeichen: zwei kurze Pieptoene (ca. 2 kHz, GPIO direkt, ohne Timer) = "Slave steht im I2C-Bootloader"
    for(uint8_t k = 0; k < 2; k++) {
        for(uint16_t i = 0; i < 240; i++) { GPIOA_SetBits(PIN_BUZZER); mDelayuS(250); GPIOA_ResetBits(PIN_BUZZER); mDelayuS(250); }
        mDelaymS(100);
    }

    GPIOA_ModeCfg(GPIO_Pin_5 | GPIO_Pin_6, GPIO_ModeIN_PU);
    R16_PIN_ALTERNATE_H |= RB_I2C_PIN;
    status = BLS_OK;
    i2cStart();

    uint8_t  last = 0;
    uint16_t stuck = 0;
    for(;;) {
        if(status == BLS_BUSY) status = doCmd(pendCmd);
        // Haenger: Bus ca. 1 s ununterbrochen belegt, ohne dass der Block etwas meldet (z. B. Master mitten in der
        // Uebertragung neu gestartet) -> I2C neu starten, gibt auch SDA wieder frei.
        mDelayuS(100);
        if((R16_I2C_STAR2 & RB_I2C_BUSY) && irqCount == last) {
            if(++stuck >= 10000) { stuck = 0; i2cStart(); }
        } else stuck = 0;
        last = irqCount;
    }
}
