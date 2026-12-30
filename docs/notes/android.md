# Android

In progress on the branch `port/android`. The project for Gradle is in `android/`; it runs the same `CMakeLists.txt` as the other systems.

## What it needs

- JDK 21
- Android SDK: platform 35, build-tools 35.0.0, platform-tools
- NDK 29.0.14206865. The game uses `std::stop_token`, which older ones have only as an experiment.
- CMake 3.25 or later and Ninja
- Rust with `rustup target add aarch64-linux-android`, for the library that reads discs

## Building it

```bash
cd android
export JAVA_HOME=/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home
export ANDROID_HOME=~/Library/Android/sdk
./gradlew :app:assembleDebug
```

The app is then `android/app/build/outputs/apk/debug/app-debug.apk`, for Android 10 or later on `arm64-v8a`.

CMake copies the Java sources of SDL and Aurora to `android/app/.cxx/java`, so they always fit the native libraries.

## Files

The folder of the player is `/sdcard/Android/data/dev.vexxed.app/files`. Uninstalling the app deletes it, with the saved games.
At the first start, the setup screen asks for a disc image with the picker of the system. It works by touch and with a controller, and takes
the same images as on a computer. The files that the picker gives have no path, only a name such as `content://...`; `files/file_stream.hpp`
reads them. Setup has a window of its own, as on a computer, and the game opens the next one after it.

An installed `game` folder can also be copied there over USB, after the app has run once:

```bash
adb push "$HOME/Library/Application Support/Vexxed/Vexxed/game" /sdcard/Android/data/dev.vexxed.app/files/
```

What the program prints is in the log of the system: `adb logcat -s Vexxed SDL`.

## What is different

- There is no **Change Disc**: it starts the program again as a new process, which an app cannot do.
- Mods can be imported only from a `.zip` file, not from a folder.
- The game always fills the screen, so the settings have no rows for the window. It begins with low quality, 720 lines and at most 60
  frames a second; the player can choose more.
- Back is the Escape key: it goes back in the menus, and pauses and continues in a level.
- There are buttons on the screen for fingers. In a level, a stick appears where the left thumb comes down, and a finger on the right half
  turns the camera; the small letters are those of a GameCube controller, which the game talks about. In the menus there are a cross
  and A, B and X, and in the settings also Y, L and R. A controller or a keyboard hides them, and a touch brings them back; the
  setting is under **Controls**. `input/touch_controls` has no graphics and is tested on the computer; `video/touch_overlay` draws them.
  A computer with a touchscreen shows them after the first touch.
- The menus can be tapped, too. A finger gives the focus to the entry below it, and A follows when it leaves it there; a volume goes to
  where the finger is or was; the pictures of buttons, such as B beside "Back", are buttons; and a screen that only waits for a button takes a tap
  anywhere. This is `menu/menu_taps`, which works with all menus of the disc, because it only uses the places of their widgets. On the
  pages with the settings (`menu/page_taps`), a tap chooses a row and a tap on the chosen one changes it. Large rows change at once when
  their value is tapped, but not those that bring back or start something. A finger that goes up or down moves through the rows.
- The game stands still and is silent while something of the system covers it, such as the notifications. In the background, SDL stops
  the whole program at once, so the settings are saved from an event watch (`BackgroundWatch`) and not from the loop of the game.
- The movies of the PlayStation 2 and Xbox are left out, as there is no FFmpeg for Android yet.
