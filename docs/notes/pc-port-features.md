# PC Port Feature Comparison

How **Vexxed** compares with common features added by mature GameCube and N64 decompilation/recompilation PC ports (*Ship of Harkinian*, *2Ship2Harkinian*, *Metaforce*, *Zelda64Recomp*, *sm64ex*).

> **Last updated:** 2027-01-01

What could come next is in the [list of possible features](future-features.md).

## Feature Matrix

| Category | Feature | Common in GC/N64 Ports | Vexxed Status | Notes |
|---|---|---|---|---|
| **Graphics** | Uncapped frame rate & FPS cap | Yes | Done | `Frame rate limit`: Off, 30–240 FPS (`GraphicsSettings::mostFrames`) |
| **Graphics** | Native widescreen / ultrawide | Yes | Done | `Picture shape` supports Automatic and fixed ratios from 4:3 to 32:9. Wider views show more of the scene. |
| **Graphics** | Internal resolution scaling (to 4K+) | Yes | Done | `Resolution`: Automatic, 480–2160 lines with area downsampling |
| **Graphics** | Anti-aliasing (MSAA) | Yes | Done | `Anti-aliasing`: Off, 4x (Aurora limit; requires restart) |
| **Graphics** | Anisotropic texture filtering | Yes | Done | `Texture filter`: Off, 8x, 16x |
| **Graphics** | Shadow & detail distance scaling | Yes | Done | `Shadow quality` (240–1920), `Detail distance` (70–unlimited) |
| **Graphics** | FOV, brightness, motion blur, shake | Yes | Done | Editable live from Pause → Graphics |
| **Graphics** | FPS / frame-time overlay | Yes | Done | `Show frame rate`: Off, On, Details |
| **Graphics** | **Bloom post-process** | Common | Done | Optional GX TEV additive highlight bloom (Off, Low, High) |
| **Graphics** | **Glowing lights** | Rare | Done | Lava, fire, lamps, claws and fireballs shine on characters, and some on the ground; can be turned off |
| **Graphics** | True 10-bit / FP16 HDR output | Select ports (RT64/Vulkan) | Blocked by Aurora | Aurora hardcodes `RGBA8Unorm` EFB & `RGBA8Unorm`/`BGRA8Unorm` swapchain; see [graphics-settings.md](graphics-settings.md#4-not-certain-or-missing) |
| **Graphics** | Ambient occlusion / Ray tracing | Select ports | Future | Needs modern deferred/ray pipeline beyond GX fixed-function |
| **Input** | Plug-and-play SDL3 gamepads | Yes | Done | Via Aurora `PAD` (Xbox, PlayStation, Switch Pro, GameCube adapter) |
| **Input** | Controller rumble | Yes | Needs hardware test | Level events and the saved vibration option are implemented |
| **Input** | **Multi-slot controller fallback & hotplug** | Yes | Done | Scan ports 0–3 if port 0 is empty |
| **Input** | **Camera sensitivity, invert X/Y, deadzone** | Yes | Done | Persisted in `settings.txt` and editable in-game, for the mouse (Keyboard tab) and the stick (Controller tab, while one is connected) |
| **Input** | **Controller layout presets** | Yes | Done | Consoles vs Modern (modernized Jump/Attack/Crouch/Camera layout) |
| **Input** | Action bindings | Yes | Partial | The Keyboard tab saves keyboard and mouse bindings. Controllers use Consoles or Modern presets. |
| **Input** | Touch controls | Mobile ports | Done | Buttons and a stick on the screen, and [menus that can be tapped](android.md#what-is-different) |
| **Input** | Gyro / motion aiming | Select ports | Future | Useful for look-around / aiming modes |
| **Mods** | **Loose-file mod overlay (`--mod`, `mods/`)** | Yes | Done | Overrides `.tgax`, `.mtf`, `.eff`, `.atr`, `.txm`, menus without modifying disc |
| **Mods** | **Mods menu** | Yes | **Done** | Imports a `.zip` or a folder; on/off, order, delete ([notes](mods.md)) |
| **Mods** | PNG texture replacements | Yes | Done | [PNG mods](mods.md#your-own-textures-png) replace `.tgax` files. DDS is unsupported. |
| **Mods** | **TikTok and Snuffle** | Rare | Partial | They act if a mod or the PS2 prototype places them. Only the prototype has their models and voices ([notes](creatures.md)). |
| **Mods** | **Level editor** | Select ports | Done | `vexxed-editor` changes existing levels and makes new worlds from GLB maps, with *Play from here* ([notes](editor.md)). It has tools for blocks and models of your own, paths, zones, puzzles, waves, races, portals between worlds, and three boss fights. |
| **Mods** | **Custom worlds** | Select ports | Done | *Custom worlds* in the main menu starts new levels from mods. Each has a saved game of its own ([notes](mods.md#custom-worlds)) |
| **Mods** | **Mods with only the changes to a level** | Rare | Done | Several mods can change the same level ([notes](mods.md#changes-to-a-level)) |
| **Mods** | Custom levels & collision compiler | Community | Future | Prerequisite for cut-world recreations |
| **Cheats & QoL** | **God Mode (`m_bPlayerIsInvincible`)** | Yes | Done | Leftover dev cheat; ignores damage & falls without altering saves |
| **Cheats & QoL** | **Fly Mode (noclip, mode 27)** | Yes | Done | Leftover dev cheat; works even at full claw power (`L+R` or `N`) |
| **Cheats & QoL** | **Brain-Dead Creatures** | Common | Done | Leftover dev flag (`m_AllCreaturesAreBrainDead`) |
| **Cheats & QoL** | **Infinite Claw Power** | Common | Done | Keeps talon/claw charge full |
| **Cheats & QoL** | **Cutscene model of Vexx in play** | Game-specific | Done | `J` switches between the usual model (2,007 triangles) and that of the movies (4,214), with the same animations and expressions; off at every start |
| **Cheats & QoL** | Level select / warp menu | Yes | Done | In the Cheats page; the list begins at the current world |
| **Cheats & QoL** | Autosave / instant load | Common | Future | A heart opens the save menu. Instant load and automatic saves on level exit remain open. |
| **Cheats & QoL** | Cut-content "Mature Effects" toggle | Game-specific | Future | No in-game toggle |
| **Platform** | Native Windows / Linux / macOS | Yes | Partial | Gameplay was comparable on Ubuntu 26.10 (AppImage) and macOS (Apple Silicon). Windows passed the automated startup check. Gameplay testing on Windows is pending. |
| **Platform** | Native Android | Some | Partial | An [early version](android.md) runs on one phone. No PlayStation 2 and Xbox movies |
| **Platform** | Logs and crash reports | Yes | Done | In the folder `logs`, beside the saved games ([notes](logs.md)). Not compiled or tried on Windows and Linux yet |
| **Platform** | Help page with the logs | Common | Done | Saves the logs as one file, or shares them on Android |
| **Platform** | Notice of a new version | Common | Done | In the main menu; can be turned off ([notes](updates.md)) |
| **Platform** | First-run disc picker | Yes | Done | Copies the files from a [supported disc](discs.md). Change Disc in Options reopens setup. |
