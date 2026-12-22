#include "pd_codec.h"

// Die Dekodierfunktionen muessen auf dem Chip aus dem RAM laufen (eine Flanke alle 1,7 us), am PC egal
#ifdef __riscv
#define PD_FAST __attribute__((section(".highcode")))
#define PD_SLOW __attribute__((noinline))         // bewusst im Flash
#else
#define PD_FAST
#define PD_SLOW
#endif

// K-Codes (5 Bit, Wert wie in der PD-Spezifikation, auf der Leitung LSB zuerst)
#define K_SYNC1 0x18      // 11000
#define K_SYNC2 0x11      // 10001
#define K_SYNC3 0x06      // 00110
#define K_RST1  0x07      // 00111
#define K_RST2  0x19      // 11001
#define K_EOP   0x0D      // 01101

#define SET(a, b, c, d) ((uint32_t)(a) | ((uint32_t)(b) << 5) | ((uint32_t)(c) << 10) | ((uint32_t)(d) << 15))

static const uint32_t sopSet[5] = {
    SET(K_SYNC1, K_SYNC1, K_SYNC1, K_SYNC2),     // SOP
    SET(K_SYNC1, K_SYNC1, K_SYNC3, K_SYNC3),     // SOP'
    SET(K_SYNC1, K_SYNC3, K_SYNC1, K_SYNC3),     // SOP''
    SET(K_RST1,  K_RST1,  K_RST1,  K_RST2),      // Hard Reset
    SET(K_RST1,  K_SYNC1, K_RST1,  K_SYNC3),     // Cable Reset
};

static const uint8_t enc4b5b[16] = {0x1E, 0x09, 0x14, 0x15, 0x0A, 0x0B, 0x0E, 0x0F, 0x12, 0x13, 0x16, 0x17, 0x1A, 0x1B, 0x1C, 0x1D};
// Umkehrung, 0xFF = kein Datensymbol
static const uint8_t dec5b4b[32] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x1, 0x4, 0x5, 0xFF, 0xFF, 0x6, 0x7,
    0xFF, 0xFF, 0x8,  0x9,  0x2,  0x3,  0xA,  0xB,  0xFF, 0xFF, 0xC, 0xD, 0xE,  0xF,  0x0, 0xFF};

PD_FAST uint32_t Pd_Crc32(const uint8_t *p, uint8_t n)
{
    static const uint32_t tab[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
    uint32_t c = 0xFFFFFFFFu;
    while(n--) {
        c ^= *p++;
        c = (c >> 4) ^ tab[c & 15];
        c = (c >> 4) ^ tab[c & 15];
    }
    return c ^ 0xFFFFFFFFu;
}

PD_FAST void PdDec_Reset(PdDec *d)
{
    d->sh = 0; d->inData = 0; d->half = 0; d->nbit = 0; d->sym = 0; d->nib = 0; d->len = 0;
}

PD_FAST static int abortFrame(PdDec *d)
{
    int r = d->inData ? PD_BAD : PD_NONE;
    PdDec_Reset(d);
    return r;
}

// Rahmenanfang bleibt im Flash (der Flankenpuffer faengt das ab). Rahmenende samt CRC liegt im RAM: danach muss
// das GoodCRC innerhalb von 195 us beginnen, die CRC im Flash kostete einen Teil davon.
PD_SLOW static int frameStart(PdDec *d)
{
    for(uint8_t s = 0; s < 5; s++) {
        if(d->sh != sopSet[s]) continue;
        d->sop = s;
        if(s == PD_SOP_HRESET) { PdDec_Reset(d); d->sop = s; return PD_HARD_RESET; }
        if(s == PD_SOP_CRESET) { PdDec_Reset(d); return PD_NONE; }
        d->inData = 1; d->nbit = 0; d->sym = 0; d->nib = 0;
    }
    return PD_NONE;
}

PD_FAST static int frameEnd(PdDec *d)
{
    uint8_t n = (uint8_t)(d->nib / 2);                       // Bytes inkl. CRC
    uint8_t sop = d->sop;
    int ok = !(d->nib & 1) && n >= 6 && ((n - 6) & 3) == 0;
    if(ok) {
        const uint8_t *p = &d->data[n - 4];
        uint32_t rx = p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        ok = Pd_Crc32(d->data, (uint8_t)(n - 4)) == rx;
    }
    PdDec_Reset(d);
    d->sop = sop;
    if(!ok) return PD_BAD;
    d->len = (uint8_t)(n - 4);
    return PD_MSG;
}

PD_FAST static int bitIn(PdDec *d, uint8_t bit)
{
    if(!d->inData) {
        d->sh = (d->sh >> 1) | ((uint32_t)bit << 19);
        uint8_t k4 = (uint8_t)(d->sh >> 15);                 // jeder Satz endet auf eines dieser Symbole
        if(k4 != K_SYNC2 && k4 != K_SYNC3 && k4 != K_RST2) return PD_NONE;
        return frameStart(d);
    }
    d->sym |= (uint8_t)(bit << d->nbit);
    if(++d->nbit < 5) return PD_NONE;
    uint8_t sym = d->sym;
    d->nbit = 0; d->sym = 0;
    if(sym == K_EOP) return frameEnd(d);
    uint8_t v = dec5b4b[sym];
    if(v == 0xFF || d->nib >= 2 * PD_MAX_BYTES) return abortFrame(d);
    if(d->nib & 1) d->data[d->nib >> 1] |= (uint8_t)(v << 4);   // erst das untere Halbbyte
    else           d->data[d->nib >> 1] = v;
    d->nib++;
    return PD_NONE;
}

PD_FAST int PdDec_Interval(PdDec *d, uint32_t t, uint32_t thr)
{
    if(t >= 2 * thr || t < thr / 4) return abortFrame(d);    // Pause oder Stoerimpuls
    if(t < thr) {                                            // halbe Bitzeit: zwei davon sind eine 1
        if(!d->half) { d->half = 1; return PD_NONE; }
        d->half = 0;
        return bitIn(d, 1);
    }
    if(d->half) {
        if(d->inData) return abortFrame(d);
        d->half = 0;                                         // in der Praeambel falsch gepaart: neu ausrichten
    }
    return bitIn(d, 0);
}

uint8_t PdEnc_Symbols(uint8_t *sym, uint8_t sop, uint16_t header, const uint32_t *obj)
{
    uint8_t data[PD_MAX_BYTES], n = 0, s = 0;
    data[n++] = (uint8_t)header;
    data[n++] = (uint8_t)(header >> 8);
    for(uint8_t i = 0; i < PD_HDR_NOBJ(header); i++)
        for(uint8_t k = 0; k < 4; k++) data[n++] = (uint8_t)(obj[i] >> (8 * k));
    uint32_t crc = Pd_Crc32(data, n);
    for(uint8_t k = 0; k < 4; k++) data[n++] = (uint8_t)(crc >> (8 * k));
    for(uint8_t k = 0; k < 4; k++) sym[s++] = (uint8_t)((sopSet[sop] >> (5 * k)) & 0x1F);
    for(uint8_t i = 0; i < n; i++) { sym[s++] = enc4b5b[data[i] & 15]; sym[s++] = enc4b5b[data[i] >> 4]; }
    sym[s++] = K_EOP;
    return s;
}
