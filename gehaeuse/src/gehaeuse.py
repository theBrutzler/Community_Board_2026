"""Gehäuse für das USB-PD-Lernboard (Deckel, Aufsatz, Bodenplatte; Rasten, ohne Schrauben).

Aufruf:  .venv/Scripts/python.exe src/gehaeuse.py
Ausgabe: out/deckel.*, out/aufsatz.*, out/aufsatz_flach.*, out/boden.* (3MF, STL; mit --step auch STEP)

Koordinaten: x wie KiCad, Modell-Y = -KiCad-y, z = 0 an der Platinenunterseite
(wie im STEP der bestückten Platine). Alle Positionen unten in KiCad-mm (kx, ky).
Maße aus hardware/gehaeuse/usb-pd-lernboard_bestueckt.step und der .kicad_pcb.

Druck (Annahme PETG, Düse 0,4): Deckel mit der Oberseite auf dem Bett,
Bodenplatte mit der Außenseite auf dem Bett. Keine Stützen nötig.
"""
from __future__ import annotations

import math
import re
from pathlib import Path

from build123d import (Align, Axis, Box, Cylinder, Edge, FontStyle, Mesher, Plane, Pos, Rectangle,
                       RectangleRounded, Rot, SlotArc, SlotCenterToCenter, Text, export_step,
                       export_stl, extrude, fillet, loft, offset)

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "out"
PENOID_MOD = ROOT.parent / "hardware" / "lib" / "logos.pretty" / "penoid.kicad_mod"

# --------------------------------------------------------------------------- Parameter
BOARD_W, BOARD_H, BOARD_T = 70.0, 50.0, 1.6     # Platine (KiCad x, y), Dicke
WALL = 1.6            # Wandstärke
TOP_T = 1.6           # Deckelstärke
R_OUT = 2.5           # Außenradius senkrechte Kanten
EDGE_FILLET = 0.8     # Rundung obere Außenkante
# Innenraum (KiCad-Koordinaten). USB-C steht 0,3 mm über die Platinenkante.
# v4 (Testdruck Chris 09.12.2026: Deckel ging kaum drauf) → mehr Spiel ringsum
IN_X0, IN_X1 = -0.7, 70.7            # USB-C steht 0,3 über → 0,4 Spiel
IN_Y0, IN_Y1 = -0.6, 50.4            # unten: Stößel Seitentaster enden bei 50,03
OLED_TOP = 7.09                      # Glasoberkante laut STEP (Parameter, falls Buchsenleiste)
Z_LID_IN = OLED_TOP + 0.3            # Deckelunterseite
Z_TOP = Z_LID_IN + TOP_T             # Oberseite
Z_FLOOR_IN = -3.0                    # Oberseite Bodenplatte (3 mm Raum unter der Platine)
FLOOR_T = 1.6
Z_BOT = Z_FLOOR_IN - FLOOR_T         # Unterseite
CLR = 0.3                            # Spiel Bodenplatte zu Wand
FIT = 0.3                            # Spiel zwischen Druckteilen (Aufsatz ↔ Deckel)
ENGRAVE = 0.6                        # Gravurtiefe
TEXT_GROW = 0.1                      # Schrift fetter machen (Versatz der Kontur), Düse 0,4
SLOT = 0.5                           # Schlitzbreite Bedientasten SW1–SW3 (funktionieren gut)
LEVER_SLOT = 0.8                     # Schlitzbreite Seitenhebel (v3: 0,5 → zugedruckt)
SNAP_SLOT = 0.8                      # Schlitzbreite neben den Rastlaschen
HINGE_T = 0.6                        # Restdicke Filmscharnier
HINGE_L = 1.5                        # Länge Filmscharnier

# Labortaster SW5–SW9 (TS365CA): Stößel 3 mm breit, z 2,59–4,10, Spitze bei ky 50,03
LAB_KEYS = [(17.0, "V+"), (26.0, "V−"), (35.0, "I+"), (44.0, "I−"), (53.0, "LAB")]
LEVER_W = 6.0
LEVER_HINGE_Y = 45.25                # Mitte Filmscharnier (ky)
LEVER_HINGE_L = 2.0                  # länger als bei den Zungen → weicher
LEVER_LEG_Z0 = 2.0                   # Unterkante Hebelbein
LEVER_GAP_Z0 = 0.6                   # darunter Freiraum bis hier (v3: 0,4 mm Spalt, zugedruckt)
PLUNGER_Z = (2.59, 4.10)
PLUNGER_TIP = 50.03                  # Spitze Tasterstößel (ky)
PLUNGER_D = 2.2                      # Stößel innen am Hebelbein (Zylinder)
PLUNGER_GAP = 0.15                   # Restspalt Stößel ↔ Tasterstößel

# Bedientasten SW1–SW3 (Master), Oberkante Taster 3,54
MKEYS = [26.0, 35.0, 44.0]
MKEY_Y = 31.9
MKEY_TOP = 3.54
TONGUE_W = 6.0
TONGUE_TIP_Y = 28.6
TONGUE_ROOT_Y = 40.0
PIN_D = 2.4

# LEDs D10–D13 (weiß 0603, Oberkante 2,4)
LEDS = [(50.4, "OUT"), (53.8, "LAB"), (56.8, "CL"), (59.8, "ST")]
LED_Y = 31.9
LED_HOLE = 2.2                       # v3: 1,6 zugedruckt
LED_SHIELD = (48.6, 61.0, 30.1, 33.7)  # Lichtblende um alle LEDs (x0, x1, y0, y1)
LED_TUBE_Z0 = 2.7
LED_LABEL_Y = 37.4
LED_LABEL_SIZE = 2.4

# Slave-Boot SW4: muss nicht erreichbar sein (Chris 08.12.2026), kein Loch

# Display-Fenster (sichtbare Fläche laut STEP)
WIN = (23.09, 46.91, 7.20, 23.20)    # x0, x1, y0, y1
WIN_CHAMFER = 1.0

# Platinenlöcher MH3/MH4 (M3) als Zentrierung (Stifte von unten), Klemmrohr von oben nur
# an MH4 (über MH3 sitzt die Buchsenmutter). Dazu Niederhalter auf der Platinenoberseite.
MH = [(66.5, 3.5), (3.5, 16.5)]
CLAMP_AT = [(3.5, 16.5)]
CLAMP_OD, CLAMP_ID = 5.0, 3.3
PIN_MH_D = 2.7
HOLD_POSTS = [(68.8, 48.3)]          # Stift vom Deckel auf die Platine, Ø 2,4
HOLD_D = 2.4

# Stützen unter der Platine (frei von Pads auf der Unterseite, siehe check.py)
SUPPORTS = [(1.8, 1.8), (20.0, 1.5), (50.0, 1.5), (68.3, 25.0), (1.8, 48.3),
            (68.3, 48.3), (35.0, 40.0)]
SUPPORT_D = 3.0

# USB-C: Öffnung der Buchse y 33,9 ± 4,47, z 1,69–4,86 → Öffnung für den Stecker-Überwurf
USB_Y = 33.9
USB_Z = (1.69 + 4.86) / 2
USB_OPEN = (12.6, 6.8, 1.6)          # Breite (y), Höhe (z), Eckradius

# Laborbuchsen statt Kabelausgang J3 (Chris 08.12.2026): oben rechts in der rechten Wand,
# Richtung wie der USB-C-Ausgang. Eigenes Druckteil „Aufsatz“, weil im Deckel zu wenig Höhe ist.
# Annahme Buchse 4 mm mit M6-Gewinde (Maße nicht von Chris bestätigt):
SOCK_HOLE = 6.2                      # Einbauloch
SOCK_BODY_D = 8.0                    # Körper hinter der Wand (Hüllmaß inkl. Lötfahne)
SOCK_BODY_L = 19.0                   # Einbaulänge hinter der Wand
SOCK_NUT_AF, SOCK_NUT_T = 10.0, 4.0  # Mutter SW 10, Dicke
SOCK_Z = 10.6                        # Achshöhe: Loch ganz über der Wandoberkante des Deckels (Z_SEAM)
SOCK_Y = [(17.9, "+"), (6.3, "−")]   # ky, Polarität: J3 Pad 1 = VBUS_OUT (+), Pad 2 = GND (−)
# Aufsatz v4: sitzt als Einsatz in einer Öffnung des Deckels. Der Deckel behält alle Wände
# (in der Ecke bis Z_SEAM), Falz an der linken und vorderen Kante. Schürzen innen an allen
# vier Seiten führen den Aufsatz, Haken mit flacher Rastfläche halten ihn.
LID_EDGE_X = 50.3                    # Öffnung im Deckel ab hier (x)
LID_EDGE_Y = 24.6                    # Öffnung im Deckel bis hier (ky)
REB_W, REB_D = 1.0, 0.8              # Falz: Breite, Tiefe
POD_X0 = LID_EDGE_X - REB_W + FIT    # Außenkante Aufsatz oben links
POD_Y1 = LID_EDGE_Y + REB_W - FIT    # Außenkante Aufsatz oben vorne
POD_WALL = 1.6
POD_TOP = SOCK_Z + SOCK_NUT_AF / math.sqrt(3) + 0.5 + POD_WALL   # Oberseite Buchsen-Aufsatz
APRON_T = 1.0                        # Führungsschürzen und Haken
APRON_Z0 = 4.0                       # Unterkante Schürzen (Bauteile darunter ≤ 2,65)
APRONS = {"L": (1.0, 23.5), "F": (51.0, 60.5), "B": (52.0, 66.0), "R": (1.0, 23.5)}  # R nur flach
POD_HOOKS = [("L", 12.0), ("F", 53.0), ("F", 57.5)]   # Schnapphaken in den Deckel
POD_HOOK_W = 4.5
POD_HOOK_BUMP = 0.8                  # Nase, Überdeckung mit der Leiste 0,5
POD_SKIRT_Z0 = 4.3                   # Unterkante der Rastleiste am Deckel
SKIRT_T = 1.0
# Varianten des Aufsatzes: "buchsen" (hoch, zwei Laborbuchsen) und "flach" (Blindstück,
# bündig mit dem Deckel, ohne Buchsen, mit Klemmrohr über MH3). Gleicher Deckel, gleicher Boden.
POD_VARIANTS = ("buchsen", "flach")
HOLD_RIBS = [(52.0, 58.0, "N"), (12.0, 15.0, "E")]    # Niederhalter an den Deckelwänden (Ecke)

# Summer BZ1
BUZZER = (4.6, 46.4)

# Lüftung über/unter dem Leistungspfad (Q70, Q71)
VENT_X = [9.0, 11.5, 14.0, 16.5, 19.0]
VENT_Y = (35.5, 42.0)
VENT_W = 1.0

# Rastlaschen: (Wand, Position entlang der Wand)
SNAPS = [("N", 20.0), ("N", 38.0), ("W", 12.0), ("W", 46.0), ("E", 46.0), ("N", 62.0), ("E", 12.0)]
SNAP_W = 6.0
SNAP_TOP = 2.0                       # Oberkante der Lasche (z)
SNAP_RECESS = 0.4                    # Lasche außen dünner → 1,2 mm
SNAP_BUMP = 0.5                      # Rasthöhe
SNAP_Z = Z_BOT + 0.65                # Mitte Rastnase
Z_SEAM = Z_LID_IN                    # Wandoberkante des Deckels in der Aufsatz-Ecke

# Logos und Schrift
PENOID_C, PENOID_SIZE = (10.0, 16.0), 13.0
BLOCK_C, BLOCK_SIZE = (60.5, 11.5), 11.0     # auf dem Aufsatz
SIGNATURE = ["Gehäuse: Claude Opus 5.5", "für theBrutzler · 12/2026"]


def P(kx: float, ky: float, z: float = 0.0):
    """KiCad-Koordinate → Modell."""
    return (kx, -ky, z)


def kbox(x0, x1, y0, y1, z0, z1):
    """Quader aus KiCad-Grenzen."""
    return Pos((x0 + x1) / 2, -(y0 + y1) / 2, z0) * Box(
        x1 - x0, y1 - y0, z1 - z0, align=(Align.CENTER, Align.CENTER, Align.MIN))


def kcyl(kx, ky, d, z0, z1):
    return Pos(kx, -ky, z0) * Cylinder(d / 2, z1 - z0, align=(Align.CENTER, Align.CENTER, Align.MIN))


def engrave(sketch, z_surface, depth=ENGRAVE, down=True):
    """Prisma zum Gravieren: Skizze an der Fläche, um depth in das Teil."""
    if down:
        return extrude(Plane.XY.offset(z_surface - depth) * sketch, amount=depth + 0.2)
    return extrude(Plane.XY.offset(z_surface - 0.2) * sketch, amount=depth + 0.2)


def stroke(p1, p2, w):
    (x1, y1), (x2, y2) = p1, p2
    d = math.hypot(x2 - x1, y2 - y1)
    ang = math.degrees(math.atan2(y2 - y1, x2 - x1))
    return Pos((x1 + x2) / 2, (y1 + y2) / 2) * Rot(0, 0, ang) * SlotCenterToCenter(d, w)


# --------------------------------------------------------------------------- Logos
def penoid_sketch(cx, cy, size):
    """Penoid-Logo aus dem KiCad-Footprint (Linien und Bögen), Größe = Breite in mm."""
    txt = PENOID_MOD.read_text(encoding="utf8")
    lines = [tuple(map(float, m)) for m in re.findall(
        r"\(fp_line\s*\(start ([-\d.]+) ([-\d.]+)\)\s*\(end ([-\d.]+) ([-\d.]+)\)", txt)]
    arcs = [tuple(map(float, m)) for m in re.findall(
        r"\(fp_arc\s*\(start ([-\d.]+) ([-\d.]+)\)\s*\(mid ([-\d.]+) ([-\d.]+)\)\s*\(end ([-\d.]+) ([-\d.]+)\)", txt)]
    pts = [p for l in lines for p in (l[:2], l[2:])] + [p for a in arcs for p in (a[:2], a[2:4], a[4:])]
    xs, ys = [p[0] for p in pts], [p[1] for p in pts]
    w0 = 0.3
    span = max(max(xs) - min(xs), max(ys) - min(ys)) + w0
    s = size / span
    mx, my = (max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2

    def tr(x, y):  # Footprint (y unten) → Modell
        return (cx + (x - mx) * s, -(cy + (y - my) * s))

    w = max(w0 * s, 0.8)
    sk = None
    for x1, y1, x2, y2 in lines:
        f = stroke(tr(x1, y1), tr(x2, y2), w)
        sk = f if sk is None else sk + f
    for x1, y1, x2, y2, x3, y3 in arcs:
        e = Edge.make_three_point_arc((*tr(x1, y1), 0), (*tr(x2, y2), 0), (*tr(x3, y3), 0))
        sk = sk + SlotArc(e, w)
    return sk


# Kurzschluss-Block nach dem Bild von Chris (08.12.2026), Pixelkoordinaten, y nach unten
_BLOCK_POLYS = [
    [(68, 160), (440, 160), (440, 530), (68, 530), (68, 160)],      # Vorderseite
    [(68, 160), (175, 55), (545, 55), (440, 160)],                   # Oberseite
    [(545, 55), (545, 425), (440, 530)],                             # rechte Seite
    [(120, 213), (120, 375), (200, 295), (200, 505)],                # Blitz links ↓
    [(145, 455), (200, 510), (255, 455)],                            # Pfeilspitze unten
    [(385, 505), (385, 345), (305, 425), (305, 218)],                # Blitz rechts ↑
    [(250, 268), (305, 213), (360, 268)],                            # Pfeilspitze oben
]


def block_sketch(cx, cy, size):
    xs = [p[0] for pl in _BLOCK_POLYS for p in pl]
    ys = [p[1] for pl in _BLOCK_POLYS for p in pl]
    w_px = 22
    s = size / (max(xs) - min(xs) + w_px)
    mx, my = (max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2
    w = max(w_px * s, 0.8)

    def tr(x, y):
        return (cx + (x - mx) * s, -(cy + (y - my) * s))

    sk = None
    for pl in _BLOCK_POLYS:
        for a, b in zip(pl, pl[1:]):
            f = stroke(tr(*a), tr(*b), w)
            sk = f if sk is None else sk + f
    return sk


def bold(t, size):
    sk = Text(t, font_size=size, font="Arial", font_style=FontStyle.BOLD, align=(Align.CENTER, Align.CENTER))
    try:
        return offset(sk, TEXT_GROW)
    except Exception:  # noqa: BLE001
        return sk


def text(t, kx, ky, size, rot=0.0):
    return Pos(kx, -ky) * Rot(0, 0, rot) * bold(t, size)


# --------------------------------------------------------------------------- Bauteile
OX0, OX1 = IN_X0 - WALL, IN_X1 + WALL
OY0, OY1 = IN_Y0 - WALL, IN_Y1 + WALL


def rounded_block(x0, x1, y0, y1, r, z0, z1):
    sk = Pos((x0 + x1) / 2, -(y0 + y1) / 2) * RectangleRounded(x1 - x0, y1 - y0, r)
    return extrude(Plane.XY.offset(z0) * sk, amount=z1 - z0)


def snap_tab(wall, pos):
    """Rastlasche in der Wand (hängt nach unten, Nase innen). Liefert (Schnitte, Nase, Nut)."""
    s45 = SNAP_BUMP * math.sqrt(2)
    cuts = []
    along = (pos - SNAP_W / 2, pos + SNAP_W / 2)
    if wall == "N":
        for a0 in (along[0] - SNAP_SLOT, along[1]):
            cuts.append(kbox(a0, a0 + SNAP_SLOT, OY0 - 1, IN_Y0 + 0.01, Z_BOT - 1, SNAP_TOP))
        cuts.append(kbox(*along, OY0 - 1, OY0 + SNAP_RECESS, Z_BOT - 1, SNAP_TOP))
        bump = Pos(pos, -IN_Y0, SNAP_Z) * Rot(45, 0, 0) * Box(SNAP_W, s45, s45)
        pocket = Pos(pos, -IN_Y0, SNAP_Z) * Rot(45, 0, 0) * Box(SNAP_W + 1.0, s45 + 0.5, s45 + 0.5)
    else:
        xw_in = IN_X0 if wall == "W" else IN_X1
        xw_out = OX0 if wall == "W" else OX1
        sgn = -1 if wall == "W" else 1
        xa, xb = sorted((xw_in - sgn * 0.01, xw_out + sgn * 1))
        for a0 in (along[0] - SNAP_SLOT, along[1]):
            cuts.append(kbox(xa, xb, a0, a0 + SNAP_SLOT, Z_BOT - 1, SNAP_TOP))
        xr0, xr1 = sorted((xw_out + sgn * 1, xw_out - sgn * SNAP_RECESS))
        cuts.append(kbox(xr0, xr1, *along, Z_BOT - 1, SNAP_TOP))
        bump = Pos(xw_in, -pos, SNAP_Z) * Rot(0, 45, 0) * Box(s45, SNAP_W, s45)
        pocket = Pos(xw_in, -pos, SNAP_Z) * Rot(0, 45, 0) * Box(s45 + 0.5, SNAP_W + 1.0, s45 + 0.5)
    return cuts, bump, pocket


# Anschläge für die Bodenplatte: kleine Leisten innen an den Wänden (Wand, Position),
# frei von Stützen und Rastlaschen. Die Platte stößt mit ihrer Oberseite dagegen.
STOPS = [("W", 30.0), ("E", 30.0), ("N", 30.0), ("S", 8.0), ("S", 62.0), ("N", 55.0)]
STOP_L, STOP_D = 4.0, 0.8


def wall_stop(wall, pos):
    z0, z1 = Z_FLOOR_IN, Z_FLOOR_IN + 1.5
    a, b = pos - STOP_L / 2, pos + STOP_L / 2
    if wall == "W":
        return kbox(IN_X0 - 0.5, IN_X0 + STOP_D, a, b, z0, z1)
    if wall == "E":
        return kbox(IN_X1 - STOP_D, IN_X1 + 0.5, a, b, z0, z1)
    if wall == "N":
        return kbox(a, b, IN_Y0 - 0.5, IN_Y0 + STOP_D, z0, z1)
    return kbox(a, b, IN_Y1 - STOP_D, IN_Y1 + 0.5, z0, z1)


def build_pod(variant, feats):
    """Aufsatz oben rechts als Einsatz. "buchsen": hoch mit Laborbuchsen, "flach": Blindstück."""
    tag = f"[{variant}] "
    high = variant == "buchsen"
    top = POD_TOP if high else Z_TOP
    outer = rounded_block(OX0, OX1, OY0, OY1, R_OUT, Z_BOT, top)
    outer = fillet(outer.edges().group_by(Axis.Z)[-1], EDGE_FILLET)
    ax0, ay1 = LID_EDGE_X + FIT, LID_EDGE_Y - FIT          # Innenkante der Öffnung minus Spiel
    region = kbox(POD_X0, OX1 + 1, OY0 - 1, POD_Y1, Z_TOP - REB_D, top + 1) + \
        kbox(ax0, OX1 + 1, OY0 - 1, ay1, Z_SEAM, top + 1)
    pod = outer & region
    if high:
        void = rounded_block(IN_X0, IN_X1, IN_Y0, IN_Y1, R_OUT - WALL, Z_SEAM - 1, top - POD_WALL) & \
            kbox(POD_X0 + POD_WALL, IN_X1, IN_Y0 - 1, POD_Y1 - POD_WALL, Z_SEAM - 1, top)
        pod -= void
    root = Z_TOP - REB_D if high else Z_SEAM               # Wurzel der Haken
    # Führungsschürzen innen an allen vier Seiten der Öffnung
    aprons = []
    a, b = APRONS["L"]
    aprons.append(kbox(ax0, ax0 + APRON_T, a, b, APRON_Z0, root + 0.01))
    a, b = APRONS["F"]
    aprons.append(kbox(a, b, ay1 - APRON_T, ay1, APRON_Z0, root + 0.01))
    a, b = APRONS["B"]
    aprons.append(kbox(a, b, IN_Y0 + FIT, IN_Y0 + FIT + APRON_T, APRON_Z0, Z_SEAM + 0.01) +
                  kbox(a, b, IN_Y0 - 0.01, IN_Y0 + FIT + APRON_T, Z_SEAM, Z_SEAM + 1.5))
    if not high:   # rechts sitzen sonst die Buchsenmuttern
        a, b = APRONS["R"]
        aprons.append(kbox(IN_X1 - FIT - APRON_T, IN_X1 - FIT, a, b, APRON_Z0, Z_SEAM + 0.01) +
                      kbox(IN_X1 - FIT - APRON_T, IN_X1 + 0.01, a, b, Z_SEAM, Z_SEAM + 1.5))
    for k, ap in zip("LFBR", aprons):
        pod += ap
        feats[tag + f"Schürze {k}"] = ap
    # Schnapphaken: Teil der Schürze, freigeschlitzt, Nase mit flacher Rastfläche
    zc = POD_SKIRT_Z0 - 0.15
    tip = zc - POD_HOOK_BUMP - 0.2
    d = POD_HOOK_BUMP * math.sqrt(2)
    for side, pos in POD_HOOKS:
        hw = POD_HOOK_W / 2
        if side == "L":
            for s0 in (pos - hw - SNAP_SLOT, pos + hw):
                pod -= kbox(ax0 - 0.05, ax0 + APRON_T + 0.7, s0, s0 + SNAP_SLOT, tip - 1, root)
            tongue = kbox(ax0, ax0 + APRON_T, pos - hw, pos + hw, tip, APRON_Z0 + 0.01)
            bump = (Pos(ax0, -pos, zc) * Rot(0, 45, 0) * Box(d, POD_HOOK_W, d)) & \
                kbox(ax0 - 1, ax0 + 0.01, pos - hw, pos + hw, zc - 1, zc)
        else:
            for s0 in (pos - hw - SNAP_SLOT, pos + hw):
                pod -= kbox(s0, s0 + SNAP_SLOT, ay1 - APRON_T - 0.7, ay1 + 0.05, tip - 1, root)
            tongue = kbox(pos - hw, pos + hw, ay1 - APRON_T, ay1, tip, APRON_Z0 + 0.01)
            bump = (Pos(pos, -ay1, zc) * Rot(45, 0, 0) * Box(POD_HOOK_W, d, d)) & \
                kbox(pos - hw, pos + hw, ay1 - 0.01, ay1 + 1, zc - 1, zc)
        hook = tongue + bump
        pod += hook
        feats[tag + f"Haken Aufsatz {side}{pos:.0f}"] = hook
    if high:
        for ky, pol in SOCK_Y:
            pod -= Pos(IN_X1 - 1, -ky, SOCK_Z) * Rot(0, 90, 0) * Cylinder(SOCK_HOLE / 2, 2 * POD_WALL + 4)
            pod -= engrave(text(pol, OX1 - 3.2, ky, 4.0), top)
            body = Pos(IN_X1 - SOCK_BODY_L / 2, -ky, SOCK_Z) * Rot(0, 90, 0) * Cylinder(SOCK_BODY_D / 2, SOCK_BODY_L)
            nut = Pos(IN_X1 - SOCK_NUT_T / 2, -ky, SOCK_Z) * Box(SOCK_NUT_T, SOCK_NUT_AF / math.sqrt(3) * 2, SOCK_NUT_AF)
            feats[tag + f"Buchse {pol} (Platzhalter)"] = body + nut
    else:
        x, y = MH[0]
        t = kcyl(x, y, CLAMP_OD, BOARD_T, Z_SEAM + 0.1) - kcyl(x, y, CLAMP_ID, BOARD_T - 1, Z_SEAM)
        pod += t
        feats[tag + "Klemmrohr MH3"] = t
    pod -= engrave(block_sketch(*BLOCK_C, BLOCK_SIZE), top)
    return pod


def build():
    feats = {}   # benannte Innenteile für die Kollisionsprüfung (einfache Körper)
    plate_pockets = []

    # ================================================================ Deckel
    outer = rounded_block(OX0, OX1, OY0, OY1, R_OUT, Z_BOT, Z_TOP)
    outer = fillet(outer.edges().group_by(Axis.Z)[-1], EDGE_FILLET)
    inner = rounded_block(IN_X0, IN_X1, IN_Y0, IN_Y1, R_OUT - WALL, Z_BOT - 1, Z_LID_IN)
    lid = outer - inner
    walls_all = outer - rounded_block(IN_X0, IN_X1, IN_Y0, IN_Y1, R_OUT - WALL, Z_BOT - 1, Z_TOP + 1)
    feats["Wand Deckel"] = walls_all
    for a, b, wall in HOLD_RIBS:
        if wall == "N":
            nh = kbox(a, b, IN_Y0 - 0.01, 0.8, BOARD_T + 0.05, 2.8)
        else:
            nh = kbox(69.2, IN_X1 + 0.01, a, b, BOARD_T + 0.05, 2.8)
        lid += nh
        feats[f"Niederhalter Wand {wall}"] = nh

    for wall, pos in STOPS:
        st = wall_stop(wall, pos)
        lid += st
        feats[f"Anschlag {wall}{pos:.0f}"] = st

    for (x, y) in CLAMP_AT:
        t = kcyl(x, y, CLAMP_OD, BOARD_T, Z_LID_IN + 0.1) - kcyl(x, y, CLAMP_ID, BOARD_T - 1, Z_LID_IN)
        lid += t
        feats[f"Klemmrohr {x:.0f}/{y:.0f}"] = t
    for (x, y) in HOLD_POSTS:
        t = kcyl(x, y, HOLD_D, BOARD_T, Z_LID_IN + 0.1)
        lid += t
        feats[f"Niederhalter {x:.0f}/{y:.0f}"] = t

    # Display-Fenster mit Fase nach außen
    x0, x1, y0, y1 = WIN
    w, h = x1 - x0, y1 - y0
    c = Pos((x0 + x1) / 2, -(y0 + y1) / 2)
    win = loft([Plane.XY.offset(Z_LID_IN - 0.1) * c * Rectangle(w, h),
                Plane.XY.offset(Z_TOP - WIN_CHAMFER) * c * Rectangle(w, h)]) + \
        loft([Plane.XY.offset(Z_TOP - WIN_CHAMFER) * c * Rectangle(w, h),
              Plane.XY.offset(Z_TOP + 0.01) * c * Rectangle(w + 2 * WIN_CHAMFER, h + 2 * WIN_CHAMFER)])
    lid -= win

    # LEDs: Lichtrohre, Löcher, Beschriftung darunter
    shield = kbox(*LED_SHIELD, LED_TUBE_Z0, Z_LID_IN + 0.1)
    lid += shield
    feats["Lichtblende LEDs"] = shield
    for x, lbl in LEDS:
        lid -= kcyl(x, LED_Y, LED_HOLE, LED_TUBE_Z0 - 1, Z_TOP + 1)
        lid -= engrave(text(lbl, x, LED_LABEL_Y, LED_LABEL_SIZE, rot=90), Z_TOP)

    # Bedientasten SW1–SW3: Zunge mit Filmscharnier und Stößel
    for i, x in enumerate(MKEYS):
        xl, xr = x - TONGUE_W / 2, x + TONGUE_W / 2
        lid -= kbox(xl - SLOT, xl, TONGUE_TIP_Y - SLOT, TONGUE_ROOT_Y, Z_LID_IN - 1, Z_TOP + 1)
        lid -= kbox(xr, xr + SLOT, TONGUE_TIP_Y - SLOT, TONGUE_ROOT_Y, Z_LID_IN - 1, Z_TOP + 1)
        lid -= kbox(xl - SLOT, xr + SLOT, TONGUE_TIP_Y - SLOT, TONGUE_TIP_Y, Z_LID_IN - 1, Z_TOP + 1)
        lid -= kbox(xl, xr, TONGUE_ROOT_Y - HINGE_L, TONGUE_ROOT_Y, Z_LID_IN - 1, Z_TOP - HINGE_T)
        pin = kcyl(x, MKEY_Y, PIN_D, MKEY_TOP + 0.15, Z_LID_IN + 0.1)
        lid += pin
        feats[f"Stößel SW{i + 1}"] = pin
        lid -= kcyl(x, MKEY_Y, 4.6, Z_TOP - ENGRAVE, Z_TOP + 1) - kcyl(x, MKEY_Y, 3.8, Z_TOP - 2, Z_TOP + 2)

    # Labortaster SW5–SW9: Winkelhebel mit Filmscharnier
    y_front_in, y_front_out = IN_Y1, OY1
    hinge_y0, hinge_y1 = LEVER_HINGE_Y - LEVER_HINGE_L / 2, LEVER_HINGE_Y + LEVER_HINGE_L / 2
    for x, lbl in LAB_KEYS:
        xl, xr = x - LEVER_W / 2, x + LEVER_W / 2
        for sx0 in (xl - LEVER_SLOT, xr):
            lid -= kbox(sx0, sx0 + LEVER_SLOT, hinge_y0, y_front_out + 1, LEVER_GAP_Z0, Z_TOP + 1)
        lid -= kbox(xl - LEVER_SLOT, xr + LEVER_SLOT, y_front_in - 0.1, y_front_out + 1, LEVER_GAP_Z0, LEVER_LEG_Z0)
        lid -= kbox(xl, xr, hinge_y0, hinge_y1, Z_LID_IN - 1, Z_TOP - HINGE_T)
        # Stößel innen am Hebelbein, mittig auf den Tasterstößel
        y_tip = PLUNGER_TIP + PLUNGER_GAP
        y_end = y_front_in + 0.3
        stem = Pos(x, -(y_tip + y_end) / 2, sum(PLUNGER_Z) / 2) * Rot(90, 0, 0) * Cylinder(PLUNGER_D / 2, y_end - y_tip)
        lid += stem
        feats[f"Hebel {lbl}"] = stem + kbox(xl, xr, y_front_in, y_front_out, LEVER_LEG_Z0, Z_LID_IN)
        lid -= engrave(text(lbl, x, 48.9, 2.2 if lbl == "LAB" else 2.8), Z_TOP)

    # USB-C-Öffnungen
    for xw in (OX0, OX1):
        sk = RectangleRounded(USB_OPEN[0], USB_OPEN[1], USB_OPEN[2])
        lid -= Pos(xw, -USB_Y, USB_Z) * Rot(0, 90, 0) * Rot(0, 0, 90) * extrude(sk, amount=2 * WALL + 2, both=True)
    lid -= engrave(text("IN", 3.6, 27.0, 3.0), Z_TOP)
    lid -= engrave(text("OUT", 65.8, 42.5, 3.0), Z_TOP)

    # Summer, Lüftung, Logo
    bx, by = BUZZER
    for dx, dy in [(0, 0), (-1.6, 0), (1.6, 0), (0, -1.6), (0, 1.6)]:
        lid -= kcyl(bx + dx, by + dy, 1.0, Z_LID_IN - 1, Z_TOP + 1)
    for vx in VENT_X:
        lid -= kbox(vx - VENT_W / 2, vx + VENT_W / 2, *VENT_Y, Z_LID_IN - 1, Z_TOP + 1)
    lid -= engrave(penoid_sketch(*PENOID_C, PENOID_SIZE), Z_TOP)

    # Rastlaschen im Deckel
    for wall, pos in SNAPS:
        cuts, bump, pocket = snap_tab(wall, pos)
        for ct in cuts:
            lid -= ct
        lid += bump
        plate_pockets.append(pocket)

    # Öffnung für den Aufsatz: Falz an der linken und vorderen Kante, Wände bis Z_SEAM
    lid -= kbox(LID_EDGE_X - REB_W, OX1 + 1, OY0 - 1, LID_EDGE_Y + REB_W, Z_TOP - REB_D, Z_TOP + 1)
    lid -= kbox(LID_EDGE_X, OX1 + 1, OY0 - 1, LID_EDGE_Y, Z_SEAM, Z_TOP + 1)
    # Rastleisten unter der Deckelkante für die Haken des Aufsatzes
    for side, pos in POD_HOOKS:
        e = POD_HOOK_W / 2 + 1.0
        if side == "L":
            sk = kbox(LID_EDGE_X - SKIRT_T, LID_EDGE_X, pos - e, pos + e, POD_SKIRT_Z0, Z_LID_IN + 0.1)
        else:
            sk = kbox(pos - e, pos + e, LID_EDGE_Y, LID_EDGE_Y + SKIRT_T, POD_SKIRT_Z0, Z_LID_IN + 0.1)
        lid += sk
        feats[f"Rastleiste Aufsatz {side}{pos:.0f}"] = sk

    # ================================================================ Aufsätze
    pods = {}
    for variant in POD_VARIANTS:
        pods[variant] = build_pod(variant, feats)

    # ================================================================ Bodenplatte
    plate = rounded_block(IN_X0 + CLR, IN_X1 - CLR, IN_Y0 + CLR, IN_Y1 - CLR,
                          R_OUT - WALL - CLR, Z_BOT, Z_FLOOR_IN)
    for pk in plate_pockets:
        plate -= pk
    for (x, y) in MH:
        plate += kcyl(x, y, CLAMP_OD, Z_FLOOR_IN - 0.1, 0.0) + kcyl(x, y, PIN_MH_D, 0.0, BOARD_T + 1.6)
        feats[f"Zentrierstift {x:.0f}/{y:.0f}"] = kcyl(x, y, CLAMP_OD, Z_FLOOR_IN, 0.0)
    for (x, y) in SUPPORTS:
        post = kcyl(x, y, SUPPORT_D, Z_FLOOR_IN - 0.1, 0.0)
        plate += post
        feats[f"Stütze {x:.0f}/{y:.0f}"] = post
    for vx in VENT_X:
        plate -= kbox(vx - VENT_W / 2, vx + VENT_W / 2, *VENT_Y, Z_BOT - 1, Z_FLOOR_IN + 1)
    for i, line in enumerate(SIGNATURE):
        t = bold(line, 3.0 if i == 0 else 2.6)
        t = t.mirror(Plane.YZ)          # von unten gesehen richtig herum
        sk = Pos(35.0, -26.0 + 3.0 - i * 5.0) * t
        plate -= extrude(Plane.XY.offset(Z_BOT - 0.2) * sk, amount=ENGRAVE + 0.2)
    return lid, pods, plate, feats


def export(lid, pods, plate, step=False):
    """3MF und STL zum Drucken; STEP (groß, 0,5–4,5 MB je Teil) nur mit --step."""
    OUT.mkdir(exist_ok=True)
    parts = {"deckel": lid, "boden": plate, "aufsatz": pods["buchsen"], "aufsatz_flach": pods["flach"]}
    for name, part in parts.items():
        if step:
            export_step(part, str(OUT / f"{name}.step"))
        export_stl(part, str(OUT / f"{name}.stl"), tolerance=0.02, angular_tolerance=0.2)
        m = Mesher()
        m.add_shape(part, linear_deflection=0.02, angular_deflection=0.2)
        m.write(str(OUT / f"{name}.3mf"))


if __name__ == "__main__":
    import sys
    import time
    t = time.time()
    lid, pods, plate, feats = build()
    print(f"gebaut in {time.time() - t:.1f} s; gültig: Deckel {lid.is_valid}, Boden {plate.is_valid}, "
          + ", ".join(f"Aufsatz {k} {v.is_valid}" for k, v in pods.items()))
    print(f"Höhe mit Buchsen-Aufsatz {POD_TOP - Z_BOT:.1f} mm, flach {Z_TOP - Z_BOT:.1f} mm; Volumen Deckel {lid.volume / 1000:.1f} cm³, "
          + ", ".join(f"Aufsatz {k} {v.volume / 1000:.1f} cm³" for k, v in pods.items()) + f", Boden {plate.volume / 1000:.1f} cm³")
    export(lid, pods, plate, step="--step" in sys.argv)
    print("exportiert nach", OUT)
