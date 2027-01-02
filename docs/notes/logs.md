# Logs and crash reports

Vexxed keeps what it prints in a text file, so that a bug report can say more than "it closed". Vexxplorer and the Level Editor do the same. Nothing is
sent anywhere: the player attaches the file.

## Where they are

In `logs`, in [the folder of the player](../../README.md#your-files), beside `saves`:

| File | What |
|---|---|
| `vexxed-20261231-174906.txt` | One start of the game, with its date and time |
| `crash-20261231-174906.txt` | The same, if it ended with a crash. It gets this name at the next start |
| `vexxplorer-20261231-174906.txt` | One start of Vexxplorer |
| `vexxplorer-crash-20261231-174906.txt` | The same, if it ended with a crash. It gets this name at the next start of Vexxplorer |
| `editor-20261231-174906.txt` | One start of the Level Editor |
| `editor-crash-20261231-174906.txt` | The same, if it ended with a crash. It gets this name at the next start of the Level Editor |

The two tools write into the folder of the game, not into their own, so that all logs are in one place. Each program counts only its own files.

The newest 5 of each kind stay. A log ends at 4 MB. Pictures, clips, measurements and runs with `--input`, `--frames` or `--headless` write none, unless
`--saves` is there, as with saved games. Then the logs are in `logs` beside that folder.

The first line names the program, the version, the commit and the system, such as `Vexxplorer 0.1.1-beta, build a87fb66c8e, Darwin 27.3.0 arm64, 2027-01-01 12:00:00`. Each other line begins with the seconds since the start. A log can contain the names of
folders, and so the name that the player has on the computer.

## Saving them for a bug report

*Options > Settings > Help* has two entries for it:

- **Save logs...** puts all logs into one text file, those of the two tools too, the crashes first, and asks where to save it. On Android it is called **Share logs...**: the file goes
  into Downloads, and then the phone asks which app gets it.
- **Open logs folder** shows the single files. Android has no such entry, because other apps cannot look into the folder of an app.

In the joined file, the folder of the player is replaced by `~`, so that the name of the player on the computer is not in it. The single files still have it.
Logs are always written; there is nothing to turn on. The two tools have no such entries: take their files from the folder, or save them from the game.

## The report of a crash

It is at the end of the log, after `=== CRASH ===`: the reason, the place, and the calls that led there, the last one first.

```
Reason: SIGSEGV (memory that is not there)
Memory: 0x0
At:
  vexxed+0x61a0  _ZN6vexxed...
```

The number is the place in the file of the program, the same on each computer. With the program of the same commit, it leads to the line of code:

| System | Command |
|---|---|
| macOS | `atos -o vexxed -offset 0x61a0` |
| Linux | `addr2line -Cfie vexxed 0x61a0` |
| Android | `llvm-addr2line -Cfie libvexxed.so 0x61a0`, with the library from before Gradle strips it |
| Windows | Needs `vexxed.pdb` of the same build, which the packages do not contain |

`c++filt` makes the names readable. For the tools, the program is `vexxplorer` or `vexxed-editor` instead.

- Exceptions that nobody catches print what they say first. Windows only tells that there was one.
- The report uses no memory from the heap, as that may be what is broken. Afterwards the system goes on as without it, so its own report still appears.
- A line without an end that was printed just before the crash can be missing.
- If the system ends the program, or it hangs, there is no report, only the log.
- On Windows the two tools have no console, so what they print goes only into the log.

The code is in `src/app/log_file.cpp`, `src/app/crash_report.cpp` and `src/app/log_export.cpp`. `tests/log_file_test.cpp` starts itself as a program that crashes in four ways.
The tools start their log at the top of `src/explorer/main.cpp` and `src/editor/main.cpp`; `tests/tool_logs_test.cpp` checks the log of each.
