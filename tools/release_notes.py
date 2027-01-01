#!/usr/bin/env python3
"""Prints the text of a release: the part of the changelog about it, or the part that is not released yet.

    python3 tools/release_notes.py 0.1.0-beta
"""
import re
import sys
from pathlib import Path

CHANGELOG = Path(__file__).resolve().parent.parent / "CHANGELOG.md"
PAGES = "https://github.com/lester0310/Vexxed/blob"


def release_notes(changelog: str, version: str) -> str:
    if not re.fullmatch(r"\d+\.\d+\.\d+(-[0-9A-Za-z.]+)?", version):
        raise ValueError(f"Not a version such as 0.1.0 or 0.1.0-beta: {version}")
    parts = re.split(r"^## (.+)\n", changelog, flags=re.MULTILINE)
    sections = {title.strip(): text.strip() for title, text in zip(parts[1::2], parts[2::2])}
    text = sections.get(version) or sections.get("Not released yet")
    if not text:
        raise ValueError(f"The changelog has nothing about {version}")
    # On the page of a release, a link needs its whole address
    return re.sub(r"\]\((?!https?:|#)", f"]({PAGES}/v{version}/", text) + "\n"


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    try:
        sys.stdout.write(release_notes(CHANGELOG.read_text(encoding="utf-8"), sys.argv[1]))
    except ValueError as error:
        sys.exit(f"ERROR: {error}")
