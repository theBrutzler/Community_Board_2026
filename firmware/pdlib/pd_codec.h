// USB-PD Bitebene ohne Hardwarebezug (am PC testbar, tools/pdtest): 4b5b, K-Codes, CRC-32, BMC-Intervalle <-> Bits.
#ifndef PD_CODEC_H
#define PD_CODEC_H
#include <stdint.h>

#define PD_MAX_OBJ    7
#define PD_MAX_BYTES  34                    // Header 2 + 7 Objekte + CRC 4
#define PD_MAX_SYM    (4 + 2 * PD_MAX_BYTES + 1)   // SOP, Daten, EOP

// Art des Rahmens (auch Wert "SOP" im PD-Mitschnitt)
#define PD_SOP         0
#define PD_SOP1        1                    // SOP' (Kabel)
#define PD_SOP2        2                    // SOP''
#define PD_SOP_HRESET  3
#define PD_SOP_CRESET  4

// Ergebnis von PdDec_Interval
#define PD_NONE        0
#define PD_MSG         1                    // vollstaendige Nachricht mit richtiger CRC (sop, data, len)
#define PD_HARD_RESET  2
#define PD_BAD        (-1)                  // Rahmen abgebrochen oder CRC falsch

// Header-Felder
#define PD_HDR_TYPE(h)   ((h) & 0x1F)
#define PD_HDR_REV(h)    (((h) >> 6) & 3)   // 0 = 1.0, 1 = 2.0, 2 = 3.x
#define PD_HDR_ID(h)     (((h) >> 9) & 7)
#define PD_HDR_NOBJ(h)   (((h) >> 12) & 7)
#define PD_HDR_EXT(h)    (((h) >> 15) & 1)

typedef struct {
    uint32_t sh;                            // letzte 20 Bit (Suche nach SOP)
    uint8_t  inData, half, nbit, sym, nib;  // nib = empfangene Halbbytes
    uint8_t  sop;
    uint8_t  len;                           // bei PD_MSG: Bytes ohne CRC (Header + Objekte)
    uint8_t  data[PD_MAX_BYTES];
} PdDec;

void PdDec_Reset(PdDec *d);
// Ein Pegel-Intervall (Zeit zwischen zwei Flanken) verarbeiten. thr = Grenze kurz/lang in Timer-Takten.
int  PdDec_Interval(PdDec *d, uint32_t ticks, uint32_t thr);

// Nachricht in 5-Bit-Symbole wandeln (SOP, Header, Objekte, CRC, EOP). Rueckgabe: Anzahl Symbole.
uint8_t PdEnc_Symbols(uint8_t *sym, uint8_t sop, uint16_t header, const uint32_t *obj);
// Bit i des Sendestroms: 64 Bit Praeambel (0,1,0,1 ...), danach die Symbole, LSB zuerst. Anzahl Bits: 64 + 5 * nsym
static inline uint8_t PdEnc_Bit(const uint8_t *sym, uint16_t i)
{
    if(i < 64) return (uint8_t)(i & 1);
    i = (uint16_t)(i - 64);
    return (uint8_t)((sym[i / 5] >> (i % 5)) & 1);
}

// BMC-Wellenform in halben Bitzeiten: Flanke zu Beginn von Halbschritt i? halves = 2 * Anzahl Bits, level = aktueller
// Pegel (Start low). Jede Bitzeit beginnt mit einer Flanke, eine 1 hat eine zweite in der Mitte; nach den Daten eine
// abschliessende Flanke und, falls noetig, die Rueckkehr auf low. Zu durchlaufen: i = 0 .. halves + PD_TAIL - 1.
#define PD_TAIL 5
static inline uint8_t PdEnc_Edge(const uint8_t *sym, uint16_t i, uint16_t halves, uint8_t level)
{
    if(i < halves) return (uint8_t)(!(i & 1) || PdEnc_Bit(sym, (uint16_t)(i >> 1)));
    return (uint8_t)(i == halves || (i == halves + 2 && level));
}

uint32_t Pd_Crc32(const uint8_t *p, uint8_t n);      // wie zlib

#endif
