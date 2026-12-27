"""Checks structural rules from docs/notes/structure.md. Run: python3 -m unittest discover -s tests"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
FUNCTION_LISTS = ROOT / "docs" / "progress" / "functions"

MAX_LINES = 800
# Existing files over MAX_LINES may only shrink. Once one reaches <= MAX_LINES, it should be removed from this list.
OVERSIZED_LIMITS = {
    "src/game/level_links.cpp": 1936,
    "src/player/vexx.cpp": 1613,
    "src/creatures/creature.cpp": 1141,
    "src/particles/particle_world.cpp": 1050,
    "src/files/other_consoles.cpp": 942,
    "src/game/level_effects.cpp": 877,
}

LOWER_LAYERS = {
    "animation",
    "audio",
    "collision",
    "creatures",
    "files",
    "game",
    "game_code",
    "input",
    "installer",
    "menu",
    "movies",
    "particles",
    "player",
    "video",
}

INCLUDE_RE = re.compile(r'^\s*#\s*include\s+"([^"]+)"')
# Matches lowercase snake_case C/C++ source filenames (ignores PascalCase original-game names like LinkCause.cpp).
PORT_FILE_RE = re.compile(r"(?<![A-Za-z0-9_])(?:src/)?(?:[a-z][a-z0-9_]*/)*[a-z][a-z0-9_]*\.[ch]pp\b")


def source_files():
    return sorted(p for p in SRC.rglob("*") if p.is_file() and p.suffix in {".cpp", ".hpp"})


class StructureTests(unittest.TestCase):
    def test_file_line_limits(self):
        violations = []
        for path in source_files():
            rel = path.relative_to(ROOT).as_posix()
            lines = len(path.read_text(encoding="utf-8", errors="replace").splitlines())
            limit = OVERSIZED_LIMITS.get(rel, MAX_LINES)
            if lines > limit:
                violations.append(f"{rel}: {lines} lines (limit {limit})")
        self.assertEqual(violations, [], "Files exceeding line limit:\n" + "\n".join(violations))

    def test_main_is_small(self):
        lines = len((SRC / "main.cpp").read_text(encoding="utf-8", errors="replace").splitlines())
        self.assertLessEqual(lines, 100, f"src/main.cpp has {lines} lines (must stay <= 100)")

    def test_include_layers(self):
        violations = []
        for path in source_files():
            rel = path.relative_to(SRC)
            if len(rel.parts) < 2:
                continue
            top = rel.parts[0]
            for lineno, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                match = INCLUDE_RE.match(line)
                if not match:
                    continue
                target = match.group(1)
                if "/" not in target:
                    continue
                target_top = target.split("/", 1)[0]
                if top == "files" and target_top != "files":
                    violations.append(f"src/{rel.as_posix()}:{lineno}: files/ must not include \"{target}\"")
                elif top in LOWER_LAYERS and target_top in {"app", "scene"}:
                    violations.append(f"src/{rel.as_posix()}:{lineno}: {top}/ must not include \"{target}\"")
                elif top == "scene" and target_top == "app":
                    violations.append(f"src/{rel.as_posix()}:{lineno}: scene/ must not include \"{target}\"")
        self.assertEqual(violations, [], "Layer boundary violations:\n" + "\n".join(violations))

    def test_function_list_file_references(self):
        existing_rel = {p.relative_to(SRC).as_posix() for p in source_files()}
        existing_names = {p.name for p in source_files()}
        missing = []
        stale_main = []
        for tsv in sorted(FUNCTION_LISTS.glob("*.tsv")):
            for lineno, line in enumerate(tsv.read_text(encoding="utf-8").splitlines(), 1):
                if not line or line.startswith("#"):
                    continue
                parts = line.split("\t")
                if len(parts) < 5:
                    continue
                note = parts[4]
                if "main.cpp" in note:
                    stale_main.append(f"{tsv.name}:{lineno}: {note}")
                for ref in PORT_FILE_RE.findall(note):
                    clean = ref[4:] if ref.startswith("src/") else ref
                    if clean not in existing_rel and Path(clean).name not in existing_names:
                        missing.append(f"{tsv.name}:{lineno}: missing {ref}")
        self.assertEqual(missing, [], "Missing source files referenced in docs/progress/functions:\n" + "\n".join(missing))
        self.assertEqual(stale_main, [], "Stale main.cpp references in docs/progress/functions:\n" + "\n".join(stale_main))


if __name__ == "__main__":
    unittest.main()
