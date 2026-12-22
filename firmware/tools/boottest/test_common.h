// Gemeinsamer Ablauf; die Datei davor liefert: reset_vars(), do_erase/do_write/do_finish (0 = ok), BLK, SIZE_OLD/NEW
static uint8_t oldImg[SIZE_OLD], newImg[SIZE_NEW];

static int update(const uint8_t *img, uint32_t len, int repeat, uint32_t stopAfter, int badCrc)
{
    uint32_t crc = zcrc(img, len) ^ (badCrc ? 1u : 0u), n = 0;
    if(do_erase(len, crc)) return 1;
    if(stopAfter && ++n > stopAfter) return 2;
    for(uint32_t off = 0; off < len; off += BLK) {
        uint32_t k = len - off < BLK ? len - off : BLK;
        if(do_write(off, img + off, k)) return 3;
        if(repeat && do_write(off, img + off, k)) return 4;          // ACK verloren: derselbe Block noch einmal
        if(stopAfter && ++n > stopAfter) return 2;
    }
    if(do_finish(crc)) return 5;
    if(repeat && do_finish(crc)) return 6;
    return 0;
}

static uint32_t meta(int i) { uint32_t v; memcpy(&v, fl + (META_ADDR - SIM) + 4 * i, 4); return v; }
static int holds(const uint8_t *img, uint32_t len) { return !memcmp(fl + (APP_BASE - SIM), img, len); }   // Startcode prueft nur das Magic-Wort
static void powerCycle(void) { reset_vars(); failAt = 0; }

int main(void)
{
    flashInit();
    protectedBelow = PROTECTED;
    srand(1);
    for(uint32_t i = 0; i < SIZE_OLD; i++) oldImg[i] = (uint8_t)rand();
    for(uint32_t i = 0; i < SIZE_NEW; i++) newImg[i] = (uint8_t)rand();

    long cut = 0, boot = 0, ranOld = 0, ranNew = 0;
    for(partial = 0; partial <= 1; partial++) {
        for(long k = 1; ; k++) {
            powerCycle();
            if(update(oldImg, SIZE_OLD, 0, 0, 0)) die("Ausgangszustand nicht herstellbar");
            reset_vars(); ops = 0; failAt = k;
            if(!setjmp(powerOff)) {
                if(update(newImg, SIZE_NEW, 0, 0, 0)) die("Update ohne Stoerung fehlgeschlagen");
                break;                                                // k liegt hinter der letzten Operation
            }
            cut++;
            powerCycle();
            if(meta(0) == META_MAGIC) {                               // Startcode wuerde in die Firmware springen
                if(holds(oldImg, SIZE_OLD)) ranOld++;
                else if(holds(newImg, SIZE_NEW)) ranNew++;
                else die("gueltige Marke bei kaputter Firmware");
            } else boot++;
            if(update(newImg, SIZE_NEW, 0, 0, 0) || !holds(newImg, SIZE_NEW) || meta(0) != META_MAGIC) die("zweites Update fehlgeschlagen");
        }
    }
    printf("  Stromausfall an %ld Stellen: %ld x Bootloader, %ld x alte, %ld x neue Firmware; Update danach immer ok\n", cut, boot, ranOld, ranNew);

    // Abbruch des PC-Programms (Board bleibt an), danach neuer Versuch ohne Reset
    powerCycle();
    for(uint32_t s = 1; s <= SIZE_NEW / BLK; s++) {
        if(update(newImg, SIZE_NEW, 0, s, 0) != 2) die("Abbruch nicht ausgeloest");
        if(meta(0) == META_MAGIC) die("Marke nach abgebrochenem Update");
        if(update(newImg, SIZE_NEW, 0, 0, 0) || !holds(newImg, SIZE_NEW)) die("Neustart nach Abbruch fehlgeschlagen");
    }
    printf("  Abbruch durch den Sender nach jedem Befehl: ok\n");
    powerCycle();
    if(update(newImg, SIZE_NEW, 1, 0, 0) || !holds(newImg, SIZE_NEW)) die("wiederholte Befehle");
    printf("  jeder Block und FINISH doppelt gesendet: ok, nichts doppelt programmiert\n");
    powerCycle();
    if(update(newImg, SIZE_NEW, 0, 0, 1) != 5 || meta(0) == META_MAGIC) die("falsche CRC nicht erkannt");
    if(do_finish(zcrc(newImg, SIZE_NEW)) == 0 || meta(0) == META_MAGIC) die("FINISH nach CRC-Fehler akzeptiert");
    printf("  falsche CRC: abgelehnt, keine Marke\n");
    powerCycle();
    if(do_write(BLK, newImg, BLK) == 0) die("WRITE ohne ERASE angenommen");
    if(do_erase(SIZE_NEW, 0)) die("erase");
    if(do_write(0xFFFFFFC0u, newImg, 64) == 0 || do_write(SIZE_NEW, newImg, 64) == 0) die("WRITE ausserhalb angenommen");
    printf("  WRITE ohne ERASE oder ausserhalb des Bereichs: abgelehnt\n");
    return 0;
}
