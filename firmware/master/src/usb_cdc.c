// USB-CDC-ACM-Geraet. Ablauf der Steuer-Transfers nach WCH-Beispiel USB/Device/VendorDefinedDev,
// CDC-Klassenanfragen und Sendepuffer selbst ergaenzt.
// Endpunkte: EP0 Steuerung (64), EP1 IN Interrupt (Notification, sendet nie), EP2 OUT/IN Bulk (64) Daten.
#include "CONFIG.h"
#include "lateram.h"
#include "usb_cdc.h"

#define EP0_SIZE   64
#define DATA_SIZE  64
#define TXBUF_SIZE 256                          // Zweierpotenz

#define CDC_SET_LINE_CODING        0x20
#define CDC_GET_LINE_CODING        0x21
#define CDC_SET_CONTROL_LINE_STATE 0x22

// DMA-Puffer (4-Byte-ausgerichtet, liegen im RAM < 64 KB, R16_UEPx_DMA nimmt die unteren 16 Bit)
LATE_RAM static uint8_t ep0Buf[EP0_SIZE];
LATE_RAM static uint8_t ep2Buf[2 * DATA_SIZE];   // OUT [0..63], IN [64..127]

static const uint8_t devDescr[] = {
    0x12, 0x01, 0x10, 0x01,           // USB 1.1
    0x02, 0x00, 0x00,                 // Klasse CDC
    EP0_SIZE,
    USB_VID & 0xFF, USB_VID >> 8, USB_PID & 0xFF, USB_PID >> 8,
    0x00, 0x01,                       // bcdDevice 1.00
    0x01, 0x02, 0x00,                 // Hersteller, Produkt, keine Seriennummer
    0x01,
};

static const uint8_t cfgDescr[] = {
    0x09, 0x02, 67, 0x00, 0x02, 0x01, 0x00, 0x80, 0x32,     // Konfiguration, 2 Interfaces, 100 mA
    // Interface 0: CDC Communication (ACM)
    0x09, 0x04, 0x00, 0x00, 0x01, 0x02, 0x02, 0x01, 0x00,
    0x05, 0x24, 0x00, 0x10, 0x01,                           // Header 1.10
    0x05, 0x24, 0x01, 0x00, 0x01,                           // Call Management
    0x04, 0x24, 0x02, 0x02,                                 // ACM: Line Coding + Control Line State
    0x05, 0x24, 0x06, 0x00, 0x01,                           // Union: 0 steuert 1
    0x07, 0x05, 0x81, 0x03, 0x08, 0x00, 0xFF,               // EP1 IN Interrupt 8 Byte
    // Interface 1: CDC Data
    0x09, 0x04, 0x01, 0x00, 0x02, 0x0A, 0x00, 0x00, 0x00,
    0x07, 0x05, 0x02, 0x02, DATA_SIZE, 0x00, 0x00,          // EP2 OUT Bulk
    0x07, 0x05, 0x82, 0x02, DATA_SIZE, 0x00, 0x00,          // EP2 IN Bulk
};

static const uint8_t langDescr[] = {0x04, 0x03, 0x09, 0x04};
static const uint8_t manuDescr[] = {18, 0x03, 'P',0,'D',0,'-',0,'B',0,'o',0,'a',0,'r',0,'d',0};
#if defined(USB_BOOTLOADER)              // USB-Bootloader (boot/): gleiche VID/PID, anderer Produktname
static const uint8_t prodDescr[] = {40, 0x03, 'P',0,'D',0,'-',0,'B',0,'o',0,'a',0,'r',0,'d',0,' ',0,
                                    'B',0,'o',0,'o',0,'t',0,'l',0,'o',0,'a',0,'d',0,'e',0,'r',0};
#elif defined(DEBUG_BRIDGE)              // Debug-Bruecke des Slaves (slave/src/bridge.c)
static const uint8_t prodDescr[] = {34, 0x03, 'P',0,'D',0,'-',0,'B',0,'o',0,'a',0,'r',0,'d',0,' ',0,
                                    'B',0,'r',0,'u',0,'e',0,'c',0,'k',0,'e',0};
#else
static const uint8_t prodDescr[] = {32, 0x03, 'P',0,'D',0,'-',0,'B',0,'o',0,'a',0,'r',0,'d',0,' ',0,
                                    'M',0,'a',0,'s',0,'t',0,'e',0,'r',0};
#endif

static uint8_t lineCoding[7] = {0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08};   // 115200 8N1 (nur Ablage)

static volatile uint8_t  devConfig;
static volatile uint8_t  txBusy;
static volatile uint16_t txHead, txTail;       // Head schreibt Anwendung, Tail liest Interrupt
LATE_RAM static uint8_t txBuf[TXBUF_SIZE];

static uint8_t        setupCode;
static uint16_t       setupLen;
static const uint8_t *pDescr;

static UsbCdc_RxHandler rxHandler;

// Naechstes Paket auf EP2 IN starten (im Interrupt oder bei gesperrtem USB-Interrupt aufrufen)
static void kickTx(void)
{
    if(txBusy || !devConfig || txHead == txTail) return;
    uint8_t n = 0;
    while(n < DATA_SIZE && txTail != txHead) {
        ep2Buf[DATA_SIZE + n++] = txBuf[txTail];
        txTail = (txTail + 1) & (TXBUF_SIZE - 1);
    }
    R8_UEP2_T_LEN = n;
    R8_UEP2_CTRL = (R8_UEP2_CTRL & ~MASK_UEP_T_RES) | UEP_T_RES_ACK;
    txBusy = 1;
}

static void endpointsReset(void)
{
    R8_UEP0_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
    R8_UEP1_CTRL = UEP_T_RES_NAK;
    R8_UEP2_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
    txBusy = 0;
}

static void handleSetup(void)
{
    uint8_t len = 0, err = 0;
    PUSB_SETUP_REQ req = (PUSB_SETUP_REQ)ep0Buf;
    uint8_t type = req->bRequestType;

    R8_UEP0_CTRL = RB_UEP_R_TOG | RB_UEP_T_TOG | UEP_R_RES_ACK | UEP_T_RES_NAK;
    setupLen  = req->wLength;
    setupCode = req->bRequest;

    if((type & USB_REQ_TYP_MASK) == USB_REQ_TYP_CLASS) {
        switch(setupCode) {
            case CDC_GET_LINE_CODING:
                memcpy(ep0Buf, lineCoding, 7);
                if(setupLen > 7) setupLen = 7;
                break;
            case CDC_SET_LINE_CODING:          // Daten folgen in der OUT-Phase
            case CDC_SET_CONTROL_LINE_STATE:   // DTR/RTS: nicht ausgewertet
                break;
            default:
                err = 1;
                break;
        }
    } else if((type & USB_REQ_TYP_MASK) == USB_REQ_TYP_STANDARD) {
        switch(setupCode) {
            case USB_GET_DESCRIPTOR: {
                uint8_t dlen = 0;
                switch(req->wValue >> 8) {
                    case USB_DESCR_TYP_DEVICE: pDescr = devDescr; dlen = sizeof(devDescr); break;
                    case USB_DESCR_TYP_CONFIG: pDescr = cfgDescr; dlen = sizeof(cfgDescr); break;
                    case USB_DESCR_TYP_STRING:
                        switch(req->wValue & 0xFF) {
                            case 0: pDescr = langDescr; dlen = sizeof(langDescr); break;
                            case 1: pDescr = manuDescr; dlen = sizeof(manuDescr); break;
                            case 2: pDescr = prodDescr; dlen = sizeof(prodDescr); break;
                            default: err = 1; break;
                        }
                        break;
                    default: err = 1; break;
                }
                if(!err) {
                    if(setupLen > dlen) setupLen = dlen;
                    len = (setupLen >= EP0_SIZE) ? EP0_SIZE : setupLen;
                    memcpy(ep0Buf, pDescr, len);
                    pDescr += len;
                }
                break;
            }
            case USB_SET_ADDRESS:
                setupLen = req->wValue & 0xFF;          // Adresse merken, gilt nach der Status-Phase
                break;
            case USB_GET_CONFIGURATION:
                ep0Buf[0] = devConfig;
                if(setupLen > 1) setupLen = 1;
                break;
            case USB_SET_CONFIGURATION:
                devConfig = req->wValue & 0xFF;
                break;
            case USB_GET_INTERFACE:
                ep0Buf[0] = 0;
                if(setupLen > 1) setupLen = 1;
                break;
            case USB_SET_INTERFACE:
                break;
            case USB_GET_STATUS:
                ep0Buf[0] = 0; ep0Buf[1] = 0;
                if(setupLen > 2) setupLen = 2;
                break;
            case USB_CLEAR_FEATURE:
                if((type & USB_REQ_RECIP_MASK) == USB_REQ_RECIP_ENDP) {
                    switch(req->wIndex & 0xFF) {
                        case 0x82: R8_UEP2_CTRL = (R8_UEP2_CTRL & ~(RB_UEP_T_TOG | MASK_UEP_T_RES)) | UEP_T_RES_NAK; txBusy = 0; break;
                        case 0x02: R8_UEP2_CTRL = (R8_UEP2_CTRL & ~(RB_UEP_R_TOG | MASK_UEP_R_RES)) | UEP_R_RES_ACK; break;
                        case 0x81: R8_UEP1_CTRL = (R8_UEP1_CTRL & ~(RB_UEP_T_TOG | MASK_UEP_T_RES)) | UEP_T_RES_NAK; break;
                        default: err = 1; break;
                    }
                }
                break;
            default:
                err = 1;
                break;
        }
    } else {
        err = 1;
    }

    if(err) {
        R8_UEP0_CTRL = RB_UEP_R_TOG | RB_UEP_T_TOG | UEP_R_RES_STALL | UEP_T_RES_STALL;
        return;
    }
    if(type & 0x80) {                                   // Daten zum Host
        if(setupCode != USB_GET_DESCRIPTOR) len = (setupLen > EP0_SIZE) ? EP0_SIZE : setupLen;
        setupLen -= len;
    } else {
        len = 0;                                        // Daten vom Host oder keine: Status-Phase vorbereiten
    }
    R8_UEP0_T_LEN = len;
    R8_UEP0_CTRL = RB_UEP_R_TOG | RB_UEP_T_TOG | UEP_R_RES_ACK | UEP_T_RES_ACK;   // DATA1
}

__INTERRUPT
void USB_IRQHandler(void)
{
    uint8_t intflag = R8_USB_INT_FG;

    if(intflag & RB_UIF_TRANSFER) {
        if((R8_USB_INT_ST & MASK_UIS_TOKEN) != MASK_UIS_TOKEN) {
            switch(R8_USB_INT_ST & (MASK_UIS_TOKEN | MASK_UIS_ENDP)) {
                case UIS_TOKEN_IN | 0:
                    if(setupCode == USB_GET_DESCRIPTOR) {
                        uint8_t len = (setupLen >= EP0_SIZE) ? EP0_SIZE : setupLen;
                        memcpy(ep0Buf, pDescr, len);
                        setupLen -= len;
                        pDescr += len;
                        R8_UEP0_T_LEN = len;
                        R8_UEP0_CTRL ^= RB_UEP_T_TOG;
                    } else if(setupCode == USB_SET_ADDRESS) {
                        R8_USB_DEV_AD = (R8_USB_DEV_AD & RB_UDA_GP_BIT) | (uint8_t)setupLen;
                        R8_UEP0_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
                    } else {
                        R8_UEP0_T_LEN = 0;
                        R8_UEP0_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
                    }
                    break;
                case UIS_TOKEN_OUT | 0:
                    if(setupCode == CDC_SET_LINE_CODING && R8_USB_RX_LEN >= 7) {
                        memcpy(lineCoding, ep0Buf, 7);
                    }
                    break;
                case UIS_TOKEN_OUT | 2:
                    if(R8_USB_INT_ST & RB_UIS_TOG_OK) {
                        R8_UEP2_CTRL ^= RB_UEP_R_TOG;
                        if(rxHandler) rxHandler(ep2Buf, R8_USB_RX_LEN);
                    }
                    break;
                case UIS_TOKEN_IN | 2:
                    R8_UEP2_CTRL ^= RB_UEP_T_TOG;
                    R8_UEP2_CTRL = (R8_UEP2_CTRL & ~MASK_UEP_T_RES) | UEP_T_RES_NAK;
                    txBusy = 0;
                    kickTx();
                    break;
                case UIS_TOKEN_IN | 1:
                    R8_UEP1_CTRL = (R8_UEP1_CTRL & ~MASK_UEP_T_RES) | UEP_T_RES_NAK;
                    break;
                default:
                    break;
            }
            R8_USB_INT_FG = RB_UIF_TRANSFER;
        }
        if(R8_USB_INT_ST & RB_UIS_SETUP_ACT) {
            handleSetup();
            R8_USB_INT_FG = RB_UIF_TRANSFER;
        }
    } else if(intflag & RB_UIF_BUS_RST) {
        R8_USB_DEV_AD = 0;
        devConfig = 0;
        endpointsReset();
        R8_USB_INT_FG = RB_UIF_BUS_RST;
    } else if(intflag & RB_UIF_SUSPEND) {
        R8_USB_INT_FG = RB_UIF_SUSPEND;
    } else {
        R8_USB_INT_FG = intflag;
    }
}

void UsbCdc_Init(UsbCdc_RxHandler onRx)
{
    rxHandler = onRx;
    txHead = txTail = 0;
    devConfig = 0;

    R8_USB_CTRL = 0x00;
    R8_UEP4_1_MOD = RB_UEP1_TX_EN;                              // EP1 nur IN (Notification)
    R8_UEP2_3_MOD = RB_UEP2_RX_EN | RB_UEP2_TX_EN;              // EP2 OUT + IN
    R16_UEP0_DMA = (uint16_t)(uint32_t)ep0Buf;
    R16_UEP1_DMA = (uint16_t)(uint32_t)ep0Buf;                  // EP1 sendet nie, braucht keinen eigenen Puffer
    R16_UEP2_DMA = (uint16_t)(uint32_t)ep2Buf;
    endpointsReset();

    R8_USB_DEV_AD = 0x00;
    R8_USB_CTRL = RB_UC_DEV_PU_EN | RB_UC_INT_BUSY | RB_UC_DMA_EN;
    R16_PIN_ALTERNATE |= RB_PIN_USB_EN | RB_UDP_PU_EN;
    R8_USB_INT_FG = 0xFF;
    R8_UDEV_CTRL = RB_UD_PD_DIS | RB_UD_PORT_EN;
    R8_USB_INT_EN = RB_UIE_SUSPEND | RB_UIE_BUS_RST | RB_UIE_TRANSFER;
    PFIC_EnableIRQ(USB_IRQn);
}

uint8_t UsbCdc_Configured(void) { return devConfig != 0; }

uint16_t UsbCdc_Free(void)
{
    return (uint16_t)((txTail - txHead - 1) & (TXBUF_SIZE - 1));
}

uint16_t UsbCdc_Write(const uint8_t *data, uint16_t len)
{
    uint16_t n = 0;
    while(n < len && UsbCdc_Free()) {
        txBuf[txHead] = data[n++];
        txHead = (txHead + 1) & (TXBUF_SIZE - 1);
    }
    PFIC_DisableIRQ(USB_IRQn);
    kickTx();
    PFIC_EnableIRQ(USB_IRQn);
    return n;
}

void UsbCdc_RxHold(uint8_t hold)
{
    uint8_t r = hold ? UEP_R_RES_NAK : UEP_R_RES_ACK;
    PFIC_DisableIRQ(USB_IRQn);
    R8_UEP2_CTRL = (R8_UEP2_CTRL & ~MASK_UEP_R_RES) | r;
    PFIC_EnableIRQ(USB_IRQn);
}
