"""Kollisionsprüfung Gehäuse ↔ bestückte Platine und Stützen ↔ Pads der Unterseite.

Aufruf: .venv/Scripts/python.exe src/check.py
"""
import math
import re
import sys
from pathlib import Path

from build123d import import_step

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gehaeuse as G  # noqa: E402

STEP = G.ROOT.parent / "hardware" / "gehaeuse" / "usb-pd-lernboard_bestueckt.step"
PCB = G.ROOT.parent / "hardware" / "usb-pd-lernboard.kicad_pcb"


def overlap(a, b, m=0.0):
    return (a.min.X - m < b.max.X and b.min.X - m < a.max.X and a.min.Y - m < b.max.Y
            and b.min.Y - m < a.max.Y and a.min.Z - m < b.max.Z and b.min.Z - m < a.max.Z)


def pads_bottom():
    """Pads auf B.Cu oder durchkontaktiert, absolute KiCad-Koordinaten."""
    s = PCB.read_text(encoding="utf8")
    out = []
    for fp in re.split(r"\n\t\(footprint ", s)[1:]:
        ref = re.search(r'\(property "Reference" "([^"]+)"', fp).group(1)
        m = re.search(r"\(at ([-\d.]+) ([-\d.]+)(?: ([-\d.]+))?\)", fp)
        X, Y, R = float(m.group(1)), float(m.group(2)), float(m.group(3) or 0)
        th = math.radians(R)
        for pm in re.finditer(r'\(pad "[^"]*" (\w+) \w+\s*\(at ([-\d.]+) ([-\d.]+)[^)]*\)\s*\(size ([-\d.]+) ([-\d.]+)\)(.*?)\(layers ([^)]*)\)', fp, re.S):
            kind, lx, ly, sx, sy, _, layers = pm.groups()
            if "B.Cu" not in layers and "*.Cu" not in layers:
                continue
            lx, ly = float(lx), float(ly)
            ax = X + lx * math.cos(th) + ly * math.sin(th)
            ay = Y - lx * math.sin(th) + ly * math.cos(th)
            out.append((ref, ax, ay, max(float(sx), float(sy)) / 2))
    return out


def wire_corridor():
    """Leitungsweg J3 → Buchsen (Litze ca. Ø 2,2 mm), nur zur Prüfung, kein Gehäuseteil."""
    from build123d import Pos, Rot, Cylinder
    z, d = 6.1, 2.2
    def seg(x0, y0, x1, y1):
        L = math.hypot(x1 - x0, y1 - y0)
        ang = math.degrees(math.atan2(-(y1 - y0), x1 - x0))
        return Pos((x0 + x1) / 2, -(y0 + y1) / 2, z) * Rot(0, 0, ang) * Rot(0, 90, 0) * Cylinder(d / 2, L)
    w = {}
    w["Leitung + (J3.1)"] = G.kcyl(61.85, 44.88, d, G.BOARD_T + 0.05, z) + seg(61.85, 44.88, 62.3, 43.0) + seg(62.3, 43.0, 62.3, 17.9) + seg(62.3, 17.9, 68.0, 17.9)
    w["Leitung − (J3.2)"] = G.kcyl(66.93, 44.88, d, G.BOARD_T + 0.05, z) + seg(66.93, 44.88, 64.6, 43.0) + seg(64.6, 43.0, 64.6, 24.0)
    return w


def main():
    lid, pods, plate, feats = G.build()
    feats.update({"[buchsen] " + k: v for k, v in wire_corridor().items()})
    asm = import_step(str(STEP))
    parts = []
    for n in asm.children:
        if n.label.startswith("step_dnp_PCB"):
            continue
        for s in n.solids():
            parts.append((n.label, s, s.bounding_box()))
    print(f"{len(parts)} Körper aus dem STEP, {len(feats)} Gehäusemerkmale")
    hits = 0
    for fname, f in feats.items():
        fb = f.bounding_box()
        for label, s, sb in parts:
            if not overlap(fb, sb):
                continue
            try:
                v = (f & s).volume
            except Exception as e:  # noqa: BLE001
                print(f"  ? {fname} × {label}: {e}")
                continue
            if v > 1e-3:
                hits += 1
                c = sb.center()
                print(f"  KOLLISION {fname} × {label} bei x {c.X:.1f} y {-c.Y:.1f}: {v:.3f} mm³")
    # Abstand Deckel zu Bauteilen (nur kleinster Abstand der Merkmale, grobe Übersicht)
    print("Kollisionen:", hits)
    check_internal(pods, lid, plate, feats)

    pads = pads_bottom()
    print(f"{len(pads)} Pads auf der Unterseite / durchkontaktiert")
    for (x, y) in G.SUPPORTS + G.MH:
        if (x, y) in G.MH:
            continue   # Zentrierstifte sitzen absichtlich in MH3/MH4
        r = G.SUPPORT_D / 2
        best = min(((math.hypot(px - x, py - y) - pr - r, ref) for ref, px, py, pr in pads))
        flag = "ok" if best[0] > 0.3 else "ZU NAH"
        print(f"  Stütze {x:5.1f}/{y:5.1f}: Abstand zum nächsten Pad {best[0]:5.2f} mm ({best[1]}) {flag}")


def check_internal(pods, lid, plate, feats):
    """Buchsen und Leitungen dürfen den Buchsen-Aufsatz und den Deckel nicht berühren."""
    pod = pods["buchsen"]
    n = 0
    for k, v in feats.items():
        if not (k.startswith("[buchsen] Buchse") or k.startswith("[buchsen] Leitung")):
            continue
        for name, part in (("Deckel", lid), ("Aufsatz", pod), ("Boden", plate)):
            vol = (v & part).volume
            if vol > 0.1:
                n += 1
                print(f"  BERÜHRUNG {k} × {name}: {vol:.2f} mm³")
    print("Buchsen/Leitungen gegen Gehäuse:", n)
    pairs = [("Deckel", lid, "Boden", plate)]
    for k, p in pods.items():
        pairs += [(f"Aufsatz {k}", p, "Deckel", lid), (f"Aufsatz {k}", p, "Boden", plate)]
    for a, pa, b, pb in pairs:
        v = (pa & pb).volume
        print(f"  {a} ∩ {b}: {v:.3f} mm³ {'ok' if v < 0.01 else 'ÜBERSCHNEIDUNG'}")


if __name__ == "__main__":
    main()
