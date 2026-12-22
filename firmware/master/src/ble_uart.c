// GATT-Dienst "PD-Board UART" (siehe ble_uart.h). Aufbau nach WCH gattprofile.c, eigene Umsetzung.
#include "CONFIG.h"
#include "ble_uart.h"

static const uint8_t uuidService[ATT_UUID_SIZE] = PDB_UUID128(PDB_UUID_SERVICE);
static const uint8_t uuidRx[ATT_UUID_SIZE]      = PDB_UUID128(PDB_UUID_RX);
static const uint8_t uuidTx[ATT_UUID_SIZE]      = PDB_UUID128(PDB_UUID_TX);

static const gattAttrType_t serviceAttr = {ATT_UUID_SIZE, uuidService};

static uint8_t rxProps = GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP;
static uint8_t txProps = GATT_PROP_NOTIFY;
static uint8_t rxValue[1];                 // Platzhalter, Daten gehen direkt an den Handler
static uint8_t txValue[1];
static gattCharCfg_t txCccd[1];             // eine Verbindung (wie WCH-Beispiel)

static BleUart_RxHandler rxHandler;

#define TX_VALUE_POS 4                     // Index des TX-Wertes in attrTbl

static gattAttribute_t attrTbl[] = {
    // Dienst
    {{ATT_BT_UUID_SIZE, primaryServiceUUID}, GATT_PERMIT_READ, 0, (uint8_t *)&serviceAttr},
    // RX: Deklaration + Wert
    {{ATT_BT_UUID_SIZE, characterUUID}, GATT_PERMIT_READ, 0, &rxProps},
    {{ATT_UUID_SIZE, uuidRx}, GATT_PERMIT_WRITE, 0, rxValue},
    // TX: Deklaration + Wert + CCCD
    {{ATT_BT_UUID_SIZE, characterUUID}, GATT_PERMIT_READ, 0, &txProps},
    {{ATT_UUID_SIZE, uuidTx}, 0, 0, txValue},
    {{ATT_BT_UUID_SIZE, clientCharCfgUUID}, GATT_PERMIT_READ | GATT_PERMIT_WRITE, 0, (uint8_t *)txCccd},
};

static bStatus_t readCB(uint16_t connHandle, gattAttribute_t *pAttr, uint8_t *pValue,
                        uint16_t *pLen, uint16_t offset, uint16_t maxLen, uint8_t method)
{
    (void)connHandle; (void)pAttr; (void)pValue; (void)offset; (void)maxLen; (void)method;
    *pLen = 0;                             // nichts Lesbares ausser den Deklarationen/CCCD (macht der GATT-Server)
    return ATT_ERR_READ_NOT_PERMITTED;
}

static bStatus_t writeCB(uint16_t connHandle, gattAttribute_t *pAttr, uint8_t *pValue,
                         uint16_t len, uint16_t offset, uint8_t method)
{
    (void)method;
    if(pAttr->type.len == ATT_BT_UUID_SIZE) {
        uint16_t uuid = BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]);
        if(uuid == GATT_CLIENT_CHAR_CFG_UUID) {
            return GATTServApp_ProcessCCCWriteReq(connHandle, pAttr, pValue, len, offset, GATT_CLIENT_CFG_NOTIFY);
        }
        return ATT_ERR_ATTR_NOT_FOUND;
    }
    if(pAttr->pValue == rxValue) {
        if(offset != 0) return ATT_ERR_ATTR_NOT_LONG;
        if(rxHandler && len) rxHandler(connHandle, pValue, len);
        return SUCCESS;
    }
    return ATT_ERR_ATTR_NOT_FOUND;
}

static gattServiceCBs_t serviceCBs = {readCB, writeCB, NULL};

static void connStatusCB(uint16_t connHandle, uint8_t changeType)
{
    if(connHandle == LOOPBACK_CONNHANDLE) return;
    if((changeType == LINKDB_STATUS_UPDATE_REMOVED) ||
       ((changeType == LINKDB_STATUS_UPDATE_STATEFLAGS) && !linkDB_Up(connHandle))) {
        GATTServApp_InitCharCfg(connHandle, txCccd);   // Notify bei Verbindungsende zuruecksetzen
    }
}

uint8_t BleUart_AddService(BleUart_RxHandler onRx)
{
    rxHandler = onRx;
    GATTServApp_InitCharCfg(INVALID_CONNHANDLE, txCccd);
    linkDB_Register(connStatusCB);
    return GATTServApp_RegisterService(attrTbl, GATT_NUM_ATTRS(attrTbl), GATT_MAX_ENCRYPT_KEY_SIZE, &serviceCBs);
}

uint8_t BleUart_NotifyOn(uint16_t connHandle)
{
    return (GATTServApp_ReadCharCfg(connHandle, txCccd) & GATT_CLIENT_CFG_NOTIFY) ? 1 : 0;
}

uint16_t BleUart_Send(uint16_t connHandle, uint16_t mtu, const uint8_t *data, uint16_t len)
{
    if(!BleUart_NotifyOn(connHandle)) return 0;
    uint16_t chunkMax = (mtu > 3) ? (uint16_t)(mtu - 3) : 20;
    uint16_t sent = 0;
    while(sent < len) {
        uint16_t n = len - sent;
        if(n > chunkMax) n = chunkMax;
        attHandleValueNoti_t noti;
        noti.handle = attrTbl[TX_VALUE_POS].handle;
        noti.len = n;
        noti.pValue = GATT_bm_alloc(connHandle, ATT_HANDLE_VALUE_NOTI, n, NULL, 0);
        if(!noti.pValue) break;                                  // kein Puffer frei: Rest spaeter
        tmos_memcpy(noti.pValue, data + sent, n);
        if(GATT_Notification(connHandle, &noti, FALSE) != SUCCESS) {
            GATT_bm_free((gattMsg_t *)&noti, ATT_HANDLE_VALUE_NOTI);
            break;
        }
        sent += n;
    }
    return sent;
}

uint8_t BleUart_NotifyChunk(uint16_t connHandle, const uint8_t *data, uint8_t len)
{
    attHandleValueNoti_t noti;
    noti.handle = attrTbl[TX_VALUE_POS].handle;
    noti.len = len;
    noti.pValue = GATT_bm_alloc(connHandle, ATT_HANDLE_VALUE_NOTI, len, NULL, 0);
    if(!noti.pValue) return 0xFF;                         // kein Sendepuffer frei
    tmos_memcpy(noti.pValue, data, len);
    uint8_t st = GATT_Notification(connHandle, &noti, FALSE);
    if(st != SUCCESS) {
        GATT_bm_free((gattMsg_t *)&noti, ATT_HANDLE_VALUE_NOTI);
        return st ? st : 0xFE;
    }
    return 0;
}
