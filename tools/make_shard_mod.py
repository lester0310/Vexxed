#!/usr/bin/env python3
"""Builds the mod "Shard Burst": a new effect for taking a shard. The shard itself stays as it is.

    python3 tools/make_shard_mod.py [folder]     (default: build/shard-burst)

It writes the folder of a mod and a .zip of it, which Mods > Import takes. All pictures and effects are made here; nothing comes from the
game. The formats and the order of the values: src/files/particles.hpp and docs/notes/particles.md.
"""
import math
import struct
import sys
import zipfile
import zlib
from pathlib import Path

TAKEN = "data/particle/pickups/shards/eksapicked.eff"  # the effect of the game that the mod takes the place of
OWN = "burst\\"  # the folder of its own particles in data/particle, and of its pictures in data/textures/particle
NOWHERE = (False, (1.0, 1.0, 1.0), (0.0, 0.0, 0.0), (0.0, 0.0, 0.0))  # an offset that is not used
NONE = (0.0, 0.0, 0.0)


# -- Pictures: white, with the shape in the opacity. The particle gives the colour. -----------------------------------------

def png(size, shade):
    """`shade`: the opacity from 0 to 1 at x and y, which go from -1 to 1, y downwards."""
    rows = b""
    for y in range(size):
        rows += b"\0"
        for x in range(size):
            value = max(0.0, min(1.0, shade((x + 0.5) / size * 2 - 1, (y + 0.5) / size * 2 - 1)))
            rows += bytes([255, 255, 255, round(255 * value)])

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def glow(x, y):
    far = math.hypot(x, y)
    return math.exp(-(far / 0.45) ** 2) * max(0.0, 1 - far)


def star(x, y):
    """Four thin rays around a bright dot."""
    far = math.hypot(x, y)
    return max(0.0, 1 - abs(x * y) * 40) * max(0.0, 1 - far) + max(0.0, 1 - far * 3.5)


def halo(x, y):
    far = math.hypot(x, y)
    return math.exp(-((far - 0.82) / 0.07) ** 2) + 0.25 * math.exp(-((far - 0.7) / 0.2) ** 2)


PICTURES = {"glow": (64, glow), "star": (64, star), "halo": (128, halo)}


# -- Effects -----------------------------------------------------------------------------------------------------------------

def values(*items):
    def text(v):
        if isinstance(v, bool):
            return '"TRUE"' if v else '"FALSE"'
        if isinstance(v, str):
            return f'"{v}"'
        if isinstance(v, (tuple, list)):
            return ", ".join(text(x) for x in v)
        return str(v)
    return "".join(f"\t{text(v)},\r\n" for v in items)


def particle(picture="", colour=(255, 255, 255, 255), size=0.2, lifetime=0.0, random_life=0.0, end=-1.0, velocity=NONE,
             random_velocity=NONE, gravity=0.0, drag=0.0, blend="ADD", order="DRAWORDER_FRONT", fade=(0.0, 0.0)):
    """Without a picture it is invisible, and without a lifetime it stays as long as its effect. `fade`: seconds in and out."""
    flags = (True, False, lifetime > 0, False, False, False, False, False, False, False, not picture, False)
    head = values(False, 0, colour, 1.0, 0.0, 0, 1, lifetime or 1.0, random_life, *flags, 1.0, 0.0, 0.0, 0, "SCREEN",
                  f"{OWN}{picture}.tga" if picture else "num.tga", "LIFE", 0.0, True, False, (size, size, 1.0), NONE, False, False, False,
                  "CENTER", blend, True, velocity, random_velocity, -1.0, NONE, NONE, NONE, NONE, NONE, NONE, -0.017453, False,
                  "", *[""] * 9, "", False, "", [0.0] * 7, NOWHERE, NONE, 0.0, "", fade[1], fade[0], False, gravity, 0.0)
    links = '\t*LINKS = \r\n\t{\r\n\t}\r\n\t*LINKSEND = ""\r\n'
    end_scale = (end, end, 1.0) if end >= 0 else (-1.0, -1.0, 0.0)
    tail = values("", "", "", "ONE", "LINEAR", "NONE", 1.0, 50.0, colour, colour, colour, order, 1.0, 1.0, 0.0, 0.0, drag, 0.0, 0.0,
                  (0, 0), end_scale, 0.0, False, False, False, False, 1, 1, 0.0, True, 0)
    return f"*PARTDEF = \r\n{{\r\n{head}{links}{tail}}}\r\n".encode()


def emitter(emits, total=0, delay=0.0, radius=0.0):
    """`total` 0: it never ends."""
    body = values(total, "SPHERE" if radius else "POINT", False, True, delay, 0.0, 0.0, False, (radius, radius, radius, 0.0), 0.0,
                  NOWHERE, 0.0, 1.0, True, OWN + emits, 0.0, 2500.0 if not total else 10000.0, 0, 0, False)
    return f"*EMITDEF = \r\n{{\r\n{body}}}\r\n".encode()


def effect(*items):
    """Each item: a particle, and the emitter that makes it ("" for one single particle)."""
    body = values(len(items))
    for name, made_by in items:
        body += values(OWN + name, OWN + made_by if made_by else "", NOWHERE)
    return f"*EFFECT = \r\n{{\r\n{body}}}\r\n".encode()


def effects():
    """A warm flash, a ring that opens, sparks that fly out and fall, and a few that rise: in the gold and violet of the shard."""
    particles = {
        "once": particle(lifetime=1.2),
        "flash": particle("glow", (255, 205, 130, 210), 0.45, 0.2, end=1.3, fade=(0.0, 0.16)),
        "ring": particle("halo", (170, 110, 255, 230), 0.35, 0.4, end=1.7, fade=(0.0, 0.3)),
        "spark": particle("star", (255, 190, 90, 255), 0.22, 0.5, 0.2, 0.04, (0.0, 1.1, 0.0), (2.2, 1.8, 2.2), 0.6, 2.5,
                          fade=(0.0, 0.25)),
        "mote": particle("star", (205, 160, 255, 255), 0.14, 0.9, 0.3, 0.02, (0.0, 0.9, 0.0), (0.2, 0.35, 0.2), fade=(0.1, 0.45)),
    }
    files = {f"data/particle/burst/{name}.parx": content for name, content in particles.items()}
    files["data/particle/burst/burst.emi"] = emitter("spark", 18)
    files["data/particle/burst/rise.emi"] = emitter("mote", 10, 0.045, 0.28)
    files[TAKEN] = effect(("once", "burst"), ("flash", ""), ("ring", ""), ("once", "rise"))
    for name, (size, shade) in PICTURES.items():
        files[f"data/textures/particle/burst/{name}001.png"] = png(size, shade)
    return files


def main():
    folder = Path(sys.argv[1] if len(sys.argv) > 1 else "build/shard-burst")
    files = {"mod.txt": b"name Shard Burst\nauthor Vexxed\ndescription A new effect for taking a shard.\n"}
    files.update(effects())
    for name, content in files.items():
        (folder / name).parent.mkdir(parents=True, exist_ok=True)
        (folder / name).write_bytes(content)
    with zipfile.ZipFile(folder.with_suffix(".zip"), "w", zipfile.ZIP_DEFLATED) as archive:
        for name, content in files.items():
            archive.writestr(f"{folder.name}/{name}", content)
    print(f"{folder} and {folder.with_suffix('.zip')}")


if __name__ == "__main__":
    main()
