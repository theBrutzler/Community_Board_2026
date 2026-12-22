#include "CH57x_common.h"
#include "bridge.h"
#include "usb_cdc.h"

#define SIZE 2048                  // Zweierpotenz; der Slave hat genug RAM
static uint8_t  ring[SIZE];
static volatile uint16_t head, tail;
static uint16_t quiet;

__HIGH_CODE void Bridge_Put(uint8_t b)
{
    uint16_t n = (uint16_t)((head + 1) & (SIZE - 1));
    if(n == tail) return;          // voll (PC liest nicht): verwerfen, der PC synchronisiert ueber 0xA5 + CRC
    ring[head] = b;
    head = n;
}

// Eigene LOG_TEXT-Meldung in den Puffer (nur wenn gerade nichts vom Master laeuft)
static void hello(void)
{
    static const char t[] = "Bruecke bereit (Slave), warte auf Daten vom Master";
    uint8_t crc = 0, len = sizeof(t) - 1;
    uint8_t h[3] = {0xA5, 0x07, len};
    for(uint8_t i = 0; i < 2 + len; i++) {
        crc ^= (i < 2) ? h[1 + i] : (uint8_t)t[i - 2];
        for(uint8_t k = 0; k < 8; k++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
    PFIC_DisableIRQ(I2C_IRQn);
    for(uint8_t i = 0; i < 3; i++) Bridge_Put(h[i]);
    for(uint8_t i = 0; i < len; i++) Bridge_Put((uint8_t)t[i]);
    Bridge_Put(crc);
    PFIC_EnableIRQ(I2C_IRQn);
}

void Bridge_Init(void) { UsbCdc_Init(0); }

void Bridge_Tick1ms(void)
{
    if(!UsbCdc_Configured()) { quiet = 0; return; }
    uint16_t h = head;
    if(h != tail) {
        uint16_t run = (uint16_t)((h > tail ? h : SIZE) - tail);
        tail = (uint16_t)((tail + UsbCdc_Write(&ring[tail], run)) & (SIZE - 1));
        quiet = 0;
    } else if(++quiet >= 3000) {   // 3 s Ruhe: Lebenszeichen
        quiet = 0;
        hello();
    }
}
