# Slave-Firmware (CH572D): WCH-SDK-Auszug (gemeinsam mit dem Master, master/vendor/wch), xPack-GCC.
# Flash-Aufteilung: I2C-Bootloader (boot/) ab 0x0000, Firmware (src/) ab APP_BASE = 0x2000.
# Ausgaben in ../build:
#   slave.hex / slave.bin   Bootloader + Firmware zusammen, zum Flashen ueber USB (Werks-Bootloader, Boot-Taste)
#   slave_app.bin           nur die Firmware, fuer das Update ueber den Master (tools/slaveflash.py)
#   slave_boot.elf, slave_app.elf, .map
# Aufruf: make | make clean | make flash (wchisp, Slave ueber Ausgangsbuchse, Boot-Taste gedrueckt)

TOOL    ?= riscv-none-elf-
CC      := $(TOOL)gcc
OBJCOPY := $(TOOL)objcopy
SIZE    := $(TOOL)size
PYTHON  ?= python

V       := ../master/vendor/wch
OUT     := ../build
OBJ     := obj
APP_BASE := 0x2000
META_ADDR := 0x12000

APP_SRC  := src/main.c src/regs.c src/i2cs.c src/src_pd.c
PDLIB    := pd_codec.c pd_phy.c
BOOT_SRC := boot/boot.c
# SDK-Dateien relativ zu $(V); die Objekte liegen unter obj/vendor/
DRV_SRC  := $(addprefix SRC/StdPeriphDriver/,CH57x_clk.c CH57x_gpio.c CH57x_sys.c CH57x_pwr.c CH57x_flash.c CH57x_timer.c CH57x_i2c.c)
ASM_SRC  := SRC/Startup/startup_CH572.S
VOBJS    := $(addprefix $(OBJ)/vendor/,$(addsuffix .o,$(DRV_SRC) $(ASM_SRC)))
APP_OBJS := $(addprefix $(OBJ)/,$(addsuffix .o,$(APP_SRC))) $(addprefix $(OBJ)/pdlib/,$(addsuffix .o,$(PDLIB))) $(VOBJS)
BOOT_OBJS:= $(addprefix $(OBJ)/,$(addsuffix .o,$(BOOT_SRC))) $(filter-out %startup_CH572.S.o,$(VOBJS)) $(OBJ)/boot/startup_boot.S.o
LDS_BOOT := $(V)/SRC/Ld/Link.ld
LDS_APP  := Link_app.ld

ARCH    := -march=rv32imc_zicsr_zifencei -mabi=ilp32
INCS    := -Isrc -I../pdlib -I$(V)/SRC/RVMSIS -I$(V)/SRC/StdPeriphDriver/inc
# FREQ_SYS: Die SDK-Verzoegerungsfunktionen (mDelayuS/mDelaymS) brauchen den Systemtakt als Makro.
# __INTERRUPT: siehe master/Makefile (xPack kennt WCH-Interrupt-fast nicht).
WCH_IRQ := -D'__INTERRUPT=__attribute__((interrupt("machine")))'
FREQ    := 60000000
# Debug-Bruecke (make dbg): I2C-Daten vom Master ueber USB-CDC ausgeben (src/bridge.c); nur zur Fehlersuche
ifeq ($(DBG),1)
FREQ    := 100000000
APP_SRC += src/bridge.c
INCS    += -I../master/src -I$(V)/BLE/HAL/include -I$(V)/BLE/LIB
DBGDEFS := -DDEBUG_BRIDGE -D'LATE_RAM=__attribute__((aligned(4)))'
APP_OBJS = $(addprefix $(OBJ)/,$(addsuffix .o,$(APP_SRC))) $(addprefix $(OBJ)/pdlib/,$(addsuffix .o,$(PDLIB))) $(VOBJS) $(OBJ)/master/usb_cdc.c.o
endif
CFLAGS  := $(ARCH) -DPD_MASK_IRQ=I2C_IRQn -Os -g -std=gnu99 -fsigned-char -ffunction-sections -fdata-sections -fno-common -DFREQ_SYS=$(FREQ) -msmall-data-limit=0 $(DBGDEFS) $(WCH_IRQ) $(INCS)

# Safe-Access-Funktionen aus dem RAM (Datenblatt 4.2: Fenster nur ca. 16 Takte), siehe master/Makefile
RAMFUNCS := HSECFG_Capacitance HSECFG_Current LClk_Cfg RTC_InitTime RTC_InitClock WWDG_ITCfg WWDG_ResetCfg WWDG_ClearFlag \
            PWR_PeriphClkCfg PWR_PeriphWakeUpCfg PowerMonitor LowPower_Halt LowPower_Sleep LowPower_Shutdown UserOptionByte_Active
RAMSECT  := $(foreach f,$(RAMFUNCS),--rename-section .text.$(f)=.highcode.$(f))

LDCOMMON := $(ARCH) -nostartfiles --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -Wl,--print-memory-usage

all: $(OUT)/slave.hex

$(OBJ)/src/%.c.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -c $< -o $@
	$(OBJCOPY) $(RAMSECT) $@

$(OBJ)/pdlib/%.c.o: ../pdlib/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c $< -o $@
	$(OBJCOPY) $(RAMSECT) $@

$(OBJ)/master/%.c.o: ../master/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -w -c $< -o $@

$(OBJ)/boot/%.c.o: boot/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -c $< -o $@
	$(OBJCOPY) $(RAMSECT) $@

$(OBJ)/vendor/%.c.o: $(V)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -w -c $< -o $@
	$(OBJCOPY) $(RAMSECT) $@

$(OBJ)/boot/%.S.o: boot/%.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ)/vendor/%.S.o: $(V)/%.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -w -c $< -o $@

$(OUT)/slave_boot.elf: $(BOOT_OBJS) $(LDS_BOOT)
	@mkdir -p $(OUT)
	$(CC) $(LDCOMMON) -Wl,-Map=$(OUT)/slave_boot.map -T $(LDS_BOOT) $(BOOT_OBJS) -o $@

$(OUT)/slave_app.elf: $(APP_OBJS) $(LDS_APP)
	@mkdir -p $(OUT)
	$(CC) $(LDCOMMON) -Wl,-Map=$(OUT)/slave_app.map -T $(LDS_APP) $(APP_OBJS) -o $@

# Debug-Bruecke: nur die Firmware (Update ueber den Master mit tools/slaveflash.py), Bootloader bleibt wie er ist
dbg: $(OUT)/slave.hex
	$(MAKE) DBG=1 OBJ=obj/dbg $(OUT)/slave_dbg_app.bin
	$(PYTHON) -I ../tools/slavemerge.py $(OUT)/slave_boot.bin $(OUT)/slave_dbg_app.bin $(APP_BASE) $(OUT)/slave_dbg_full.bin $(OUT)/slave_dbg.hex slave $(META_ADDR)
ifeq ($(DBG),1)
$(OUT)/slave_dbg_app.bin: $(APP_OBJS) $(LDS_APP)
	@mkdir -p $(OUT)
	$(CC) $(LDCOMMON) -Wl,-Map=$(OUT)/slave_dbg.map -T $(LDS_APP) $(APP_OBJS) -o $(OUT)/slave_dbg.elf
	$(OBJCOPY) -O binary $(OUT)/slave_dbg.elf $@
endif

# Zusammenbau: Bootloader (muss unter APP_BASE bleiben) + Firmware ab APP_BASE, Luecke mit 0xFF
$(OUT)/slave.hex: $(OUT)/slave_boot.elf $(OUT)/slave_app.elf
	$(OBJCOPY) -O binary $(OUT)/slave_boot.elf $(OUT)/slave_boot.bin
	$(OBJCOPY) -O ihex $(OUT)/slave_boot.elf $(OUT)/slave_boot.hex
	$(OBJCOPY) -O binary $(OUT)/slave_app.elf $(OUT)/slave_app.bin
	$(PYTHON) -I ../tools/slavemerge.py $(OUT)/slave_boot.bin $(OUT)/slave_app.bin $(APP_BASE) $(OUT)/slave.bin $(OUT)/slave.hex slave $(META_ADDR)
	$(SIZE) $(OUT)/slave_boot.elf $(OUT)/slave_app.elf

# Testimage: nur die Firmware ab 0x0000 (ohne I2C-Bootloader), zum Vergleich ueber USB flashen
ohne: $(OUT)/slave_ohne_bootloader.hex
$(OUT)/slave_ohne_bootloader.hex: $(APP_OBJS) $(LDS_BOOT)
	$(CC) $(LDCOMMON) -T $(LDS_BOOT) $(APP_OBJS) -o $(OUT)/slave_ohne_bootloader.elf
	$(OBJCOPY) -O ihex $(OUT)/slave_ohne_bootloader.elf $@

flash: $(OUT)/slave.hex
	wchisp flash $(OUT)/slave.hex

clean:
	rm -rf $(OBJ) $(OUT)/slave.* $(OUT)/slave_*

.PHONY: all ohne dbg flash clean
