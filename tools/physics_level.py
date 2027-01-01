#!/usr/bin/env python3
"""The test level for comparing the port with the original game, in both games.

    python3 tools/physics_level.py orig/rom.rvz build      makes the level: a mod for the port, and a disc folder for Dolphin
    python3 tools/physics_level.py orig/rom.rvz record     records the scenes of tests/physics in the original (Dolphin)
    python3 tools/physics_level.py orig/rom.rvz compare    plays them in the port and compares

The level is written by vexxed-physics-level (src/tools/physics_level_main.cpp), with the objects of tests/physics/objects.txt.
The original gets it as patch0.tre beside its own archive: the level, the list of what to load, and an archive with the files of
the level and of the types that its objects need. Those come from a level of the game, the donor. See docs/notes/compare.md.
"""
import argparse
import pathlib
import struct
import subprocess
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "build/physics"
SCENES = ROOT / "tests/physics"
LEVEL = "data\\levels\\custom\\physics\\physics"
LISTS = "data\\precachelists\\autolists\\"
DONOR = "podling_garden"  # its list and its archive give the types that the objects of the level can have
DOLPHIN_TOOL = "/Applications/Dolphin.app/Contents/Helpers/dolphin-tool"
# A private photo was left in the archive of the disc by mistake (src/files/tree_archive.hpp). It is never read; its bytes are made zero
# in the copy of the archive. It is known by the checksum of its name or of its contents.
PRIVATE_NAMES, PRIVATE_CONTENTS = (0x56531A03, 0x3184686F), 0x5A83176A


def crc(data):
    return zlib.crc32(data) & 0xFFFFFFFF


def name_crc(name):
    """As CleanFileName of the port: lower case, single backslashes."""
    clean = ""
    for letter in name.lower().replace("/", "\\"):
        if letter != "\\" or not clean or clean[-1] != "\\":
            clean += letter
    return crc(clean.rstrip(" ").encode("latin-1"))


def entries(table):
    count = struct.unpack_from(">I", table, 0)[0]
    return [struct.unpack_from(">4I", table, 4 + 16 * index) for index in range(count)]  # offset, length, name, contents


def read_archive(data):
    """The files of an archive that is in memory, by the checksums of their names."""
    return {name: data[offset:offset + length] for offset, length, name, contents in entries(data)
            if name not in PRIVATE_NAMES and contents != PRIVATE_CONTENTS}


def write_archive(files):
    """files: by the checksums of their names."""
    items = sorted(files.items())
    head, body, start = struct.pack(">I", len(items)), b"", 4 + 16 * len(items)
    for name, data in items:
        head += struct.pack(">4I", start + len(body), len(data), name, crc(data))
        body += data
    return head + body


def parts_of(data):
    """The parts of a model file (Iff of the original): name, parent, offset, length; a group has the length -1."""
    count = struct.unpack_from(">I", data, 4)[0]
    return [(data[8 + 24 * index:12 + 24 * index],) + struct.unpack_from(">5i", data, 12 + 24 * index) for index in range(count)]


def branch(data, name):
    """The group with this name under FILE and all below it, as (name, parent in the branch, contents or None)."""
    parts = parts_of(data)
    top = next((index for index, part in enumerate(parts) if part[0] == name and part[1] == 0), None)
    if top is None:
        return None
    place, out = {top: 0}, [(name, -1, None)]
    for index in range(top + 1, len(parts)):
        part = parts[index]
        if part[1] in place:
            place[index] = len(out)
            out.append((part[0], place[part[1]], None if part[5] < 0 else data[part[4]:part[4] + part[5]]))
    return out


def write_model(branches):
    """A model file with these branches under FILE. The original goes from a part to its first child and to the next one beside it."""
    parts = [(b"FILE", -1, None)]
    for one in branches:
        first = len(parts)
        parts += [(name, 0 if parent < 0 else first + parent, contents) for name, parent, contents in one]
    following, child, seen = [-1] * len(parts), [-1] * len(parts), {}
    for index in range(len(parts) - 1, -1, -1):
        following[index] = seen.get(parts[index][1], -1)
        seen[parts[index][1]] = index
        child[index] = seen.get(index, -1)
    align = lambda at: (at + 31) // 32 * 32
    head, body, at = b"SWAP" + struct.pack(">I", len(parts)), b"", align(8 + 24 * len(parts))
    start = at
    for index, (name, parent, contents) in enumerate(parts):
        if contents is None:
            head += name + struct.pack(">5i", parent, following[index], child[index], 0, -1)
        else:
            head += name + struct.pack(">5i", parent, following[index], child[index], at, len(contents))
            body += contents + b"\0" * (align(len(contents)) - len(contents))
            at = align(at + len(contents))
    return head + b"\0" * (start - len(head)) + body


def smallest_model(donor_list, inner):
    """The smallest model of an object that the donor loads: the original only gives a level its collision when the file has a picture too."""
    best = None
    for line in donor_list.decode("latin-1").lower().splitlines():
        if ".mtf" in line and "data\\actors\\" in line:
            name = line[line.index("data\\"):line.index(".mtf") + 4]
            data = inner.get(name_crc(name))
            if data and branch(data, b"MESH") and (best is None or len(data) < len(best[1])):
                best = name, data
    return best


class Disc:
    """The big archive of the extracted disc."""

    def __init__(self, path):
        self.path = path
        with open(path, "rb") as file:
            count = struct.unpack(">I", file.read(4))[0]
            self.table = {name: (offset, length, contents) for offset, length, name, contents in entries(struct.pack(">I", count) + file.read(16 * count))}

    def read(self, name):
        offset, length, contents = self.table.get(name_crc(name), (0, 0, 0))
        if not length or name_crc(name) in PRIVATE_NAMES or contents == PRIVATE_CONTENTS:
            return None
        with open(self.path, "rb") as file:
            file.seek(offset)
            return file.read(length)

    def blank_private(self):
        with open(self.path, "r+b") as file:
            for name, (offset, length, contents) in self.table.items():
                if name in PRIVATE_NAMES or contents == PRIVATE_CONTENTS:
                    file.seek(offset)
                    file.write(b"\0" * length)


def build(options):
    mod, disc = OUT / "mod", OUT / "disc"
    objects = SCENES / "objects.txt"
    subprocess.run([options.build / "vexxed-physics-level", mod] + ([objects] if objects.exists() else []), check=True, stdout=subprocess.DEVNULL)
    if not (disc / "sys/main.dol").exists():
        subprocess.run([DOLPHIN_TOOL, "extract", "-i", options.disc, "-o", disc, "-q"], check=True)
    archive = Disc(disc / "files/supertree0.tre")
    archive.blank_private()
    donor_list, donor_files = archive.read(LISTS + DONOR + ".pcl"), archive.read(LISTS + DONOR + "0.tre")
    if not donor_list or not donor_files:
        sys.exit("ERROR: the disc has no level {}".format(DONOR))
    inner = read_archive(donor_files)
    missing = []
    for line in (objects.read_text(encoding="utf-8").splitlines() if objects.exists() else []):
        if line.strip() and not line.startswith("#") and name_crc(line.split()[0]) not in inner:
            missing.append(line.split()[0])
    if missing:
        sys.exit("ERROR: the level {} does not have these types, so the original cannot load them:\n  {}".format(DONOR, "\n  ".join(sorted(set(missing)))))
    own = {}
    for ending in (".atr", ".ati"):
        own[name_crc(LEVEL + ending)] = (mod / (LEVEL.replace("\\", "/") + ending)).read_bytes()
    picture = smallest_model(donor_list, inner)
    if not picture:
        sys.exit("ERROR: the level {} has no model to borrow a picture from".format(DONOR))
    ground = (mod / (LEVEL.replace("\\", "/") + ".mtf")).read_bytes()
    own[name_crc(LEVEL + ".mtf")] = write_model([branch(picture[1], b"MESH"), branch(ground, b"COLL")])
    inner.update(own)
    name = LEVEL.rsplit("\\", 1)[1]
    files = dict(own)
    files[name_crc(LISTS + name + ".pcl")] = donor_list
    files[name_crc(LISTS + name + "0.tre")] = write_archive(inner)
    (disc / "files/patch0.tre").write_bytes(write_archive(files))
    print("The mod is {}, the disc folder {}; the picture of the ground in the original is {}".format(mod, disc, picture[0]))


def scenes(options):
    return options.scenes or sorted(path.parent for path in SCENES.glob("*/input.txt"))


def record(options):
    return subprocess.run([sys.executable, ROOT / "tools/record_original.py", OUT / "disc/sys/main.dol"] + scenes(options)).returncode


def compare(options):
    return subprocess.run([sys.executable, ROOT / "tools/compare_scene.py", options.disc, "--mod", OUT / "mod", "--build", options.build]
                          + (["--keep"] if options.keep else []) + scenes(options)).returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("disc", type=pathlib.Path)
    parser.add_argument("what", choices=["build", "record", "compare"])
    parser.add_argument("scenes", nargs="*", type=pathlib.Path)
    parser.add_argument("--build", default=ROOT / "build/release", type=pathlib.Path)
    parser.add_argument("--keep", action="store_true", help="leave the port's trace in the scene's folder, as port.tsv")
    options = parser.parse_args()
    return {"build": build, "record": record, "compare": compare}[options.what](options) or 0


if __name__ == "__main__":
    sys.exit(main())
