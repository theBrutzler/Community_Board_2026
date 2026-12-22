#include "CONFIG.h"
#include "board.h"
#include "xl9535.h"
#include "frame.h"
#include "ble_app.h"
#include "proto.h"
#include "keys.h"
#include "lab.h"
#include "leds.h"
#ifndef NO_TAMA
#include "tama/tama_port.h"
#endif

#define KEYS_MASK     (XL_KEY_U_UP | XL_KEY_U_DN | XL_KEY_I_UP | XL_KEY_I_DN | XL_KEY_OUT)

static uint8_t    stable;         // entprellter Zustand (1 = gedrueckt)
static uint8_t    last;           // letzter Rohwert
static uint8_t    cnt;            // gleiche Rohwerte in Folge

uint8_t Keys_State(void) { return stable; }

// Zuordnung Bit im Expander-Port (XL_KEY_*) -> Taste (KEY_*): gleiche Reihenfolge, Bit n = Taste n
#define LONG_TICKS    50          // 20-ms-Ticks bis "langer Druck" = 1,0 s
#define REPEAT_START  25          // Auto-Repeat nach 0,5 s
#define REPEAT_EVERY  5           // dann alle 100 ms

static uint8_t  held[KEY_COUNT];       // Ticks, die die Taste gehalten wird
static uint8_t  longMask;              // Bit n: Taste n ist >= 1 s gedrueckt (Langdruck erkannt)
static uint8_t  consumed;              // Bit n: Druck wurde fuer etwas anderes verbraucht (z. B. Bluetooth-Bestaetigung)
static uint8_t  lastSentState = 0xFF, lastSentLong = 0xFF;

static void sendKeyFrame(void)
{
    uint8_t d[2] = {stable, longMask};
    if(d[0] == lastSentState && d[1] == lastSentLong) return;
    lastSentState = d[0]; lastSentLong = d[1];
    Frame_Send(FT_KEY, d, 2);                                  // an alle verbundenen Wege (SCHNITTSTELLEN 4.5)
}

void Keys_ResendState(void) { lastSentState = lastSentLong = 0xFF; sendKeyFrame(); }   // auf GET_FULL_STATE

// Ausfuehren, was eine echte Taste bewirkt. Ergebnis wird nur protokolliert, die App sieht es in MEAS/STATUS.
static void doKey(uint8_t key, uint8_t kind)
{
    uint8_t before = Lab_Active();
    (void)Lab_Key(key, kind);
    if(before != Lab_Active()) Proto_RequestStatus();
}

static void onPress(uint8_t key)
{
    // "Spannung minus" bestaetigt zuerst eine wartende Bluetooth-Verbindung (SCHNITTSTELLEN 4.4) und wird dafuer verbraucht.
    if(key == KEY_VMINUS && BleApp_Connected() && !BleApp_Authorized()) {
        BleApp_Authorize();
        consumed |= (uint8_t)(1u << key);
        Log_Text("BLE-Verbindung autorisiert (Taste U-)");
        Proto_RequestStatus();
        return;
    }
    if(key != KEY_LAB) doKey(key, KIND_SHORT);                 // V+/V-/I+/I-: ein Schritt sofort. LABOR-Taste: erst beim Loslassen/Langdruck
}

static void onRelease(uint8_t key, uint8_t wasLong)
{
    if(key == KEY_LAB && !wasLong && !(consumed & (1u << key))) doKey(KEY_LAB, KIND_SHORT);    // kurzer Druck wirkt beim Loslassen
    consumed &= (uint8_t)~(1u << key);
}

void Keys_Poll(void)
{
    uint8_t v;
    if(Xl9535_Read(XL_REG_IN1, &v) != 0) return;
    uint8_t raw = (uint8_t)(~v & KEYS_MASK);                    // gedrueckt = 0 -> Bit 1
    if(raw == last) { if(cnt < 255) cnt++; } else { last = raw; cnt = 0; }
    if(cnt >= 2 && raw != stable) {                             // 3 gleiche Werte in Folge = 60 ms entprellt
        uint8_t pressed  = (uint8_t)(raw & ~stable);            // neu gedrueckt
        uint8_t released = (uint8_t)(stable & ~raw);            // neu losgelassen
        uint8_t oldLong  = longMask;
        stable = raw;
        for(uint8_t b = 0; b < KEY_COUNT; b++) {
            if(pressed & (1u << b))  { held[b] = 0; onPress(b); }
            if(released & (1u << b)) { onRelease(b, (oldLong >> b) & 1); held[b] = 0; longMask &= (uint8_t)~(1u << b); }
        }
    }
#ifndef NO_TAMA
    // V+ und V- gleichzeitig 0,2 s gehalten: Ausgang aus, Neustart in Tamaguino. Erst scharf, wenn beide einmal
    // losgelassen waren (sonst startet es nach der Rueckkehr aus dem Spiel gleich wieder).
    {
        static uint8_t armed, both;
        const uint8_t combo = XL_KEY_U_UP | XL_KEY_U_DN;
        if((stable & combo) == 0) armed = 1;
        if(armed && (stable & combo) == combo) {
            consumed |= (uint8_t)((1u << KEY_VPLUS) | (1u << KEY_VMINUS));     // kein Auto-Repeat mehr
            if(++both >= 10) {
                Lab_Output(0);
                Log_Text("Tamaguino startet (V+ und V-)");
                Leds_Off();
                Tama_Start();                                   // kehrt nicht zurueck
            }
        } else both = 0;
    }
#endif
    // Haltezeit: Langdruck und Auto-Repeat
    for(uint8_t b = 0; b < KEY_COUNT; b++) {
        if(!(stable & (1u << b))) continue;
        if(held[b] < 255) held[b]++;
        if(held[b] == LONG_TICKS) {
            longMask |= (uint8_t)(1u << b);
            if(b == KEY_LAB && !(consumed & (1u << b))) doKey(KEY_LAB, KIND_LONG);   // Labormodus ein/aus
        }
        if(b != KEY_LAB && !(consumed & (1u << b)) && held[b] >= REPEAT_START && ((held[b] - REPEAT_START) % REPEAT_EVERY) == 0)
            doKey(b, KIND_SHORT);                               // Auto-Repeat fuer V+/V-/I+/I-
    }
    sendKeyFrame();                                              // nur bei Aenderung von Zustand oder Langdruck
}
