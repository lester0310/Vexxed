#!/usr/bin/env python3
"""Keeps the list of all functions of the original game, and what the port has of each.

  python3 tools/list_functions.py                     count the marks and write the overview in docs/FUNCTIONS.md again
  python3 tools/list_functions.py --check             change nothing; fail if something is out of date or a mark is wrong
  python3 tools/list_functions.py --decomp <folder>   read the functions from a folder of Vexx Decompiled again; the marks stay

The list is in docs/progress/functions, one file for each area. A line starting with # names an original file; the lines after it are its
functions: mark, size in bytes, name, symbol, note. Change marks and notes there by hand, then run this.
"""
import argparse
import bisect
import collections
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LISTS = "docs/progress/functions"
OVERVIEW = "docs/FUNCTIONS.md"
START, END = "<!-- functions:start -->", "<!-- functions:end -->"

OPEN = ["partly", "missing", "unchecked"]                       # still to do
CLOSED = ["ported", "replaced", "unneeded", "generated", "small"]  # accounted for
MARKS = CLOSED + OPEN
NEEDS_NOTE = ["partly", "unneeded"]

# The first pattern that fits the name of the file counts. Whatever fits none goes to "Levels, objects and machines".
AREAS = [
    ("libraries", "Libraries and memory",
     r"sdk_|crt_|libm|libgcc|sn_|x_|allocator_|aux_defrag|container_|safe_ptr|string_|stl_|memory_|bucket_pool|small_block|bit_stream|"
     r"accum_timer|audio_(api|platform|spu)|GC_|E_SMem|BlockPool|MemoryBucket|MemoryUnit|DefraggingM|"
     r"engine_(bucket|safe_ptr|actor_list|audio_cont)|actor_list|game_allocator|VexxAllocator|platform_gc|link_event_destr|"
     r"minigame_(camera_list|container)|yabu_actor_list|resource_|TreeFileManager|tree_file|ps2_|Performance|\w*ResourceManager|ResourceCache|"
     r"PreCache|TimedDebug|Debug|debug_|text_console|HostInfo|PPStat|spatial_partition_trees|engine_quaternion_spline_trees|SampleManager|"
     r"frame_store|BitArray|BitInStream|platform_messages|SimpleTask|System\.|ItemInstancePair|IndexedStringGroup"),
    ("vexx", "Vexx", r"Player|WallClimber|ClimberProbe|player_|Mascot(?!Saved)|FloatingPhysics|BasicPhysics|AngularPhysics|Ground"),
    ("cameras", "Cameras", r"\w*Camera|CameraP|follow_camera|view\.|ScreenShake|LetterBox"),
    ("bosses", "Bosses", r"Yabu|Sumo|Mummy|Rex|Hulk|Deity|VexxDeity"),
    ("creatures", "Creatures",
     r"Creature|BlastBug|Boulder|Flemblossom|Flopper|Flymbee|GooBeast|HobbleTrod|Krunk|Moddax|Podling|Puggle|Shadow(Creep|Minion)|Shark|"
     r"Sliph|Snuffle|TikTok|Whisper|GeneralAi|VexxAI|Interest|Nav|nav_|SpaceProbe|TerrainAvoid|CinemaDarby|RecentVictims|crecent|Trajectory|"
     r"JinxedNav|Tracker"),
    ("small-games", "Small games", r"FallAway|Rings|Referee|JinxedMiniGame|CountdownDisplay"),
    ("links", "Links: what reacts to what",
     r"Link(?!er)|cgame|GameCauses|GameConditionals|GameEvents|Predefined|Calculator|History|Counters|EventCounter|Inventory|TimeEvents"),
    ("collision", "Collision", r"\w*Collision|Intersection|Octree|ActorGrid|actor_grid|SplittingPlanes|sphere\.|TransformBox"),
    ("animation", "Animation and faces", r"Anim|Morph|SimpleAnim|Uncompressed|skeleton_|Skeleton|HotPoints|Schizo"),
    ("particles", "Particles and trails",
     r"\w*Particle|particle_|simple_particle|Emit|PartDef|Swoosh|RenderSwoosh|Spring|spring_|Lightning|lightning_|Effect\.|EffectSys|StarField|"
     r"Attachment|suck_hole"),
    ("sound", "Sound", r"Sound|Audio|AmbientVolume|Microphone|engine_audio|Languages"),
    ("menus", "Menus, display and saving",
     r"Widget|widget_|HUD|hud_|Font|Text|text_|Astani|Dialog|Common|HealthMeter|PowerBar|LoadingScreen|splash|MascotSaved|GameSettings|"
     r"game_language|Input|INPUTQ|input_|game_controllers|GameControllers|ScreenSprite|VexxTextMessage|quad_renderer"),
    ("movies", "Movies", r"thp_|StreamingVideo|VideoActor"),
    ("files", "Reading the game's files", r"CompiledText|PlainText|Parser|Iff"),
    ("drawing", "Drawing",
     r"Draw|\w*Render|render_|Material|material_|Alpha|Mesh|mesh_|DynamicMesh|static_mesh|StaticMesh|Geometry|Light|light_|Accent|Shadow|"
     r"Fog|Sky|Sun|Backdrop|Blending|Portal|portal_|Post|Prism|Radial|Motion|Shimmer|Snapshot|snapshot_|SuckHole|WaterWarp|water_warp|"
     r"WaterMesh|Layer2|SetZ|Visibility|ScreenFlash|ScreenSlash"),
    ("levels", "Levels, objects and machines", r""),
]
# These would fit an earlier area, but belong to another.
EXCEPTIONS = {"ActorDrawInfo.cpp": "levels", "SwooshRender.cpp": "particles", "LoadParticle.cpp": "particles", "GC_ShadowManager.cpp": "drawing",
              "GC_MaterialManager.cpp": "drawing", "GC_Font.cpp": "menus", "GC_MemoryCard.cpp": "menus", "GC_Input.cpp": "menus",
              "CompiledTextPart.cpp": "files", "PlainTextFileParser.cpp": "files", "RenderParticleTable.cpp": "particles",
              "RenderSwooshTable.cpp": "particles", "GeometryResourceManager.cpp": "libraries", "CollisionTestTask.cpp": "collision",
              "InventoryCounters.cpp": "menus", "Counters.cpp": "links", "ActorShadow.cpp": "drawing", "SuckHoleFullscreenEffect.cpp": "drawing",
              "ActorMotion.cpp": "levels", "BoulderDasher.cpp": "creatures", "MiniGameCameraBehavior.cpp": "cameras"}
GENERATED = re.compile(r"^(_GLOBAL_|__sinit|__static_init|__tf|__ti)|x_std|safe_ptr|allocator<|(InlineList|QuickVector|ActorList|RBTree)<")
SMALL = 32  # up to eight instructions: gives or keeps a value, or calls another function

Function = collections.namedtuple("Function", "file symbol size mark note")


def area_of(file):
    if file in EXCEPTIONS:
        return EXCEPTIONS[file]
    return next(key for key, _, pattern in AREAS if re.match(pattern, file))


def readable(symbol):
    """CRegion::ApplyTo for ApplyTo__7CRegionFR6CActorf. What does not fit stays as it is."""
    found = re.match(r"(.+?)__(Q\d)?(\d+)(.+)$", symbol)
    if not found:
        return symbol.split("__F")[0] if "__F" in symbol[1:] else symbol
    name, nested, length, rest = found.groups()
    owner = rest[:int(length)]
    rest = rest[int(length):]
    if nested and (more := re.match(r"(\d+)(.*)", rest)):
        owner += "::" + more[2][:int(more[1])]
    last = re.sub(r"<.*", "", owner).split("::")[-1]
    return owner + "::" + {"__ct": last, "__dt": "~" + last}.get(name, name)


def first_mark(area, symbol, size):
    if GENERATED.search(symbol):
        return "generated"
    if area == "libraries":
        return "replaced"
    if size <= SMALL:
        return "small"
    return "generated" if symbol.startswith("__dt__") else "unchecked"


def read_decomp(folder):
    """[(file, symbol, size)] in the order of the original program"""
    config = Path(folder) / "config/GJXP51"
    units, file = [], None
    for line in (config / "splits.txt").read_text(encoding="utf-8").splitlines():
        if found := re.match(r"(\S.*):\s*$", line):
            file = found[1].split("/")[-1]
        elif found := re.match(r"\s+\.(?:text|init)\s+start:(\w+) end:(\w+)", line):
            units.append((int(found[1], 16), int(found[2], 16), file))
    units.sort()
    starts, functions = [u[0] for u in units], []
    for line in (config / "symbols.txt").read_text(encoding="utf-8").splitlines():
        found = re.match(r"(.+?) = \.(?:text|init):(0x\w+); // type:function(.*)", line)
        if not found:
            continue
        address, size = int(found[2], 16), re.search(r"size:(0x\w+)", found[3])
        unit = units[bisect.bisect(starts, address) - 1]
        if not unit[0] <= address < unit[1]:
            raise ValueError("No file for " + found[1])
        functions.append((address, unit[2], found[1], int(size[1], 16) if size else 0))
    return [f[1:] for f in sorted(functions)]


def read_lists(root):
    """{area: [Function]}"""
    lists = {}
    for key, _, _ in AREAS:
        path, file, lists[key] = root / LISTS / (key + ".tsv"), None, []
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines() if path.is_file() else [], 1):
            if line.startswith("# "):
                file = line[2:]
                continue
            cells = line.split("\t")
            if len(cells) != 5 or cells[0] not in MARKS or not cells[1].isdigit() or file is None:
                raise ValueError(f"{path.name}:{number}: must be a mark ({', '.join(MARKS)}), size, name, symbol and note, with tabs between")
            if cells[0] in NEEDS_NOTE and not cells[4]:
                raise ValueError(f"{path.name}:{number}: \"{cells[0]}\" needs a note")
            lists[key].append(Function(file, cells[3], int(cells[1]), cells[0], cells[4]))
    return lists


def update(root, folder):
    """The functions of the decompilation, with the marks that the lists have now. A function that moved or changed its name keeps its mark
    if only one of that name exists."""
    known, by_symbol = {}, collections.defaultdict(list)
    for functions in read_lists(root).values():
        for f in functions:
            known.setdefault((f.file, f.symbol), []).append(f)
            by_symbol[f.symbol].append(f)
    lists = {key: [] for key, _, _ in AREAS}
    for file, symbol, size in read_decomp(folder):
        area = area_of(file)
        same = known.get((file, symbol))
        old = same.pop(0) if same else by_symbol[symbol][0] if len(by_symbol[symbol]) == 1 else None
        lists[area].append(Function(file, symbol, size, old.mark if old else first_mark(area, symbol, size), old.note if old else ""))
    return lists


def list_text(functions):
    files = collections.OrderedDict()
    for f in functions:
        files.setdefault(f.file, []).append(f)
    lines = []
    for file in sorted(files, key=str.lower):
        lines.append("# " + file)
        lines += ["\t".join([f.mark, str(f.size), readable(f.symbol), f.symbol, f.note]) for f in files[file]]
    return "\n".join(lines) + "\n"


def count(functions):
    """How many functions and bytes have each mark"""
    numbers, sizes = collections.Counter(), collections.Counter()
    for f in functions:
        numbers[f.mark] += 1
        sizes[f.mark] += f.size
    return numbers, sizes


def work(functions):
    """[ported or replaced, partly, missing, unchecked]: the functions that a port needs in some way"""
    numbers, _ = count(functions)
    return [numbers["ported"] + numbers["replaced"], numbers["partly"], numbers["missing"], numbers["unchecked"]]


def summary(lists):
    """For the dashboard: [title, *work, [[file, *work] for each file with something to do]] for each area with code to port"""
    rows = []
    for key, title, _ in AREAS:
        files = collections.defaultdict(list)
        for f in lists[key]:
            files[f.file].append(f)
        todo = [(sum(f.size for f in fs if f.mark in OPEN), file, work(fs)) for file, fs in files.items()]
        if key != "libraries" and any(work(lists[key])):
            rows.append([title, *work(lists[key]), [[file, *w] for size, file, w in sorted(todo, key=lambda t: (-t[0], t[1])) if size]])
    return rows


def overview(lists):
    def cells(functions):
        n, _ = count(functions)
        rest = sum(n[m] for m in ("unneeded", "generated", "small"))
        return " | ".join(str(v) if v else "" for v in (n["ported"], n["replaced"], n["partly"], n["missing"], n["unchecked"], rest))

    heads = "ported | replaced | partly | missing | not checked | other |\n|---|---:|---:|---:|---:|---:|---:|"
    everything = [f for functions in lists.values() for f in functions]
    tracked = [f for key, functions in lists.items() if key != "libraries" for f in functions]
    n, _ = count(tracked)
    out = [f"The [dashboard](dashboard.html) tracks **{sum(work(tracked)):,}** functions outside Libraries and memory. "
           f"**{n['ported']:,}** are ported and **{n['replaced']:,}** are replaced. "
           "The **other** column groups unneeded, compiler-generated and small functions.\n", "| Area | " + heads]
    out += [f"| [{title}](progress/functions/{key}.tsv) | {cells(lists[key])} |" for key, title, _ in AREAS if lists[key]]
    out.append(f"| **All {len(everything):,} functions** | {cells(everything)} |")
    for key, title, _ in AREAS:
        files = collections.defaultdict(list)
        for f in lists[key]:
            files[f.file].append(f)
        todo = {file: fs for file, fs in files.items() if any(f.mark in OPEN for f in fs)}
        if key == "libraries" and not todo:
            continue
        out += ["", f"### {title}", "", f"{len(files) - len(todo)} of {len(files)} files are finished."]
        if todo:
            out += ["", "| File with something to do | " + heads]
            out += [f"| `{file}` | {cells(todo[file])} |" for file in sorted(todo, key=lambda x: (-sum(f.size for f in todo[x] if f.mark in OPEN), x))]
    return "\n".join(out) + "\n"


def with_overview(text, lists):
    start, end = text.index(START) + len(START), text.index(END)
    return text[:start] + "\n" + overview(lists) + text[end:]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--decomp", metavar="FOLDER")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    try:
        lists = update(ROOT, args.decomp) if args.decomp else read_lists(ROOT)
        files = {f"{LISTS}/{key}.tsv": list_text(functions) for key, functions in lists.items()}
        files[OVERVIEW] = with_overview((ROOT / OVERVIEW).read_text(encoding="utf-8"), lists)
    except (ValueError, OSError) as error:
        sys.exit(f"ERROR: {error}")
    old = [p for p, text in files.items() if not (ROOT / p).is_file() or (ROOT / p).read_text(encoding="utf-8") != text]
    if args.check:
        if old:
            sys.exit("Out of date: {}\nRun: python3 tools/list_functions.py".format(", ".join(old)))
        print("The list of functions is up to date.")
        return
    for p in old:
        (ROOT / p).parent.mkdir(parents=True, exist_ok=True)
        (ROOT / p).write_text(files[p], encoding="utf-8")
    numbers, _ = count(f for functions in lists.values() for f in functions)
    print(", ".join(f"{numbers[m]} {m}" for m in MARKS))


if __name__ == "__main__":
    main()
