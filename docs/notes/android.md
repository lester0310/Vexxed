# Android

Vexxed runs on Android 10 or later on 64-bit ARM. It was tested on a Galaxy S23+ with the GameCube and the Xbox version of the game. [What was not tried yet](#not-tried-yet) is at the end.

The project for Gradle is in `android/`; it runs the same `CMakeLists.txt` as the other systems.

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
../tools/build_ffmpeg.sh android  # once, for the movies of the PlayStation 2 and Xbox
./gradlew :app:assembleRelease
python3 ../tools/check_apk.py app/build/outputs/apk/release/app-release.apk
```

The app is then `android/app/build/outputs/apk/release/app-release.apk`, for Android 10 or later on `arm64-v8a`. `assembleDebug` makes one that a debugger
can be attached to. The game's own code is optimized in both.

`check_apk.py` looks whether everything is inside: `libvexxed.so`, which holds SDL and Aurora too and must fit memory pages of 16 KB, the Java classes and
the licenses. It also makes sure that nothing of the game is. Aurora is the only submodule that the app needs.

CMake copies the Java sources of SDL and Aurora to `android/app/.cxx/java`, so they always fit the native libraries. It copies the license files of the libraries to `.cxx/assets/licenses` in the same way.

The number of the version (`versionCode`) is the number of commits, because Android does not replace an app with one that has a lower number. So a
build needs the whole history of Git, and builds from a branch can have a higher number than a later one from `main`. The version that people see
comes from `VEXXED_VERSION`.

## The key

Android installs an update only if it is signed with the same key as the app that is there. Otherwise the player must uninstall it, and **that deletes the
saved games, the mods and the installed game**. So all public builds must have one key, for ever.

1. Make it once, on your own computer. The script asks for a password and puts the key into `~/.vexxed`, outside the repository:

   ```bash
   tools/make_android_key.sh
   ```

2. Keep a copy of the key and its password in a safe place. Neither can be made again.
3. For the builds on GitHub, add two secrets under *Settings > Secrets and variables > Actions*: `ANDROID_KEYSTORE`, which is what
   `base64 < ~/.vexxed/vexxed-android.p12` prints, and `ANDROID_KEY_PASSWORD`.

To sign on your own computer, set `VEXXED_KEYSTORE` to the path of the key and `VEXXED_KEY_PASSWORD` to its password before `assembleRelease`. Without them, the
app gets the key for tests that the Android tools made on this computer (`~/.android/debug.keystore`). That is good for trying things, but
such an app and a public one cannot replace each other.

The key is not in the repository, although that would be simpler: anyone could then make an update that Android takes for ours.

## Builds on GitHub

The workflow [`android.yml`](../../.github/workflows/android.yml) runs for `main`, for pull requests and by hand. It builds the app, checks it and attaches it to the run;
nothing is released. A pull request never gets the key, so its app has the name `vexxed-android-arm64-test-key.apk` and a new key each time, as all have while there
are no secrets.

## Files

The folder of the player is `/sdcard/Android/data/app.vexxed/files`. Uninstalling the app deletes it, with the saved games.
At the first start, the setup screen asks for a disc image with the picker of the system. It works by touch and with a controller, and takes
the same images as on a computer. The files that the picker gives have no path, only a name such as `content://...`; `files/file_stream.hpp`
reads them. Setup has a window of its own, as on a computer, and the game opens the next one after it.

An installed `game` folder can also be copied there over USB, after the app has run once:

```bash
adb push "$HOME/Library/Application Support/Vexxed/Vexxed/game" /sdcard/Android/data/app.vexxed/files/
```

What the program prints is in the log of the system: `adb logcat -s Vexxed SDL`. It is also in the folder `logs` there, with a report after a crash ([notes](logs.md)).

## Name, icon and kind

- The app is `app.vexxed`. Until the end of 2026 it was `dev.vexxed.app`. For Android these are two apps, so the new one does not find the files of
  the old one. Copy `/sdcard/Android/data/dev.vexxed.app/files` over before you uninstall the old app, which deletes them.
- `tools/make_icons.swift` makes the icons from `assets/icons/vexxed.png`. The launcher cuts its own shape out of `ic_launcher_picture.png`.
- The manifest says that this is a game in all ways that Android knows: `appCategory`, `isGame` and `game_mode_config`.

## What is different

- There is no **Change Disc**: it starts the program again as a new process, which an app cannot do.
- Mods can be imported only from a `.zip` file, not from a folder.
- The game always fills the screen, so the settings have no rows for the window. It begins with low quality, 720 lines and at most 60
  frames a second; the player can choose more.
- Back is the Escape key: it goes back in the menus, and pauses and continues in a level. One swipe is enough in the menus. While the
  buttons for playing are shown it takes two, as the thumbs are near the sides (`SetBackAtOnce`). Android 10 always needs two.
- While one swipe is enough, Android leaves its bars on the screen after a swipe. `VexxedActivity` hides them again after 2 seconds, and
  when the game comes back to the front.
- The menus have no buttons on the screen: they are tapped themselves (see below), and Back is the key of the system. A computer with a
  touchscreen keeps its own buttons, which copy a controller, in menus and in levels (`TouchControls::Style::Classic`); nothing of what
  follows changes the versions for computers.
- In a level the buttons are made for a phone and not copied from a controller:
  - **Attack** is the big one, with **Jump** above **Crouch** at its right. Each shows what it would do now, such as a kick in the air or
    a throw while he carries something, and is faded when a press would do nothing. A faded button still sends its press: the game decides.
  - A move that needs two buttons at once is a **flick**: the thumb comes down on Crouch and slides towards Jump (high jump, long jump)
    or Attack (uppercut). It counts at 45% of the way, measured from where the thumb came down, and not in a band between the two.
  - The **power** of the claws is a button that fills; it lights them when it is full. The bars of the power are not drawn then,
    but the points of his blows and combos are, to the left of the meter of his health. The camera goes behind him with a button of its own, and in water Attack is the button that swims.
  - The **stick** is a shard: it appears where the left thumb comes down and follows it, and the thumb drags its flame. The meter of his
    health is in the upper right corner, so the thumb has the lower left one. A finger on the right half turns the camera.
  - With the cheat "Fly mode" there is a button with **wings** above Jump. A tap starts and ends the flight. Meanwhile Jump rises, Crouch
    sinks and Attack is faster.
  - They appear when the player moves Vexx. While he only watches, as in a scene, only Pause is shown, and a tap anywhere is A, for a
    message that waits. Where the player steers something else with the stick, such as a sundial or the cannon of the airship
    (`LevelLinks::StickSteers`), they stay, and those that its links wait for are bright. Without Vexx, as in a movie, nothing is shown and a tap skips it.
    Some scenes leave him the controller, as the one after the heart of the first level. So the dark bars also mean that he only watches
    (`Scene::WatchesOnPhone`).
  - The game says what each button would do (`Vexx::ButtonHints` and `ButtonHints(scene)`, in `input/touch_hints.hpp`).
    `input/touch_controls` has no graphics and is tested on the computer; `video/touch_overlay` draws. An input script can move fingers
    (`finger`, see `input/input_script.hpp`), so a run without a window shows them.
  - The words "Move" and "Hold" in the box of a lesson get smaller if they would touch the picture after them. "Down" is only for English with a
    controller: its translations say the direction, not "hold down".
  - The frame rate and the table with details are in the letters of the game: next to Pause, and below what Vexx has (`DrawPhoneNumbers`).
    Beside the page with the settings, only the frame rate is shown.
  - A tap beside the page with the settings closes it.
  - The painted pictures of the moves and the film of the shard are made from the game's files, so they are not in the app. They lie in
    `touch-icons` in the folder of the player; without them the buttons show simple signs. To copy them:
    `adb push media/touch-mockups/for-the-app/touch-icons /sdcard/Android/data/app.vexxed/files/`
- The **lessons** and the other texts that name buttons have their own words for fingers, in the five languages of the discs
  (`menu/touch_texts`): what each thumb does, one step on a page. When a lesson comes again because Vexx fell, only its last two pages are
  shown. The box of the training level at the top shows the same pictures as the buttons, with an arrow where the thumb slides. While such a
  move is taught, a finger of light slides from Crouch to Jump or Attack on the buttons themselves. The title says "Tap to start". With a
  controller, everything is as on the disc, and the box shows the button of the chosen layout.
- The menus can be tapped, too. A finger gives the focus to the entry below it, and A follows when it leaves it there; a volume goes to
  where the finger is or was; the pictures of buttons, such as B beside "Back", are buttons; and a screen that only waits for a button takes a tap
  anywhere. This is `menu/menu_taps`, which works with all menus of the disc, because it only uses the places of their widgets. On the
  pages with the settings (`menu/page_taps`), the rows are 50 units high, about 7 mm, and the page scrolls: it follows the finger, runs on when
  the finger lets go, and a touch stops it. A tap on a name chooses the row and shows what it does; a tap on the value or an arrow changes it at
  once, except in rows that bring back or start something, which take a second tap.
- "A Accept" and "B Back" are not shown in the menus and on the pages with the settings: a tap accepts, and the Back of the system goes back.
  `FindNeedlessHints` in `menu/menu_taps` finds them by their picture and place in the lower corners. "Listen" in Reia's diary stays, as no
  entry does the same. The arrows at the sides and above and below stay and can be tapped. While a controller is connected all of them are there (`tapsMenus`).
- The texts of a level show the button that the port uses with the connected controller and its layout (`PictureInText` in `menu/action_buttons`). The
  discs of the Xbox and the PlayStation 2 tell the player to swim with the button that attacks, but here it is always R.
- The frame rate and its details are larger than on a computer, and stay away from the camera and the round corners (`app/frame_overlay.cpp`).
- Back keeps a changed volume (`WithBackThatKeeps`). On the discs it takes the change back, and only A keeps it.
- Where the player chooses a heart, at the door of a world and in the inventory, a tap goes to that heart and shows its riddle. Another tap on it takes it.
- The settings leave out what only a computer has: the window and the keys. The dead zone, vibration and layout of controllers, and when the buttons on the
  screen hide, are there only while a controller is connected.
- The first visit to a level takes longer. The graphics chip needs a small program for each kind of material, which Aurora builds one after the
  other, and leaves out what is not ready. So the first frame of a level asks for all of them behind the picture for loading, which stays until they
  are there (at most 30 seconds). They are kept, so the next visit is quick. Computers do the same, but it is hardly noticed there.
- The game stands still and is silent while something of the system covers it, such as the notifications. In the background, SDL stops
  the whole program at once, so the settings are saved from an event watch (`BackgroundWatch`) and not from the loop of the game.
- The movies of the PlayStation 2 and Xbox need `tools/build_ffmpeg.sh android` before the app is built, see [ffmpeg.md](ffmpeg.md).
  Without it they are left out, and `tools/check_apk.py` says so. The app from GitHub always has them.

## Not tried yet

On the phone, setup from a disc image, the title screen, playing, music, Back, pausing and importing a mod from a `.zip` file were tried, and taps open the menus. These were not:

- The volumes, the settings and the Mods page by touch. All but the Mods page were tried on a computer with simulated fingers.
- The music of Timberdale after its first scene, with the fix for the Xbox version. It was checked on a computer.
- Two thumbs at once, such as running while the camera turns
- A controller, with vibration
- A phone of another maker, a tablet, a television, and Android 10
- An update over an older app with the public key: the saved games must still be there
