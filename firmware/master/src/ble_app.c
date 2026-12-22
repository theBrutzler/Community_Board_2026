// BLE-Peripheral des Masters. Ablauf nach WCH-Beispiel peripheral.c, auf das Noetige gekuerzt.
#include "CONFIG.h"
#include "lateram.h"
#include "taskreg.h"
#include "ble_uart.h"
#include "ble_app.h"
#include "proto.h"

#define EVT_START_DEVICE   0x0001
#define EVT_PARAM_UPDATE   0x0002
#define EVT_READ_RSSI      0x0004
#define EVT_TX             0x0008

#define ADV_INTERVAL       160      // 625 us -> 100 ms
#define CONN_INT_MIN       12       // 1,25 ms -> 15 ms
#define CONN_INT_MAX       40       // 1,25 ms -> 50 ms
#define CONN_LATENCY       0
#define CONN_TIMEOUT       200      // 10 ms -> 2 s
#define PARAM_UPDATE_DELAY 3200     // 625 us -> 2 s nach Verbindungsaufbau
#define RSSI_PERIOD        1600     // 625 us -> 1 s
#define TX_RING_SIZE       160      // Sendepuffer fuer ganze Rahmen: groesster Rahmen LOG_TEXT 124 B; DISPLAY seit Format 2 nur 22 B
#define TX_CHUNK_MAX       20       // Nutzdaten je Notify (ATT-MTU 23 - 3)
#define TX_CHUNKS_PER_RUN  3        // Stuecke je Aufruf des Sende-Ereignisses (Ereignis kurz halten)
#define TX_RETRY_TICKS     8        // 625 us -> 5 ms, bis erneut versucht wird

static uint8_t  taskId = INVALID_TASK_ID;
static uint16_t connHandle = GAP_CONNHANDLE_INIT;
static uint16_t mtu = ATT_MTU_SIZE;
static int8_t   rssi;

LATE_RAM static uint8_t  txRing[TX_RING_SIZE];
static uint16_t txHead, txTail, txCount;
static uint16_t framesDropped;
static uint8_t  authorized;     // Verbindung per Tastendruck bestaetigt (SCHNITTSTELLEN 4.4), je Verbindung neu

// Werbung: Flags + 128-Bit-Dienst-UUID (fuer den Filter in Web Bluetooth)
static uint8_t advertData[] = {
    0x02, GAP_ADTYPE_FLAGS, GAP_ADTYPE_FLAGS_GENERAL | GAP_ADTYPE_FLAGS_BREDR_NOT_SUPPORTED,
    0x11, GAP_ADTYPE_128BIT_COMPLETE,
    0x1c, 0x49, 0xfb, 0x63, 0xbc, 0x77, 0x5c, 0x82, 0xdc, 0x4c, 0x2b, 0x43, 0x01, 0x00, 0x64, 0x01,
};
// Scan-Antwort: Name
#define BLE_NAME "theBrutzler Penoid"                   // 18 Zeichen (max. 21, Scan-Antwort max. 29)
static uint8_t scanRspData[2 + sizeof(BLE_NAME) - 1] = {
    sizeof(BLE_NAME), GAP_ADTYPE_LOCAL_NAME_COMPLETE,      // Laenge = Typ + Zeichen
};
static uint8_t deviceName[GAP_DEVICE_NAME_LEN] = BLE_NAME;

static void txClear(void) { txHead = txTail = txCount = 0; }

static void rssiCB(uint16_t handle, int8_t value)
{
    if(handle == connHandle) rssi = value;
}

static void paramUpdateCB(uint16_t handle, uint16_t interval, uint16_t latency, uint16_t timeout)
{
    (void)handle; (void)interval; (void)latency; (void)timeout;
}

static void startAdvertising(void)
{
    uint8_t on = TRUE;
    GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(uint8_t), &on);
}

static void stateCB(gapRole_States_t newState, gapRoleEvent_t *pEvent)
{
    switch(newState & GAPROLE_STATE_ADV_MASK) {
        case GAPROLE_STARTED: {
            uint8_t ownAddr[6];
            GAPRole_GetParameter(GAPROLE_BD_ADDR, ownAddr);
            GAP_ConfigDeviceAddr(ADDRTYPE_STATIC, ownAddr);
            break;
        }
        case GAPROLE_CONNECTED:
            if(pEvent->gap.opcode == GAP_LINK_ESTABLISHED_EVENT) {
                if(connHandle != GAP_CONNHANDLE_INIT) {          // nur eine Verbindung
                    GAPRole_TerminateLink(pEvent->linkCmpl.connectionHandle);
                    break;
                }
                connHandle = pEvent->linkCmpl.connectionHandle;
                mtu = ATT_MTU_SIZE;
                rssi = 0;
                authorized = 0;
                txClear();
                tmos_start_task(taskId, EVT_PARAM_UPDATE, PARAM_UPDATE_DELAY);
                tmos_start_task(taskId, EVT_READ_RSSI, RSSI_PERIOD);
            }
            break;
        case GAPROLE_ADVERTISING:
        case GAPROLE_WAITING:
            if(pEvent->gap.opcode == GAP_LINK_TERMINATED_EVENT &&
               pEvent->linkTerminate.connectionHandle == connHandle) {
                connHandle = GAP_CONNHANDLE_INIT;
                rssi = 0;
                authorized = 0;
                txClear();
                tmos_stop_task(taskId, EVT_PARAM_UPDATE);
                tmos_stop_task(taskId, EVT_READ_RSSI);
                startAdvertising();
            }
            break;
        default:
            break;
    }
}

static gapRolesCBs_t roleCBs = {stateCB, rssiCB, paramUpdateCB};
static gapBondCBs_t  bondCBs = {NULL, NULL, NULL};

static uint16_t processEvent(uint8_t task_id, uint16_t events)
{
    (void)task_id;
    if(events & SYS_EVENT_MSG) {
        uint8_t *pMsg = tmos_msg_receive(taskId);
        if(pMsg) {
            tmos_event_hdr_t *hdr = (tmos_event_hdr_t *)pMsg;
            if(hdr->event == GATT_MSG_EVENT) {
                gattMsgEvent_t *g = (gattMsgEvent_t *)pMsg;
                if(g->method == ATT_MTU_UPDATED_EVENT) mtu = g->msg.mtuEvt.MTU;
            }
            tmos_msg_deallocate(pMsg);
        }
        return events ^ SYS_EVENT_MSG;
    }
    if(events & EVT_START_DEVICE) {
        GAPRole_PeripheralStartDevice(taskId, &bondCBs, &roleCBs);
        return events ^ EVT_START_DEVICE;
    }
    if(events & EVT_PARAM_UPDATE) {
        if(connHandle != GAP_CONNHANDLE_INIT)
            GAPRole_PeripheralConnParamUpdateReq(connHandle, CONN_INT_MIN, CONN_INT_MAX,
                                                 CONN_LATENCY, CONN_TIMEOUT, taskId);
        return events ^ EVT_PARAM_UPDATE;
    }
    if(events & EVT_TX) {
        // Sendepuffer in Stuecken leeren, mit Flusskontrolle: nur entfernen, was der Stack angenommen hat
        if(connHandle == GAP_CONNHANDLE_INIT || !BleUart_NotifyOn(connHandle)) {
            txClear();                                   // niemand hoert zu: nichts liegen lassen (sonst halbe Rahmen)
            return events ^ EVT_TX;
        }
        for(uint8_t run = 0; run < TX_CHUNKS_PER_RUN && txCount; run++) {
            uint8_t  tmp[TX_CHUNK_MAX];
            uint16_t lim = (mtu > 3) ? (uint16_t)(mtu - 3) : TX_CHUNK_MAX;
            uint16_t n = (lim < TX_CHUNK_MAX) ? lim : TX_CHUNK_MAX;
            if(n > txCount) n = txCount;
            for(uint8_t k = 0; k < n; k++) tmp[k] = txRing[(txTail + k) % TX_RING_SIZE];
            if(BleUart_NotifyChunk(connHandle, tmp, (uint8_t)n) != 0) break;   // Stack voll: spaeter erneut
            txTail = (txTail + n) % TX_RING_SIZE;
            txCount -= n;
        }
        if(txCount) tmos_start_task(taskId, EVT_TX, TX_RETRY_TICKS);
        return events ^ EVT_TX;
    }
    if(events & EVT_READ_RSSI) {
        if(connHandle != GAP_CONNHANDLE_INIT) {
            GAPRole_ReadRssiCmd(connHandle);
            tmos_start_task(taskId, EVT_READ_RSSI, RSSI_PERIOD);
        }
        return events ^ EVT_READ_RSSI;
    }
    return 0;
}

void BleApp_Init(void)
{
    taskId = TaskReg(processEvent);
    tmos_memcpy(&scanRspData[2], BLE_NAME, sizeof(BLE_NAME) - 1);

    uint8_t  advOn  = TRUE;
    uint16_t intMin = CONN_INT_MIN, intMax = CONN_INT_MAX;
    GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(uint8_t), &advOn);
    GAPRole_SetParameter(GAPROLE_ADVERT_DATA, sizeof(advertData), advertData);
    GAPRole_SetParameter(GAPROLE_SCAN_RSP_DATA, sizeof(scanRspData), scanRspData);
    GAPRole_SetParameter(GAPROLE_MIN_CONN_INTERVAL, sizeof(uint16_t), &intMin);
    GAPRole_SetParameter(GAPROLE_MAX_CONN_INTERVAL, sizeof(uint16_t), &intMax);
    GAP_SetParamValue(TGAP_DISC_ADV_INT_MIN, ADV_INTERVAL);
    GAP_SetParamValue(TGAP_DISC_ADV_INT_MAX, ADV_INTERVAL);

    // Kein Pairing, kein Bonding (SCHNITTSTELLEN 4.4: Autorisierung per Tastendruck am Board)
    uint8_t pairMode = GAPBOND_PAIRING_MODE_NO_PAIRING;
    uint8_t off = FALSE;
    GAPBondMgr_SetParameter(GAPBOND_PERI_PAIRING_MODE, sizeof(uint8_t), &pairMode);
    GAPBondMgr_SetParameter(GAPBOND_PERI_MITM_PROTECTION, sizeof(uint8_t), &off);
    GAPBondMgr_SetParameter(GAPBOND_PERI_BONDING_ENABLED, sizeof(uint8_t), &off);

    GGS_AddService(GATT_ALL_SERVICES);
    GATTServApp_AddService(GATT_ALL_SERVICES);
#ifndef NO_PROTO
    BleUart_AddService(Proto_BleRx);                // Befehle der App (CMD) -> proto.c
#else
    BleUart_AddService(0);
#endif
    GGS_SetParameter(GGS_DEVICE_NAME_ATT, GAP_DEVICE_NAME_LEN, deviceName);

    tmos_set_event(taskId, EVT_START_DEVICE);
}

uint8_t BleApp_Connected(void) { return connHandle != GAP_CONNHANDLE_INIT; }
int8_t  BleApp_Rssi(void)      { return rssi; }

uint16_t BleApp_FramesDropped(void) { return framesDropped; }
uint8_t  BleApp_Authorized(void)    { return connHandle != GAP_CONNHANDLE_INIT && authorized; }
void     BleApp_Authorize(void)     { if(connHandle != GAP_CONNHANDLE_INIT) authorized = 1; }

int BleApp_SendFrame(const uint8_t *head3, const uint8_t *payload, uint8_t len, uint8_t crc)
{
    uint16_t total = (uint16_t)len + 4;
    if(connHandle == GAP_CONNHANDLE_INIT || !BleUart_NotifyOn(connHandle)) return -1;   // kein Empfaenger: nicht zaehlen
    if(total > TX_RING_SIZE - txCount) { framesDropped++; return -1; }                   // voll: ganzen Rahmen auslassen
    for(uint8_t k = 0; k < 3; k++) { txRing[txHead] = head3[k]; txHead = (txHead + 1) % TX_RING_SIZE; }
    for(uint16_t k = 0; k < len; k++) { txRing[txHead] = payload[k]; txHead = (txHead + 1) % TX_RING_SIZE; }
    txRing[txHead] = crc; txHead = (txHead + 1) % TX_RING_SIZE;
    txCount += total;
    tmos_set_event(taskId, EVT_TX);
    return 0;
}
