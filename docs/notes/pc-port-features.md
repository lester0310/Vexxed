# PC Port Feature Comparison

How **Vexxed** compares with common features added by mature GameCube and N64 decompilation/recompilation PC ports (*Ship of Harkinian*, *2Ship2Harkinian*, *Metaforce*, *Zelda64Recomp*, *sm64ex*).

> **Last updated:** 2026-12-27 (branch `port/pc-features`)

## Feature Matrix

| Category | Feature | Common in GC/N64 Ports | Vexxed Status | Notes |
|---|---|---|---|---|
| **Graphics** | Uncapped frame rate & FPS cap | Yes | Done | `Frame rate limit`: Off, 30–240 FPS (`GraphicsSettings::mostFrames`) |
| **Graphics** | Native widescreen / ultrawide | Yes | Done | `Picture shape`: 4:3 or Wide (expands frustum, no stretching) |
| **Graphics** | Internal resolution scaling (to 4K+) | Yes | Done | `Resolution`: Automatic, 480–2160 lines with area downsampling |
| **Graphics** | Anti-aliasing (MSAA) | Yes | Done | `Anti-aliasing`: Off, 4x (Aurora limit; requires restart) |
| **Graphics** | Anisotropic texture filtering | Yes | Done | `Texture filter`: Off, 8x, 16x |
| **Graphics** | Shadow & detail distance scaling | Yes | Done | `Shadow quality` (240–1920), `Detail distance` (70–unlimited) |
| **Graphics** | FOV, brightness, motion blur, shake | Yes | Done | Editable live from Pause → Graphics |
| **Graphics** | FPS / frame-time overlay | Yes | Done | `Show frame rate`: Off, On, Details |
| **Graphics** | **Bloom post-process** | Common | **Done (`port/pc-features`)** | Optional GX TEV additive highlight bloom (Off, Low, High) |
| **Graphics** | True 10-bit / FP16 HDR output | Select ports (RT64/Vulkan) | Blocked by Aurora | Aurora hardcodes `RGBA8Unorm` EFB & `RGBA8Unorm`/`BGRA8Unorm` swapchain; see [graphics-settings.md](graphics-settings.md#4-not-certain-or-missing) |
| **Graphics** | Ambient occlusion / Ray tracing | Select ports | Future | Needs modern deferred/ray pipeline beyond GX fixed-function |
| **Input** | Plug-and-play SDL3 gamepads | Yes | Done | Via Aurora `PAD` (Xbox, PlayStation, Switch Pro, GameCube adapter) |
| **Input** | Controller rumble | Yes | Done | Driven by level rumble events & saved option |
| **Input** | **Multi-slot controller fallback & hotplug** | Yes | **Done (`port/pc-features`)** | Scan ports 0–3 if port 0 is empty |
| **Input** | **Camera sensitivity, invert X/Y, deadzone** | Yes | **Done (`port/pc-features`)** | Persisted in `settings.txt` and editable in-game (Controls tab) |
| **Input** | **Controller layout presets** | Yes | **Done (`port/pc-features`)** | GameCube vs Modern (modernized Jump/Attack/Crouch/Camera layout) |
| **Input** | Full per-button rebinding | Yes | Future | Custom binding screen + saved bindings map |
| **Input** | Gyro / motion aiming | Select ports | Future | Useful for look-around / aiming modes |
| **Mods** | **Loose-file mod overlay (`--mod`, `mods/`)** | Yes | **Done (`port/pc-features`)** | Overrides `.tgax`, `.mtf`, `.eff`, `.atr`, `.txm`, menus without modifying disc |
| **Mods** | **Mods menu** | Yes | **Done** | Imports a `.zip` or a folder; on/off, order, delete ([notes](mods.md)) |
| **Mods** | Direct PNG / DDS HD texture packs | Yes | Future | Replace `.tgax` without repacking |
| **Mods** | Custom levels & collision compiler | Community | Future | Prerequisite for cut-world recreations |
| **Cheats & QoL** | **God Mode (`m_bPlayerIsInvincible`)** | Yes | **Done (`port/pc-features`)** | Leftover dev cheat; ignores damage & falls without altering saves |
| **Cheats & QoL** | **Fly Mode (noclip, mode 27)** | Yes | **Done (`port/pc-features`)** | Leftover dev cheat; works even at full claw power (`L+R` or `N`) |
| **Cheats & QoL** | **Brain-Dead Creatures** | Common | **Done (`port/pc-features`)** | Leftover dev flag (`m_AllCreaturesAreBrainDead`) |
| **Cheats & QoL** | **Infinite Claw Power** | Common | **Done (`port/pc-features`)** | Keeps talon/claw charge full |
| **Cheats & QoL** | **Cutscene model of Vexx in play** | Game-specific | Done | `J` switches between the usual model (2,007 triangles) and that of the movies (4,214), with the same animations and expressions; off at every start |
| **Cheats & QoL** | Level select / warp menu | Yes | Future | Reconstruct removed PS2 debug level select |
| **Cheats & QoL** | Autosave / instant load | Common | Future | Optional autosave on level exit / heart pickup |
| **Cheats & QoL** | Cut-content "Mature Effects" toggle | Game-specific | Future | See `media/CUT-CONTENT-PROPOSAL.md` |
| **Platform** | Native Windows / Linux / macOS | Yes | Partial | Developed on macOS; Linux/Windows builds compile but need runtime testing |
| **Platform** | First-run disc picker | Yes | Done | Takes any Vexx disc: installs the six GJXP51 files, or plays from the image of another disc; skips setup on later launches |
