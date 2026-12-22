#include "CONFIG.h"
#include "lateram.h"
#include "frame.h"
#include "usb_cdc.h"
#include "ble_app.h"
#ifdef PD_DEBUG
#include "i2c_bus.h"
#include "slave.h"

// Ganzen Rahmen in Stuecken in das FIFO-Register 0xF0 des Slaves schreiben (slave/src/bridge.c)
static int bridgeSend(const uint8_t *head, const uint8_t *payload, uint8_t len, uint8_t crc)
{
    uint8_t b[33], n = 1;
    uint16_t total = (uint16_t)(len + 4);
    if(!Slave_Ready()) return -1;
    b[0] = 0xF0;
    for(uint16_t i = 0; i < total; i++) {
        b[n++] = (i < 3) ? head[i] : (i < total - 1) ? payload[i - 3] : crc;
        if(n == sizeof(b) || i == total - 1) {
            if(I2cBus_Write(0x30, b, n) != 0) return -1;
            n = 1;
        }
    }
    return 0;
}
#endif

uint8_t Frame_Crc8(uint8_t crc, const uint8_t *p, uint16_t len)
{
    while(len--) {
        crc ^= *p++;
        for(uint8_t i = 0; i < 8; i++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
    return crc;
}

int Frame_SendCh(uint8_t ch, uint8_t type, const uint8_t *payload, uint8_t len)
{
    uint8_t head[3] = {FRAME_START, type, len};
    uint8_t crc = Frame_Crc8(0, &head[1], 2);
    crc = Frame_Crc8(crc, payload, len);
    int sent = 0;

    // USB: nur ganze Rahmen in den Puffer, sonst verwerfen (Empfaenger synchronisiert ueber 0xA5 + CRC)
    if((ch & CH_USB) && UsbCdc_Configured() && UsbCdc_Free() >= (uint16_t)len + 4) {
        UsbCdc_Write(head, 3);
        UsbCdc_Write(payload, len);
        UsbCdc_Write(&crc, 1);
        sent = 1;
    }
    // BLE: gleicher Bytestrom (SCHNITTSTELLEN 4.1). Der Rahmen geht als Ganzes in den Sendepuffer von ble_app und wird dort
    // in Stuecken gesendet; ist kein Platz, fehlt er als Ganzes (nie Teile).
    if((ch & CH_BLE) && BleApp_Connected() && BleApp_SendFrame(head, payload, len, crc) == 0) sent = 1;
#ifdef PD_DEBUG
    if((ch & CH_DBG) && (type == FT_LOG_TEXT || type == FT_PD_LOG || type == FT_SRC_CAPS) &&
       bridgeSend(head, payload, len, crc) == 0) sent = 1;
#endif
    return sent ? 0 : -1;
}

int Frame_Send(uint8_t type, const uint8_t *payload, uint8_t len)
{
    return Frame_SendCh(CH_ALL, type, payload, len);
}

void Log_Text(const char *s)
{
    uint16_t n = 0;
    while(s[n] && n < 255) n++;
    Frame_Send(FT_LOG_TEXT, (const uint8_t *)s, (uint8_t)n);
}

void Ll_Init(LogLine *l) { l->n = 0; l->buf[0] = 0; }

LATE_RAM static LogLine llShared;              // liegt im RAM der Startfunktionen (Link.ld, .lateram)
LogLine *Ll_Begin(void) { Ll_Init(&llShared); return &llShared; }

static void put(LogLine *l, char c)
{
    if(l->n < sizeof(l->buf) - 1) { l->buf[l->n++] = c; l->buf[l->n] = 0; }
}

void Ll_Str(LogLine *l, const char *s) { while(*s) put(l, *s++); }

void Ll_Hex8(LogLine *l, uint8_t v)
{
    static const char hx[] = "0123456789ABCDEF";
    put(l, '0'); put(l, 'x'); put(l, hx[v >> 4]); put(l, hx[v & 15]);
}

void Ll_Hex16(LogLine *l, uint16_t v)
{
    static const char hx[] = "0123456789ABCDEF";
    put(l, '0'); put(l, 'x');
    for(int8_t i = 12; i >= 0; i -= 4) put(l, hx[(v >> i) & 15]);
}

void Ll_Dec(LogLine *l, int32_t v)
{
    char tmp[11]; uint8_t i = 0;
    uint32_t u = (v < 0) ? (uint32_t)(-v) : (uint32_t)v;
    if(v < 0) put(l, '-');
    do { tmp[i++] = (char)('0' + u % 10); u /= 10; } while(u && i < sizeof(tmp));
    while(i) put(l, tmp[--i]);
}

void Ll_Send(LogLine *l) { Frame_Send(FT_LOG_TEXT, (const uint8_t *)l->buf, l->n); }
