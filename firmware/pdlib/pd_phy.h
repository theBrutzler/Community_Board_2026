// USB-PD Bitebene und Protokollschicht auf dem CH572 (CC-Empfang ueber Komparator -> Timer-Capture mit DMA,
// Senden ueber 74LVC125, SCHNITTSTELLEN 1.3/1.4). Empfang, GoodCRC und Antworten laufen im Komparator-Interrupt.
#ifndef PD_PHY_H
#define PD_PHY_H
#include "pd_codec.h"

// Wird im Interrupt aufgerufen, nachdem eine SOP-Nachricht empfangen und mit GoodCRC bestaetigt wurde
// (GoodCRC selbst wird nicht gemeldet). Darf PdPhy_Send() benutzen.
typedef void (*PdRxHandler)(uint16_t header, const uint32_t *obj);
// Mitschnitt: jede gesehene oder gesendete Nachricht (tx = 1), auch GoodCRC. Aus dem Interrupt.
typedef void (*PdLogHandler)(uint8_t tx, uint8_t sop, uint16_t header, const uint32_t *obj);

typedef struct {
    uint16_t rxOk, rxBad;          // Nachrichten mit richtiger / falscher CRC
    uint16_t txOk, txRetry;        // gesendet und bestaetigt / Wiederholungen
    uint16_t hardResets;
    uint16_t shortAvg, longAvg;    // gemessene Intervalle der letzten Nachricht in Timer-Takten (Diagnose Verzerrung)
} PdStats;

void PdPhy_Init(PdRxHandler rx, PdLogHandler log);
// CC-Leitungen pruefen (aus der Hauptschleife, nicht aus dem Interrupt). Rueckgabe: 0 keine Quelle, 1 = CC1, 2 = CC2.
// *level: 1 Standardstrom, 2 = 1,5 A, 3 = 3 A (Rp der Quelle)
uint8_t PdPhy_Detect(uint8_t *level);
void    PdPhy_Listen(uint8_t cc);          // auf dieser CC-Leitung empfangen (0 = aus)
// SOP-Nachricht senden, auf GoodCRC warten, bis zu 2 Wiederholungen. Nur aus dem Rx-Handler. 0 = bestaetigt
// Nach einer unbestaetigten Aussendung: auch eine Wiederholung der letzten Nachricht wieder bearbeiten
void    PdPhy_ForgetRxId(void);
int     PdPhy_Send(uint16_t header, const uint32_t *obj);
void    PdPhy_Stats(PdStats *s);
uint8_t PdPhy_Busy(void);                  // seit kurzem Flanken auf CC (dann nicht umschalten)
void    PdPhy_SetRole(uint8_t source);     // 0 = Senke/UFP (Vorgabe), 1 = Quelle/DFP: Rollenbits im GoodCRC
// Quellenbetrieb (Rp am Port): Zustand einer CC-Leitung, aus der Hauptschleife, nicht waehrend einer Nachricht.
// 0 = unter 0,4 V (Ra/kurz), 1 = Rd (0,4 bis 1,6 V), 2 = offen (ueber 1,6 V). Annahme Rp 12 kOhm (1,5 A).
uint8_t PdPhy_CcClass(uint8_t cc);
void    PdPhy_Rearm(void);                 // Timer/DMA neu einrichten (nach Fremdnutzung des Timers, z. B. Summer)
void    PdPhy_SendHardReset(void);         // Hard-Reset-Signalisierung auf der aktiven CC-Leitung (Hauptschleife)

#ifdef PD_DEBUG                             // nur zur Fehlersuche (make -C master dbg)
#define PD_CAP_N 96
typedef struct {
    uint32_t irqs, edges;                   // Komparator-Interrupts, ausgewertete Flanken
    uint16_t gcUs;                          // Ende der empfangenen Nachricht bis Beginn des eigenen GoodCRC
    uint16_t gcA, gcB, gcMax;               // dasselbe in Stufen: nach receive(), nach dem Kodieren; hoechster gcUs
    uint8_t  selfSeq, selfCc, selfN;        // eigene Aussendung im Empfangspuffer: Anzahl gueltiger Flanken
    uint16_t selfShort[2], selfLong[2];     // mittlere Intervalle je Pegel
    volatile uint8_t capReady, capN;        // Mitschnitt: Anfang einer Nachricht
    int8_t   capResult;                     // Ergebnis des Dekoders dazu (PD_MSG, PD_BAD, ...)
    uint8_t  cap[PD_CAP_N];                 // Intervalle in 4-Takte-Schritten (40 ns), 255 = laenger
} PdDebug;
extern PdDebug pdDbg;
void     PdPhy_SelfTest(uint8_t cc);        // GoodCRC auf CC senden und selbst mitmessen (nur ohne Netzteil)
uint8_t  PdPhy_RingPos(void);               // Schreibposition des Flankenpuffers (0..63)
uint16_t PdPhy_Voltage(uint8_t cc);         // Spannung an CC in 100-mV-Stufen (bis 1600), 0 = unter 100 mV
#endif

#endif
