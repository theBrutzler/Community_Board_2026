#!/usr/bin/env python3
"""Schreibt build/manifest.json (docs/SCHNITTSTELLEN.md Abschnitt 5): Name, Ziel, Version, Groesse, SHA-256."""
import hashlib, json, os, sys

VERSION = "0.0.1"   # TODO: aus Git/Versionsdatei ableiten
build = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build")
# (Ziel, Datei ohne Endung, Art, Name). Art "full": komplettes Image fuer den USB-Werks-Bootloader (Boot-Taste),
# "update": nur Firmware (Master ab 0x4000 ueber den USB-Bootloader, 4.7; Slave ab 0x2000 ueber den Master, 4.6).
variants = [
    ("master", "master",    "full",   "Master: USB-Bootloader + Firmware (USB, Boot-Taste)"),
    ("master", "master_app", "update", "Master-Firmware fuer das Update ueber den USB-Bootloader (Web Serial)"),
    ("slave",  "slave",     "full",   "Slave: I2C-Bootloader + Firmware (USB, Boot-Taste)"),
    ("slave",  "slave_app", "update", "Slave-Firmware fuer das Update ueber den Master"),
]
images = []
for target, base, kind, name in variants:
    p = os.path.join(build, base + ".bin")
    if not os.path.exists(p):
        sys.exit("fehlt: " + p)
    data = open(p, "rb").read()
    hexf = base + ".hex"
    images.append({
        "name": name, "target": target, "kind": kind, "version": VERSION,
        "file": base + ".bin", "hex": hexf if os.path.exists(os.path.join(build, hexf)) else None,
        "size": len(data), "sha256": hashlib.sha256(data).hexdigest(),
    })
json.dump({"images": images}, open(os.path.join(build, "manifest.json"), "w"), indent=2)
print("manifest.json: " + ", ".join("%s %d B" % (i["file"], i["size"]) for i in images))
