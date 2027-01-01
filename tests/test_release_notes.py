"""The text of a release comes from the changelog."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import release_notes  # noqa: E402

CHANGELOG = "# Changelog\n\n## Not released yet\n\n- New ([more](docs/new.md))\n\n## 0.1.0-beta\n\n- First ([site](https://example.org))\n"


class ReleaseNotesTests(unittest.TestCase):
    def test_a_version_has_its_own_part(self):
        self.assertEqual(release_notes.release_notes(CHANGELOG, "0.1.0-beta"), "- First ([site](https://example.org))\n")

    def test_a_new_version_takes_what_is_not_released(self):
        self.assertEqual(release_notes.release_notes(CHANGELOG, "0.2.0"),
                         "- New ([more](https://github.com/lester0310/Vexxed/blob/v0.2.0/docs/new.md))\n")

    def test_wrong_versions_stop_it(self):
        for version in ("v0.1.0", "0.1", "0.1.0 beta", "0.1.0-", ""):
            with self.assertRaises(ValueError):
                release_notes.release_notes(CHANGELOG, version)

    def test_an_empty_changelog_stops_it(self):
        with self.assertRaises(ValueError):
            release_notes.release_notes("# Changelog\n", "0.1.0")


if __name__ == "__main__":
    unittest.main()
