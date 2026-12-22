// PD-Senke am Eingangsport (Master): Quelle erkennen, Source_Capabilities lesen, 5-V-Vertrag schliessen,
// Mitschnitt (PD_LOG) fuer die App. Nachrichten werden im Komparator-Interrupt beantwortet (pdlib/pd_phy).
// Ohne Labormodus wird 5 V (erstes PDO) angefordert, im Labormodus die Sollspannung (Fest oder PPS).
#ifndef PD_SINK_H
#define PD_SINK_H
#include <stdint.h>

void    Pd_Init(void);                          // nach LateRam_Clear() (Puffer liegen in LATE_RAM)
void    Pd_Poll10ms(void);                      // aus einem 10-ms-Task: CC-Erkennung, Zeit, Meldungen
uint8_t Pd_HasSource(void);                     // Rp an CC1 oder CC2
uint8_t Pd_Contract(uint16_t *mv, uint16_t *ma);   // 1 = Vertrag steht
uint8_t Pd_ContractPps(void);                   // 1 = Vertrag steht und ist PPS (sonst Fest)
// Gewuenschte Spannung/Strom (mV, mA; Strom 0 = wie angeboten). Fest bei genau passender Spannung, sonst PPS.
// Die Anfrage geht im 10-ms-Task raus, immer nur eine zugleich; Nicht-Angebotenes bleibt beim bisherigen Vertrag.
void    Pd_SetTarget(uint16_t mv, uint16_t ma);
uint8_t Pd_CapsKnown(void);                     // Source_Capabilities bekannt
uint8_t Pd_Offered(uint16_t mv);                // 1 = angeboten (oder noch keine Capabilities bekannt)
uint16_t Pd_NextVoltage(uint16_t cur, int8_t dir, uint16_t lo, uint16_t hi);   // 0 = keine
uint8_t Pd_SrcCaps(uint32_t *pdo);              // pdo[7], Rueckgabe: Anzahl
uint8_t Pd_CapsSeq(void);                       // zaehlt bei jeder Aenderung der Source_Capabilities
uint16_t Pd_Retries(void);

// Mitschnitt an die App: je Weg ein Lesezeiger
void    Pd_LogRewind(uint8_t ch);               // ch = CH_USB/CH_BLE: alles noch Gespeicherte erneut senden
void    Pd_LogSkip(uint8_t ch);                 // Weg nicht verbunden: nichts vormerken
void    Pd_LogSend(uint8_t ch);                 // hoechstens einen Eintrag senden (PD_LOG)

#endif
