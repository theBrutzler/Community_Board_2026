// I2C-Master (WCH-StdPeriph-Treiber), polling mit Timeout.
// Fehlercodes: -3 Bus belegt, -4 kein START, -5 kein ACK auf Adresse, -6/-7 Senden, -8 Byte nicht fertig, -9 Lesen
#include "CONFIG.h"
#include "board.h"
#include "i2c_bus.h"

#define I2C_WAIT_LOOPS 2000u    // Eine Pruefung kostet ca. 4 us (gemessen am Tamaguino-Fall): hoechstens ca. 8 ms je Wartevorgang

volatile int8_t   i2c_last_error = 0;
volatile uint16_t i2c_error_count = 0;

static int wait_event(uint32_t ev)
{
    uint32_t n = I2C_WAIT_LOOPS;
    while(!I2C_CheckEvent(ev)) {
        if(--n == 0) return -1;
    }
    return 0;
}

static int wait_txe(void)
{
    uint32_t n = I2C_WAIT_LOOPS;
    while(I2C_GetFlagStatus(I2C_FLAG_TXE) == RESET) {
        if(--n == 0) return -1;
        if(I2C_GetFlagStatus(I2C_FLAG_AF) != RESET) return -2;  // NACK
    }
    return 0;
}

// Adresse senden und auf ACK warten. 0 = ACK, -1 = NACK, -2 = Timeout
static int send_addr(uint8_t addr, uint8_t dir)
{
    I2C_Send7bitAddress((uint8_t)(addr << 1), dir);
    uint32_t ev = (dir == I2C_Direction_Transmitter) ? I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED
                                                     : I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED;
    uint32_t n = I2C_WAIT_LOOPS;
    while(!I2C_CheckEvent(ev)) {
        if(I2C_GetFlagStatus(I2C_FLAG_AF) != RESET) return -1;
        if(--n == 0) return -2;
    }
    return 0;
}

static int wait_not_busy(void)
{
    uint32_t n = I2C_WAIT_LOOPS;
    while(I2C_GetFlagStatus(I2C_FLAG_BUSY) != RESET) {
        if(--n == 0) return -1;
    }
    return 0;
}

// Bus freigeben, falls ein Teilnehmer SDA festhaelt (z. B. nach einem Reset mitten in einer Uebertragung):
// bis zu 9 Takte auf SCL ausgeben, bis SDA frei ist, dann ein STOP. Pins dafuer kurz als GPIO.
static void bus_release(void)
{
    I2C_Cmd(DISABLE);
    R16_PIN_ALTERNATE_H &= ~RB_I2C_PIN;                         // Pins zurueck auf GPIO
    GPIOA_SetBits(GPIO_Pin_5);
    GPIOA_ModeCfg(GPIO_Pin_5, GPIO_ModeOut_PP_5mA);             // SCL
    GPIOA_ModeCfg(GPIO_Pin_6, GPIO_ModeIN_PU);                  // SDA lesen
    mDelayuS(10);
    for(uint8_t i = 0; i < 9 && !GPIOA_ReadPortPin(GPIO_Pin_6); i++) {
        GPIOA_ResetBits(GPIO_Pin_5); mDelayuS(10);
        GPIOA_SetBits(GPIO_Pin_5);   mDelayuS(10);
    }
    GPIOA_ResetBits(GPIO_Pin_6);                                // STOP: SDA low, SCL high, SDA frei
    GPIOA_ModeCfg(GPIO_Pin_6, GPIO_ModeOut_PP_5mA);
    mDelayuS(10);
    GPIOA_SetBits(GPIO_Pin_5);   mDelayuS(10);
    GPIOA_ModeCfg(GPIO_Pin_6, GPIO_ModeIN_PU);                  // SDA loslassen (Pull-up zieht hoch)
    mDelayuS(10);
    GPIOA_ModeCfg(GPIO_Pin_5 | GPIO_Pin_6, GPIO_ModeIN_PU);
}

static void i2c_setup(void)
{
    R16_PIN_ALTERNATE_H |= RB_I2C_PIN;                         // 11 = SCL/PA5, SDA/PA6 (Datenblatt 7.3.2)
    I2C_SoftwareResetCmd(ENABLE);                              // BUSY-Flag und Zustand des Blocks loeschen
    I2C_SoftwareResetCmd(DISABLE);
    I2C_Init(I2C_Mode_I2C, I2C_SPEED_HZ, I2C_DutyCycle_16_9, I2C_Ack_Enable,
             I2C_AckAddr_7bit, I2C_OWN_ADDR);
}

volatile uint16_t i2c_recover_count = 0;

// Bus befreien und Peripherie neu starten
void I2cBus_Recover(void)
{
    bus_release();
    i2c_setup();
    i2c_recover_count++;
}

static void bus_recover(void)
{
    I2C_GenerateSTOP(ENABLE);
    I2C_ClearFlag(I2C_FLAG_AF);
}

static int fail(int code)
{
    bus_recover();
    // Nach jedem Fehler den I2C-Block neu initialisieren. Am Board (01.12.2026) blieb er nach einer abgelehnten Uebertragung (NACK)
    // so haengen, dass auch alle folgenden scheiterten; frisch initialisiert antwortet er sofort (Test mit 6 Betriebsarten).
    if(code == -3) I2cBus_Recover();                           // Bus dauerhaft belegt: festhaengender Teilnehmer
    else i2c_setup();
    i2c_last_error = (int8_t)code;
    i2c_error_count++;
    return code;
}

// Pegel der Busleitungen (Bit 0 = SCL/PA5, Bit 1 = SDA/PA6): beim Start vor der Befreiung und danach
volatile uint8_t i2c_pins_boot, i2c_pins_after;

static uint8_t pin_levels(void)
{
    return (uint8_t)((GPIOA_ReadPortPin(GPIO_Pin_5) ? 1 : 0) | (GPIOA_ReadPortPin(GPIO_Pin_6) ? 2 : 0));
}

void I2cBus_Init(void)
{
    GPIOA_ModeCfg(GPIO_Pin_5 | GPIO_Pin_6, GPIO_ModeIN_PU);    // SCL/SDA
    mDelayuS(20);
    i2c_pins_boot = pin_levels();                              // 3 = beide frei, 1 = SDA unten (Teilnehmer haelt fest), 0/2 = SCL unten
    bus_release();                                             // vor dem ersten Zugriff: festhaengenden Teilnehmer loesen
    i2c_pins_after = pin_levels();
    i2c_setup();
}

uint8_t I2cBus_Probe(uint8_t addr)
{
    if(wait_not_busy()) { I2cBus_Recover(); return 0; }
    I2C_GenerateSTART(ENABLE);
    if(wait_event(I2C_EVENT_MASTER_MODE_SELECT)) { bus_recover(); i2c_setup(); return 0; }
    int r = send_addr(addr, I2C_Direction_Transmitter);
    I2C_GenerateSTOP(ENABLE);
    I2C_ClearFlag(I2C_FLAG_AF);
    if(r != 0) i2c_setup();                                    // NACK (kein Teilnehmer): Block fuer die naechste Adresse frisch starten
    return r == 0;
}

int I2cBus_WriteReg(uint8_t addr, uint8_t reg, uint8_t val)
{
    if(wait_not_busy()) return fail(-3);
    I2C_GenerateSTART(ENABLE);
    if(wait_event(I2C_EVENT_MASTER_MODE_SELECT)) return fail(-4);
    if(send_addr(addr, I2C_Direction_Transmitter)) return fail(-5);
    if(wait_txe()) return fail(-6);
    I2C_SendData(reg);
    if(wait_txe()) return fail(-7);
    I2C_SendData(val);
    if(wait_event(I2C_EVENT_MASTER_BYTE_TRANSMITTED)) return fail(-8);
    I2C_GenerateSTOP(ENABLE);
    i2c_last_error = 0;
    return 0;
}

int I2cBus_ReadReg(uint8_t addr, uint8_t reg, uint8_t *val)
{
    if(wait_not_busy()) return fail(-3);
    I2C_GenerateSTART(ENABLE);
    if(wait_event(I2C_EVENT_MASTER_MODE_SELECT)) return fail(-4);
    if(send_addr(addr, I2C_Direction_Transmitter)) return fail(-5);
    if(wait_txe()) return fail(-6);
    I2C_SendData(reg);
    if(wait_event(I2C_EVENT_MASTER_BYTE_TRANSMITTED)) return fail(-8);
    // Repeated START, 1 Byte lesen: ACK aus, STOP vor dem Lesen anfordern
    I2C_GenerateSTART(ENABLE);
    if(wait_event(I2C_EVENT_MASTER_MODE_SELECT)) return fail(-4);
    if(send_addr(addr, I2C_Direction_Receiver)) return fail(-5);
    I2C_AcknowledgeConfig(DISABLE);
    I2C_GenerateSTOP(ENABLE);
    if(wait_event(I2C_EVENT_MASTER_BYTE_RECEIVED)) { I2C_AcknowledgeConfig(ENABLE); return fail(-9); }
    *val = I2C_ReceiveData();
    I2C_AcknowledgeConfig(ENABLE);
    i2c_last_error = 0;
    return 0;
}

int I2cBus_WritePrefixed(uint8_t addr, uint8_t first, const uint8_t *data, uint16_t len)
{
    if(wait_not_busy()) return fail(-3);
    I2C_GenerateSTART(ENABLE);
    if(wait_event(I2C_EVENT_MASTER_MODE_SELECT)) return fail(-4);
    if(send_addr(addr, I2C_Direction_Transmitter)) return fail(-5);
    if(wait_txe()) return fail(-6);
    I2C_SendData(first);
    for(uint16_t i = 0; i < len; i++) {
        if(wait_txe()) return fail(-7);
        I2C_SendData(data[i]);
    }
    if(wait_event(I2C_EVENT_MASTER_BYTE_TRANSMITTED)) return fail(-8);
    I2C_GenerateSTOP(ENABLE);
    i2c_last_error = 0;
    return 0;
}

int I2cBus_Write(uint8_t addr, const uint8_t *data, uint16_t len)
{
    if(len == 0) return 0;
    return I2cBus_WritePrefixed(addr, data[0], data + 1, len - 1);
}

// Kurze Wartezeit fuer den Teil mit gesperrten Interrupts (ca. 1 ms im Fehlerfall, nicht 8 ms)
#define I2C_WAIT_IRQOFF 300u

static int wait_rxne(void)
{
    uint32_t n = I2C_WAIT_IRQOFF;
    while(I2C_GetFlagStatus(I2C_FLAG_RXNE) == RESET) {
        if(--n == 0) return -1;
    }
    return 0;
}

// n Bytes lesen. Der Empfangsteil (ab Leseadresse) laeuft mit gesperrten Interrupts: Nach dem ersten Byte muss das NACK fuer
// das letzte Byte innerhalb von ca. 20 us gesetzt sein, sonst sendet der Teilnehmer ein Byte zu viel und der Block haengt.
// Mit BLE-/USB-Interrupts passierte das am Board (01.12.2026, Fehler -9). Dauer gesperrt: ca. 25 us je Byte + Adresse.
int I2cBus_ReadBytes(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t n)
{
    if(n == 0) return 0;
    if(wait_not_busy()) return fail(-3);
    I2C_GenerateSTART(ENABLE);
    if(wait_event(I2C_EVENT_MASTER_MODE_SELECT)) return fail(-4);
    if(send_addr(addr, I2C_Direction_Transmitter)) return fail(-5);
    if(wait_txe()) return fail(-6);
    I2C_SendData(reg);
    if(wait_event(I2C_EVENT_MASTER_BYTE_TRANSMITTED)) return fail(-8);
    I2C_GenerateSTART(ENABLE);                                 // Repeated START
    if(wait_event(I2C_EVENT_MASTER_MODE_SELECT)) return fail(-4);

    uint32_t irq = __risc_v_disable_irq();
    int err = 0;
    I2C_Send7bitAddress((uint8_t)(addr << 1), I2C_Direction_Receiver);
    uint32_t t = I2C_WAIT_IRQOFF;
    while(!I2C_CheckEvent(I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED)) {
        if(I2C_GetFlagStatus(I2C_FLAG_AF) != RESET) { err = -5; break; }
        if(--t == 0) { err = -5; break; }
    }
    if(!err) {
        for(uint8_t k = 0; k < n; k++) {
            if(k == n - 1) {                                   // letztes Byte: NACK und STOP vorbereiten
                I2C_AcknowledgeConfig(DISABLE);
                I2C_GenerateSTOP(ENABLE);
            }
            if(wait_rxne()) { err = -9; break; }               // nur das RXNE-Flag, nicht das ganze Ereignis (BUSY/MSL fallen mit STOP)
            buf[k] = I2C_ReceiveData();
        }
    }
    __risc_v_enable_irq(irq);
    I2C_AcknowledgeConfig(ENABLE);
    if(err) return fail(err);
    i2c_last_error = 0;
    return 0;
}

int I2cBus_WriteReg16(uint8_t addr, uint8_t reg, uint16_t val)
{
    uint8_t d[3] = {reg, (uint8_t)(val >> 8), (uint8_t)val};
    return I2cBus_Write(addr, d, 3);
}

int I2cBus_ReadReg16(uint8_t addr, uint8_t reg, uint16_t *val)
{
    uint8_t d[2];
    int r = I2cBus_ReadBytes(addr, reg, d, 2);
    if(!r) *val = (uint16_t)((d[0] << 8) | d[1]);
    return r;
}
