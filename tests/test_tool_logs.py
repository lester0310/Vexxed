"""Vexxplorer and the level editor write a log as the game does. Run: python3 -m unittest discover -s tests

What the log does is checked by tests/tool_logs_test.cpp. The two programs open a window, so this only checks that each of them starts its log,
before anything else, and is linked with the code for it."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

TOOLS = {
    "vexxplorer": ("src/explorer/main.cpp", "kExplorerLog"),
    "vexxed-editor": ("src/editor/main.cpp", "kEditorLog"),
}


class ToolLogTests(unittest.TestCase):
    def test_each_tool_starts_its_log_first(self):
        for program, (source, kind) in TOOLS.items():
            text = (ROOT / source).read_text(encoding="utf-8")
            body = text[text.index("int main("):]
            first = body.split("\n")[1].strip()
            self.assertRegex(first, rf"^const vexxed::LogFile \w+\(LogFolder\(\), vexxed::{kind}\);$", f"{program}: main() must begin with its log")
            folder = re.search(r"std::filesystem::path LogFolder\(\) \{(.*?)\n\}", text, re.S)
            self.assertIsNotNone(folder, program)
            self.assertIn('SDL_GetPrefPath("Vexxed", "Vexxed")', folder.group(1), f"{program}: the logs belong beside those of the game")
            self.assertIn('"logs"', folder.group(1), program)

    def test_each_tool_is_linked_with_the_log(self):
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        for program in TOOLS:
            line = re.search(rf"^target_link_libraries\({re.escape(program)} PRIVATE ([^)]*)\)", cmake, re.M)
            self.assertIsNotNone(line, program)
            self.assertIn("vexxed_logs", line.group(1).split(), program)

    def test_both_tools_have_a_test(self):
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        for name in ("vexxplorer", "editor"):
            self.assertIn(f"COMMAND tool_logs_test {name})", cmake)


if __name__ == "__main__":
    unittest.main()
