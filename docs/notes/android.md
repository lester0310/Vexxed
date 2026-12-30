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
Android cannot install from a disc image yet. Start the app once, then copy the folder `game` of an installed Vexxed there:

```bash
adb push "$HOME/Library/Application Support/Vexxed/Vexxed/game" /sdcard/Android/data/dev.vexxed.app/files/
```

What the program prints is in the log of the system: `adb logcat -s Vexxed SDL`.

## What is different

- There is no **Change Disc**: it starts the program again as a new process, which an app cannot do.
- The movies of the PlayStation 2 and Xbox are left out, as there is no FFmpeg for Android yet.
