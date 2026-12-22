# Master-Firmware (CH572D): WCH-SDK-Auszug + BLE-Bibliothek, gebaut mit xPack-GCC.
# Aufruf: make        -> ../build/master.elf/.bin/.hex
#         make clean
#         make flash  -> wchisp (Master ueber Eingangsbuchse, Boot-Taste gedrueckt)

TOOL    ?= riscv-none-elf-
CC      := $(TOOL)gcc
OBJCOPY := $(TOOL)objcopy
SIZE    := $(TOOL)size

V       := vendor/wch
OUT     := ../build
OBJ     := obj
NAME    := master

APP_SRC := src/main.c src/ble_app.c src/ble_uart.c src/i2c_bus.c src/xl9535.c src/leds.c src/stage.c src/usb_cdc.c src/frame.c src/taskreg.c src/proto.c src/keys.c src/lab.c src/slave.c src/slaveupd.c src/scan.c src/oled.c src/ina226.c src/ui.c src/pd_sink.c src/vps.c
# PD-Bibliothek, gemeinsam mit dem Slave (../pdlib)
PDLIB   := pd_codec.c pd_phy.c
# Tamaguino (src/tama/, GPL-3.0) ist NICHT Teil des Builds (Entscheidung Chris 22.12.2026): GPL-Code und die
# geschlossene WCH-BLE-Bibliothek duerfen nicht gemeinsam in einem weitergegebenen Image stecken.
# Nur fuer den Eigengebrauch, Images nicht weitergeben: make TAMA=1 (Start dann mit V+ und V- gleichzeitig).
TAMA ?= 0
ifeq ($(TAMA),1)
APP_SRC += src/tama/tamaguino.c src/tama/tama_port.c
else
EXTRA_CFLAGS += -DNO_TAMA
endif
# PD-Fehlersuche (make dbg -> ../build/master_dbg_app.bin, mit tools/masterflash.py flashen): Diagnosezeilen und
# PD-Mitschnitt gehen zusaetzlich ueber I2C an die Debug-Bruecke im Slave
ifeq ($(PDDEBUG),1)
APP_SRC += src/pd_debug.c
EXTRA_CFLAGS += -DPD_DEBUG
endif
HAL_SRC := $(addprefix $(V)/BLE/HAL/,MCU.c RTC.c SLEEP.c LED.c KEY.c)
DRV_SRC := $(addprefix $(V)/SRC/StdPeriphDriver/,CH57x_clk.c CH57x_gpio.c CH57x_sys.c CH57x_pwr.c CH57x_flash.c CH57x_timer.c CH57x_uart.c CH57x_i2c.c)
ASM_SRC := $(V)/SRC/Startup/startup_CH572.S
SRCS    := $(APP_SRC) $(HAL_SRC) $(DRV_SRC) $(ASM_SRC)
OBJS    := $(addprefix $(OBJ)/,$(addsuffix .o,$(SRCS))) $(addprefix $(OBJ)/pdlib/,$(addsuffix .o,$(PDLIB)))

LIBS    := $(V)/BLE/LIB/libCH572BLE_PERI.a
LDS     := Link.ld
LDS_VENDOR := $(V)/SRC/Ld/Link.ld

# xPack-GCC kennt die WCH-Erweiterung Xw nicht; die Bibliothek linkt trotzdem (Linktest 10.11.2026)
ARCH    := -march=rv32imc_zicsr_zifencei -mabi=ilp32   # wie WCH-Projekt: ohne A, Xw kennt xPack nicht
INCS    := -Isrc -I../pdlib -I$(V)/SRC/RVMSIS -I$(V)/SRC/StdPeriphDriver/inc -I$(V)/BLE/HAL/include -I$(V)/BLE/LIB
# WCH-SDK nutzt interrupt("WCH-Interrupt-fast"), das kennt nur WCHs GCC. xPack-GCC ignoriert es und baut
# die Handler als normale Funktion (ret statt mret) -> Absturz beim ersten Interrupt (26.11.2026 am Board).
# Daher Standard-Attribut "machine": Register sichert der Compiler, Ende mit mret (entspricht WCH-Schalter INT_SOFT).
WCH_IRQ := -D'__INTERRUPT=__attribute__((interrupt("machine")))'
# Kein -DDEBUG: WCH prueft nur "#ifdef DEBUG", schon DEBUG=0 schaltet PRINT/printf (newlib-stdio, malloc, ca. 400 B RAM) ein.
# -fsigned-char wie im WCH-Projekt (die Bibliothek ist so gebaut).
# BLE_SNV=FALSE: kein Bonding, also kein SNV-Bereich im Flash noetig.
CFLAGS  := $(ARCH) -Os -g -std=gnu99 -fsigned-char -DBLE_SNV=FALSE -ffunction-sections -fdata-sections -fno-common $(WCH_IRQ) $(INCS) -w

# Safe Access (Datenblatt 4.2) ist nur ca. 16 Systemtakte offen. Aus dem Flash und ohne WCHs kurze Xw-Befehle
# schafft xPack-Code mehrere geschuetzte Schreibzugriffe nicht rechtzeitig (RTC_InitTime hing, 26.11.2026 am Board).
# Diese Funktionen laufen deshalb aus dem RAM (.highcode). Nicht gelinkte Namen kosten nichts.
RAMFUNCS := RTC_InitClock RTC_SetCycleLSI RTC_TMRFunCfg RTC_TRIGFunCfg RTC_ModeFunDisable             HSECFG_Current LClk_Cfg RTC_SetTignTime HAL_SleepInit             WWDG_ITCfg WWDG_ResetCfg WWDG_ClearFlag PWR_PeriphClkCfg PWR_PeriphWakeUpCfg PowerMonitor             LowPower_Halt LowPower_Sleep LowPower_Shutdown UserOptionByte_Active             SYS_ResetExecute HardFault_Handler NMI_Handler mDelayuS mDelaymS __wrap_memcpy
# Nur beim Start gebraucht: eigener Abschnitt .initcode (Link.ld), main() kopiert sie ins RAM, danach nutzen
# LATE_RAM-Puffer denselben Platz (src/lateram.h). Nie nach HAL_Init() aufrufen.
INITFUNCS := SetSysClock HSECFG_Capacitance HAL_TimeInit RTC_InitTime
# CH57x_BLEInit nutzt Safe Access nur bei Sendeleistung > 6 dBm (wir: 0 dBm), bleibt im Flash.
RAMSECT  := $(foreach f,$(RAMFUNCS),--rename-section .text.$(f)=.highcode.$(f)) $(foreach f,$(INITFUNCS),--rename-section .text.$(f)=.initcode.$(f))
# CH57x_sys.c legt alle __HIGH_CODE-Funktionen in einen gemeinsamen Abschnitt .highcode (nicht trennbar). Ohne das Makro
# landen sie einzeln in .text.<name> und werden oben umbenannt (SetSysClock nach .initcode, der Rest nach .highcode).
$(OBJ)/$(V)/SRC/StdPeriphDriver/CH57x_sys.c.o: CFLAGS += -D__HIGH_CODE=
LDFLAGS := $(ARCH) -nostartfiles --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections \
           -Wl,-Map=$(OUT)/$(NAME).map -Wl,--print-memory-usage -T $(LDS)

# BLE-Heap 3072 statt 3584 B (WCH-Vorgabe): der PD-Stack braucht Stack im RAM. Am Board pruefen: BLE verbindet und im
# Scan-Log "BLE-Heap n/3072". Bei BLE-Problemen zuerst diese Zeile aendern.
CFLAGS += -DBLE_MEMHEAP_SIZE=3072
# Zusaetzliche Schalter von aussen, z. B. make EXTRA_CFLAGS=-DNO_TAMA
CFLAGS += $(EXTRA_CFLAGS)

all: $(OUT)/$(NAME).hex

# Tamaguino-Port braucht C11 (_Generic in tama_port.h); spaeteres -std gewinnt.
# -msmall-data-limit=0: kleine Konstanten (Float-Literale, const int) nicht nach .srodata, das WCH-Linkerskript
# legt .srodata ins RAM (.data). So bleiben sie im Flash und belasten den RAM im Normalbetrieb nicht.
$(OBJ)/src/tama/%.c.o: CFLAGS += -std=gnu11 -msmall-data-limit=0 -fno-data-sections
# Tamaguino-Variablen in den BLE-Heap legen (Link.ld, Overlay): sonst kosten sie im Normalbetrieb ca. 280 B Stack.
$(OBJ)/src/tama/%.c.o: src/tama/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
	$(OBJCOPY) --rename-section .data=.tamadata --rename-section .bss=.tamabss --rename-section .sdata=.tamadata --rename-section .sbss=.tamabss $@

$(OBJ)/%.c.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
	$(OBJCOPY) $(RAMSECT) $@

$(OBJ)/pdlib/%.c.o: ../pdlib/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ)/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/$(NAME).elf: $(OBJS) $(LIBS) $(LDS)
	@mkdir -p $(OUT)
	$(CC) $(LDFLAGS) $(OBJS) $(LIBS) -o $@

# USB-Bootloader (boot/, SCHNITTSTELLEN 4.7): ab 0x0000 mit dem WCH-Linkerskript, Firmware ab APP_BASE (Link.ld).
APP_BASE  := 0x4000
META_ADDR := 0x3000
BOOT_SRC  := boot/boot.c src/usb_cdc.c $(addprefix $(V)/SRC/StdPeriphDriver/,CH57x_clk.c CH57x_gpio.c CH57x_sys.c CH57x_pwr.c CH57x_flash.c) boot/startup_boot.S
BOOT_OBJS := $(addprefix $(OBJ)/bootobj/,$(addsuffix .o,$(BOOT_SRC)))
BOOT_CFLAGS = $(CFLAGS) -DUSB_BOOTLOADER -D'LATE_RAM=__attribute__((aligned(4)))'
# Im Bootloader laufen alle RAM-Funktionen aus .highcode (kein .initcode-Overlay im WCH-Linkerskript)
BOOTSECT  := $(foreach f,$(RAMFUNCS) $(INITFUNCS),--rename-section .text.$(f)=.highcode.$(f))
$(OBJ)/bootobj/%.c.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(BOOT_CFLAGS) -c $< -o $@
	$(OBJCOPY) $(BOOTSECT) $@
$(OBJ)/bootobj/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(BOOT_CFLAGS) -c $< -o $@
$(OUT)/master_boot.elf: $(BOOT_OBJS) $(LDS_VENDOR)
	@mkdir -p $(OUT)
	$(CC) $(ARCH) -nostartfiles --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -Wl,-Map=$(OUT)/master_boot.map -Wl,--print-memory-usage -T $(LDS_VENDOR) $(BOOT_OBJS) -o $@

dbg: $(OUT)/$(NAME).hex
	$(MAKE) PDDEBUG=1 OBJ=obj/dbg NAME=master_dbg $(OUT)/master_dbg_app.bin
	python -I ../tools/slavemerge.py $(OUT)/master_boot.bin $(OUT)/master_dbg_app.bin $(APP_BASE) $(OUT)/master_dbg_full.bin $(OUT)/master_dbg.hex master $(META_ADDR)
ifeq ($(PDDEBUG),1)
$(OUT)/master_dbg_app.bin: $(OUT)/master_dbg.elf
	$(OBJCOPY) -O binary $< $@
endif

# master.hex/.bin = Bootloader + Firmware (USB-Werks-Bootloader, Boot-Taste); master_app.bin = nur Firmware (Web Serial)
$(OUT)/$(NAME).hex: $(OUT)/$(NAME).elf $(OUT)/master_boot.elf
	$(OBJCOPY) -O binary $(OUT)/master_boot.elf $(OUT)/master_boot.bin
	$(OBJCOPY) -O binary $< $(OUT)/master_app.bin
	python -I ../tools/slavemerge.py $(OUT)/master_boot.bin $(OUT)/master_app.bin $(APP_BASE) $(OUT)/$(NAME).bin $@ master $(META_ADDR)
	$(SIZE) $(OUT)/master_boot.elf $<

# Diagnose-Image ohne BLE: make diag -> ../build/master_diag.hex
DIAG_SRC := src/diag.c src/i2c_bus.c src/xl9535.c $(addprefix $(V)/SRC/StdPeriphDriver/,CH57x_clk.c CH57x_gpio.c CH57x_sys.c CH57x_pwr.c CH57x_i2c.c CH57x_flash.c) $(ASM_SRC)
DIAG_OBJS := $(addprefix $(OBJ)/diag/,$(addsuffix .o,$(DIAG_SRC)))
$(OBJ)/diag/%.c.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -DI2C_SPEED_HZ=100000 -c $< -o $@
$(OBJ)/diag/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
diag: $(DIAG_OBJS) $(LDS_VENDOR)
	@mkdir -p $(OUT)
	$(CC) $(ARCH) -nostartfiles --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -Wl,-Map=$(OUT)/master_diag.map -Wl,--print-memory-usage -T $(LDS_VENDOR) $(DIAG_OBJS) -o $(OUT)/master_diag.elf
	$(OBJCOPY) -O ihex $(OUT)/master_diag.elf $(OUT)/master_diag.hex
	$(OBJCOPY) -O binary $(OUT)/master_diag.elf $(OUT)/master_diag.bin

flash: $(OUT)/$(NAME).hex
	wchisp flash $(OUT)/$(NAME).hex

clean:
	rm -rf $(OBJ) $(OUT)/$(NAME).* $(OUT)/master_boot.* $(OUT)/master_app.*

.PHONY: all flash clean diag dbg
