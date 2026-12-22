#include "sim.h"
#define main boot_main
#include "boot/boot.c"
#undef main
#define BLK       64u
#define SIZE_OLD  5120u
#define SIZE_NEW  9216u
#define PROTECTED (APP_BASE - SIM)
static void reset_vars(void) { erased = 0; finished = 0; firstLen = 0; appLen = 0; nextOff = 0; cnt = 0; status = 0; memset((void *)regs, 0, sizeof(regs)); }
static void le(int i, uint32_t v) { for(int k = 0; k < 4; k++) regs[i + k] = (uint8_t)(v >> (8 * k)); }
static int do_erase(uint32_t len, uint32_t crc) { le(4, len); le(8, crc); return doCmd(1); }
static int do_write(uint32_t off, const uint8_t *d, uint32_t n) { le(0, off); memcpy(buf, d, n); cnt = (uint8_t)n; return doCmd(2); }
static int do_finish(uint32_t crc) { le(8, crc); return doCmd(3); }
#include "test_common.h"
