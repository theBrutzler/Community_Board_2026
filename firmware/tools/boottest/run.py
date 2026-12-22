"""PC-Test der beiden Bootloader auf Abbruchfestigkeit (Visual Studio noetig).
Baut master/boot/boot.c und slave/boot/boot.c unveraendert gegen ein simuliertes Flash (sim.h) und prueft:
Stromausfall bei jeder Flash-Operation, Abbruch durch den Sender, doppelte Befehle, falsche CRC, Zugriffsgrenzen.
Nicht abgedeckt: Startcode (boot_check), USB und I2C selbst. Aufruf: python tools/boottest/run.py
"""
import glob, os, shutil, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
fw = os.path.dirname(os.path.dirname(here))
vcvars = sorted(glob.glob(r"C:\Program Files\Microsoft Visual Studio\*\*\VC\Auxiliary\Build\vcvars64.bat"))
if not vcvars:
    sys.exit("Visual Studio (vcvars64.bat) nicht gefunden")

CFG = {
    "master": "#define APP_BASE (SIM + 0x4000u)\n#define META_ADDR (SIM + 0x3000u)\n#define APP_END (SIM + 0x3C000u)\n"
              "#define META_MAGIC 0x4B4F5746u\n#define BOOT_KEEP_MAGIC 0xB0\n#define BOOT_VERSION 2\n",
    "slave":  "#define APP_BASE (SIM + 0x2000u)\n#define META_ADDR (SIM + 0x12000u)\n#define META_MAGIC 0x4B4F5746u\n"
              "#define BOOT_KEEP_MAGIC 0xB0\n#define PIN_LS_EN 1\n#define PIN_BUZZER 2\n#define PIN_DISCH_EN 4\n"
              "#define I2C_SPEED_HZ 400000\n#define I2C_OWN_ADDR_REG 0x60\n",
}
ok = True
for t in ("master", "slave"):
    with tempfile.TemporaryDirectory() as d:
        os.makedirs(os.path.join(d, "boot"))
        os.makedirs(os.path.join(d, "src"))
        shutil.copy(os.path.join(fw, t, "boot", "boot.c"), os.path.join(d, "boot", "boot.c"))
        for f in ("sim.h", "test_common.h", "test_%s.c" % t):
            shutil.copy(os.path.join(here, f), d)
        open(os.path.join(d, "CH57x_common.h"), "w").write('#include "sim.h"\n')
        open(os.path.join(d, "usb_cdc.h"), "w").write(
            "#define USB_IRQn 0\n#define UsbCdc_Configured() 0\n#define UsbCdc_Free() 256\n#define UsbCdc_Write(a,b)\n"
            "#define UsbCdc_RxHold(a)\n#define UsbCdc_Init(a)\n#define CLK_SOURCE_HSE_PLL_100MHz 0\n#define HSECap_18p 0\n")
        open(os.path.join(d, "src", "bootcfg.h"), "w").write(CFG[t])
        extra = "#define CLK_SOURCE_HSE_PLL_60MHz 0\n#define HSECap_18p 0\n#define GPIO_Pin_5 0\n#define GPIO_Pin_6 0\n" \
                "enum { GPIO_ModeOut_PP_5mA, GPIO_ModeIN_Floating, GPIO_ModeIN_PU, I2C_Mode_I2C, I2C_DutyCycle_16_9, I2C_Ack_Enable," \
                " I2C_AckAddr_7bit, I2C_IT_BUF, I2C_IT_EVT, I2C_IT_ERR, ENABLE, DISABLE, I2C_IRQn };\n"
        if t == "slave":
            open(os.path.join(d, "src", "board.h"), "w").write('#include "bootcfg.h"\n' + extra)
        bat = os.path.join(d, "build.bat")
        open(bat, "w").write('@echo off\ncall "%s" >nul\ncl /nologo /O2 /I. test_%s.c /Fe:t.exe >cl.log\n' % (vcvars[-1], t))
        subprocess.run(["cmd", "/c", bat], cwd=d)
        exe = os.path.join(d, "t.exe")
        print(t + ":")
        if not os.path.exists(exe):
            print(open(os.path.join(d, "cl.log"), errors="replace").read())
            ok = False
            continue
        r = subprocess.run([exe], cwd=d, capture_output=True, text=True)
        print(r.stdout, end="")
        ok = ok and r.returncode == 0
print("ALLE TESTS BESTANDEN" if ok else "TEST FEHLGESCHLAGEN")
sys.exit(0 if ok else 1)
