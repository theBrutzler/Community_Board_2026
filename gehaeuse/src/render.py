"""Einfacher Software-Renderer (numpy, orthografisch) für Kontrollbilder als PNG.

Aufruf: .venv/Scripts/python.exe src/render.py
Liest die STL aus out/, schreibt die Ansichten für die README nach bilder/
"""
import struct
import zlib
from pathlib import Path

import numpy as np

OUT = Path(__file__).resolve().parents[1] / "out"


def load_stl(p):
    data = p.read_bytes()
    if data[:5] == b"solid" and b"facet" in data[:400]:
        v = [list(map(float, l.split()[1:4])) for l in data.decode().splitlines() if l.strip().startswith("vertex")]
        return np.array(v, dtype=np.float64).reshape(-1, 3, 3)
    n = struct.unpack("<I", data[80:84])[0]
    arr = np.frombuffer(data, dtype=np.dtype([("n", "<3f4"), ("v", "<9f4"), ("a", "<u2")]), count=n, offset=84)
    return arr["v"].astype(np.float64).reshape(-1, 3, 3)


def write_png(path, img):
    h, w, _ = img.shape
    raw = b"".join(b"\x00" + img[y].tobytes() for y in range(h))
    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) \
        + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    path.write_bytes(png)


def look(eye_dir, up=(0, 0, 1)):
    f = -np.asarray(eye_dir, float); f /= np.linalg.norm(f)
    r = np.cross(f, up);
    if np.linalg.norm(r) < 1e-6:
        r = np.cross(f, (0, 1, 0))
    r /= np.linalg.norm(r); u = np.cross(r, f)
    return np.stack([r, u, -f])   # Zeilen: x, y, z (z zum Betrachter)


def render(meshes, eye_dir, path, W=1400, H=1000, pad=0.06, up=(0, 0, 1), depth=0.0, crop=None):
    R = look(eye_dir, up)
    light = R.T @ np.array([0.35, 0.55, 0.75])
    allp = np.concatenate([m.reshape(-1, 3) for m, _ in meshes]) @ R.T
    lo, hi = allp.min(0), allp.max(0)
    zmax = hi[2]
    if crop is not None:
        lo = np.array([crop[0], crop[2], lo[2]]); hi = np.array([crop[1], crop[3], hi[2]])
    s = min(W / (hi[0] - lo[0]), H / (hi[1] - lo[1])) * (1 - 2 * pad)
    ox = W / 2 - s * (lo[0] + hi[0]) / 2
    oy = H / 2 + s * (lo[1] + hi[1]) / 2
    img = np.full((H, W, 3), (29, 32, 38), np.float64)
    zb = np.full((H, W), -np.inf)
    for tris, col in meshes:
        n = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
        n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
        shade = 0.35 + 0.65 * np.abs(n @ light)
        P = tris @ R.T
        X = P[..., 0] * s + ox
        Y = -P[..., 1] * s + oy
        Z = P[..., 2]
        for i in range(len(tris)):
            x, y, z = X[i], Y[i], Z[i]
            x0, x1 = int(max(np.floor(x.min()), 0)), int(min(np.ceil(x.max()), W - 1))
            y0, y1 = int(max(np.floor(y.min()), 0)), int(min(np.ceil(y.max()), H - 1))
            if x0 > x1 or y0 > y1:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            d = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
            if abs(d) < 1e-12:
                continue
            a = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / d
            b = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / d
            c = 1 - a - b
            m = (a >= -1e-6) & (b >= -1e-6) & (c >= -1e-6)
            if not m.any():
                continue
            zz = a * z[0] + b * z[1] + c * z[2]
            sub = zb[y0:y1 + 1, x0:x1 + 1]
            m &= zz > sub
            sub[m] = zz[m]
            k = shade[i] * (1 - np.clip(depth * (zmax - zz[m]), 0, 0.6))
            img[y0:y1 + 1, x0:x1 + 1][m] = np.asarray(col) * k[:, None]
    write_png(path, np.clip(img, 0, 255).astype(np.uint8))
    print("geschrieben", path.name)


if __name__ == "__main__":
    IMG = OUT.parent / "bilder"
    IMG.mkdir(exist_ok=True)
    lid = load_stl(OUT / "deckel.stl")
    pod = load_stl(OUT / "aufsatz.stl")
    flat = load_stl(OUT / "aufsatz_flach.stl")
    plate = load_stl(OUT / "boden.stl")
    yellow, orange, blue = (232, 197, 71), (222, 120, 60), (74, 144, 217)
    render([(lid, yellow), (pod, orange)], (0.9, -1.3, 1.0), IMG / "gehaeuse_buchsen.png", W=1200, H=850)
    render([(lid, yellow), (flat, orange)], (0.9, -1.3, 1.0), IMG / "gehaeuse_flach.png", W=1200, H=850)
    render([(lid, yellow), (pod, orange)], (1.3, 0.9, 0.8), IMG / "rechts_hinten.png", W=1200, H=850)
    render([(lid, yellow)], (0.2, 0.6, -1.0), IMG / "deckel_innen.png", W=1200, H=850)
    render([(pod, orange)], (-0.5, 0.4, -1.0), IMG / "aufsatz_innen.png", W=1000, H=750)
    render([(plate, blue)], (0, 0, -1), IMG / "boden_unten.png", W=1200, H=850, up=(0, 1, 0), depth=1.2)
