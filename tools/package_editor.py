#!/usr/bin/env python3
"""Packages Vexxed Level Editor like Vexxplorer, with the game beside it for "Play from here"."""
import sys

from package_explorer import Program, main, write_notices

EDITOR = Program("Vexxed Level Editor", "vexxed-editor", ("vexxed",), write_notices)

if __name__ == "__main__":
    sys.exit(main(EDITOR))
