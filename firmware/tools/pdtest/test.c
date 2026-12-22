// PC-Test von pdlib/pd_codec.c: dieselbe Wellenform wie pd_phy.c (PdEnc_Edge) -> Intervalle mit Fehlern -> Dekoder.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pd_codec.h"

#define HALF 166.67            // Timer-Takte (100 MHz) je halber Bitzeit
#define THR  240

static int fails;
#define CHECK(c, ...) do { if(!(c)) { if(fails < 20) { printf("  FEHLER: "); printf(__VA_ARGS__); printf("\n"); } fails++; } } while(0)

static uint32_t iv[2000];
static int      niv;

static double rnd(double a) { return a * (2.0 * rand() / RAND_MAX - 1.0); }

// Intervalle der gesendeten Wellenform. asym: Takte, um die High-Pegel laenger (Low kuerzer) erscheinen; jitter: +-Takte
static void wave(const uint8_t *sym, int nsym, double asym, double jitter)
{
    uint16_t halves = (uint16_t)(2 * (64 + 5 * nsym));
    uint8_t level = 0;
    double last = 0;
    niv = 0;
    iv[niv++] = 100000;                                      // Ruhe vor der Nachricht
    int first = 1;
    for(uint16_t i = 0; i < halves + PD_TAIL; i++) {
        if(!PdEnc_Edge(sym, i, halves, level)) continue;
        double t = i * HALF;
        if(!first) {
            double d = t - last + (level ? asym : -asym) + rnd(jitter);   // level = Pegel des beendeten Intervalls
            iv[niv++] = (uint32_t)(d + 0.5);
        }
        first = 0;
        last = t;
        level ^= 1;
    }
    CHECK(level == 0, "Leitung endet nicht auf low");
}

static int decode(PdDec *d, int from, int to)                // erstes Ergebnis != PD_NONE
{
    PdDec_Reset(d);
    for(int i = from; i < to; i++) {
        int r = PdDec_Interval(d, iv[i], THR);
        if(r != PD_NONE) return r;
    }
    return PD_NONE;
}

int main(void)
{
    uint8_t sym[PD_MAX_SYM];
    PdDec d;
    srand(1);

    CHECK(Pd_Crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u, "CRC32-Pruefwert");

    int sent = 0;
    for(int run = 0; run < 20000; run++) {
        uint8_t sop = (uint8_t)(run % 3), n = (uint8_t)(rand() % 8);
        uint16_t hdr = (uint16_t)(((rand() & 0x8FFF)) | (n << 12));
        uint32_t obj[7];
        for(int i = 0; i < 7; i++) obj[i] = ((uint32_t)rand() << 17) ^ ((uint32_t)rand() << 2) ^ (uint32_t)rand();
        uint8_t ns = PdEnc_Symbols(sym, sop, hdr, obj);
        CHECK(ns <= PD_MAX_SYM, "zu viele Symbole");
        // bis 0,55 us Flankenunterschied und 0,15 us Jitter; Anfang der Praeambel geht verloren (bis 20 Flanken)
        wave(sym, ns, rnd(55), 15);
        int skip = rand() % 20;
        int r = decode(&d, run % 2 ? 0 : 1 + skip, niv);
        sent++;
        CHECK(r == PD_MSG, "run %d: Ergebnis %d (n=%d, sop=%d)", run, r, n, sop);
        if(r != PD_MSG) continue;
        CHECK(d.sop == sop, "SOP %d statt %d", d.sop, sop);
        CHECK(d.len == 2 + 4 * n, "Laenge %d bei %d Objekten", d.len, n);
        CHECK((d.data[0] | (d.data[1] << 8)) == hdr, "Header");
        CHECK(memcmp(d.data + 2, obj, 4u * n) == 0, "Objekte (little endian)");
    }
    printf("  %d Nachrichten mit Verzerrung gesendet\n", sent);

    // Verfaelschte, abgeschnittene und zufaellige Folgen duerfen nie eine Nachricht mit falschem Inhalt liefern
    uint32_t obj[7] = {0x0001912C, 0x0002D12C, 0x0003C12C, 0x0004B12C, 0x00064145, 0xC0DC213C, 0};
    uint16_t hdr = 0x61A1;
    uint8_t ns = PdEnc_Symbols(sym, PD_SOP, hdr, obj);
    wave(sym, ns, 0, 0);
    int total = niv;
    static uint32_t good[2000];
    memcpy(good, iv, sizeof(iv));
    for(int k = 1; k < total; k++) {                          // jedes Intervall einmal kurz <-> lang
        memcpy(iv, good, sizeof(iv));
        iv[k] = iv[k] < THR ? 2 * iv[k] : iv[k] / 2;
        int r = decode(&d, 0, total);
        if(r == PD_MSG) CHECK(d.len == 2 + 4 * 6 && memcmp(d.data + 2, obj, 24) == 0, "falsche Nachricht bei Fehler %d", k);
    }
    memcpy(iv, good, sizeof(iv));
    for(int len = 1; len < total - 8; len++) CHECK(decode(&d, 0, len) != PD_MSG, "abgeschnitten bei %d angenommen", len);
    int msgs = 0;
    PdDec_Reset(&d);
    for(long i = 0; i < 20000000L; i++)
        if(PdDec_Interval(&d, (uint32_t)(rand() % 500), THR) == PD_MSG) msgs++;
    CHECK(msgs == 0, "%d Nachrichten aus Rauschen", msgs);

    // Hard Reset: Praeambel, RST-1 RST-1 RST-1 RST-2
    sym[0] = sym[1] = sym[2] = 0x07; sym[3] = 0x19;
    wave(sym, 4, 20, 10);
    CHECK(decode(&d, 0, niv) == PD_HARD_RESET, "Hard Reset nicht erkannt");

    printf(fails ? "  %d Fehler\n" : "  ok\n", fails);
    return fails ? 1 : 0;
}
