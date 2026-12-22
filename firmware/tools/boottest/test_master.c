#include "sim.h"
#define main boot_main
#include "boot/boot.c"
#undef main
#define BLK       128u
#define SIZE_OLD  20480u
#define SIZE_NEW  24576u
#define PROTECTED (META_ADDR - SIM)
static void reset_vars(void) { erased = 0; finished = 0; firstLen = 0; appLen = 0; appCrc = 0; nextOff = 0; runCrc = 0; }
static void le(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static int do_erase(uint32_t len, uint32_t crc) { uint8_t p[8]; le(p, len); le(p + 4, crc); return cmdErase(p, 8); }
static int do_write(uint32_t off, const uint8_t *d, uint32_t n) { uint8_t p[4 + 128]; le(p, off); memcpy(p + 4, d, n); return cmdWrite(p, (uint8_t)(n + 4)); }
static int do_finish(uint32_t crc) { (void)crc; return cmdFinish(); }
static void init_tab(void) { for(int i = 0; i < 16; i++) crcTabRam[i] = crcTab[i]; }
#define main test_main
#include "test_common.h"
#undef main
int main(void) { init_tab(); return test_main(); }
