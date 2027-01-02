# The notice of a new version

Vexxed asks GitHub once at each start whether there is a newer version. If there is, the main menu says so in a corner, and `Y` or a tap on it opens
[the page with the releases](https://github.com/lester0310/Vexxed/releases). Nothing is downloaded or installed.

- It can be turned off: *Options > Settings > Help > Look for updates*. Then nobody is asked.
- GitHub sees the internet address of the player, as with every visit of a page, and the name "Vexxed". Nothing else is sent.
- Without a connection nothing happens, and the game never waits for the answer. The log says what came out of it: `Newer version: none`.
- Only the number of the version is taken from the answer. The page that opens is always the same one, written in the code.
- `0.1.1` comes after `0.1.1-beta`, and `0.1.1-beta.2` after `0.1.1-beta`. Betas are only offered to players who have a beta.
- Runs with `--screenshot` or `--input` do not ask. `--new-version 9.9.9` shows the notice without asking, for pictures.

## How it asks

| System | With |
|---|---|
| Windows, macOS, Linux | The program `curl`, which is part of Windows 10 and later and of macOS, and is there on nearly every Linux |
| Android | `HttpURLConnection` of Java. The app needs the permission `INTERNET` for it, which Android does not ask the player about |

## The version of a build

`VEXXED_RELEASE` in `CMakeLists.txt` is the version that a build compares. The workflows set it to the version of the release. By itself it is the number of
the project with `-beta`. After a release, raise the number in `CMakeLists.txt` and the default in `android/app/build.gradle`.

The code is in `src/app/version_check.cpp`, `src/app/platform.cpp` and `src/menu/update_notice.cpp`. Its test is `tests/help_test.cpp`.
