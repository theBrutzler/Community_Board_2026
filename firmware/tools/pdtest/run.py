"""PC-Test der PD-Bibliothek (Visual Studio noetig): pdlib/pd_codec.c unveraendert, Wellenform wie beim Senden
(PdEnc_Edge) mit Flankenunterschied und Jitter, dazu Fehlerfaelle. Nicht abgedeckt: pd_phy.c (Komparator, Timer,
Zeitverhalten) und pd_sink.c. Aufruf: python tools/pdtest/run.py
"""
import glob, os, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
lib = os.path.join(os.path.dirname(os.path.dirname(here)), "pdlib")
vcvars = sorted(glob.glob(r"C:\Program Files\Microsoft Visual Studio\*\*\VC\Auxiliary\Build\vcvars64.bat"))
if not vcvars:
    sys.exit("Visual Studio (vcvars64.bat) nicht gefunden")
with tempfile.TemporaryDirectory() as d:
    bat = os.path.join(d, "build.bat")
    open(bat, "w").write('@echo off\ncall "%s" >nul\ncl /nologo /O2 /I"%s" "%s" "%s" /Fe:t.exe >cl.log\n'
                         % (vcvars[-1], lib, os.path.join(here, "test.c"), os.path.join(lib, "pd_codec.c")))
    subprocess.run(["cmd", "/c", bat], cwd=d)
    exe = os.path.join(d, "t.exe")
    if not os.path.exists(exe):
        sys.exit(open(os.path.join(d, "cl.log"), errors="replace").read())
    r = subprocess.run([exe], cwd=d, capture_output=True, text=True)
    print(r.stdout, end="")
print("ALLE TESTS BESTANDEN" if r.returncode == 0 else "TEST FEHLGESCHLAGEN")
sys.exit(r.returncode)
