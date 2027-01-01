# Contributing

Thank you for helping. Vexxed needs three things most: bug reports, tests on other computers and phones, and code.

> [!IMPORTANT]
> Never add game files, or anything extracted from them, to an issue or a pull request. That includes models, textures, sounds, levels and disc images.

## Reporting a problem

[Open an issue](https://github.com/lester0310/Vexxed/issues/new/choose) with the version of Vexxed, your system, your disc, the level and what you did. A short
video or a screenshot helps a lot. After a crash, attach the newest file from the folder [`logs`](docs/notes/logs.md). If you use mods, please try it without them first. The [known differences](docs/PORTING-PROGRESS.md) are on a list.

## Where a change belongs

- **The game's original code**, such as function names, matching and data: [Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled)
- **The port**, such as platforms, graphics, sound, mods and new features: here

## Changing the code

1. [Build it](DEVELOPMENT.md#building), and read [how the code is organised](docs/notes/structure.md).
2. Follow the behaviour of the original, and write it as clean code of the port. Do not copy code from Vexx Decompiled, or from projects with another licence.
3. Give new behaviour a test in `tests/`.
4. Run the checks:

   ```bash
   ctest --test-dir build/release --output-on-failure
   python3 -m unittest discover -s tests
   python3 tools/list_functions.py --check
   python3 tools/generate_dashboard.py --check
   ```

5. Open a pull request that says what changes for the player, and how you tried it.

Looking for something to do? See the [possible features](docs/notes/future-features.md).

Milestones and tasks are in [`docs/progress/tasks.toml`](docs/progress/tasks.toml). After a change there, run `python3 tools/generate_dashboard.py`: it writes
the dashboard, the pictures and the figures in [DEVELOPMENT.md](DEVELOPMENT.md) and on the website. After a change in the [list of functions](docs/FUNCTIONS.md), run
`python3 tools/list_functions.py` first.
