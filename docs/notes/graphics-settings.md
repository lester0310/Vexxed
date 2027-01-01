# Graphics settings

The original has none. The port adds a page to its options menu: **Options → Settings**, its first tab, "Graphics". **Settings** in the pause menu opens the same page over the
game, so each change can be seen at once.

## 1. What can be chosen

| Setting | Values | What it does |
|---|---|---|
| Quality | Original, Low, Medium, High, Ultra | Sets resolution, anti-aliasing, texture filter, shadows and distance together. Medium is usual |
| Fullscreen | Off, On | |
| Window size | Those that fit on the screen | The mouse can change it, too |
| Picture shape | Automatic, 4:3, 3:2, 16:10, 16:9, 21:9, 32:9 | Automatic fills the window: a wide one shows more at both sides. The others keep their shape, with black bars. 4:3 is like the original |
| Resolution | Automatic, 480 to 2160 (4K) | How many lines are drawn, whatever the size of the window. More than the window has makes edges smoother |
| Frame rate limit | Off, 30 to 240 | |
| V-Sync | Off, On | |
| Anti-aliasing | Off, 4x | Needs a new start |
| Texture filter | Off, 8x, 16x | Sharper ground in the distance |
| Shadow quality | 240, 480, 960, 1920 points | Of Vexx's shadow. The original has 240 |
| Detail distance | 70, 140, everything | How far away creatures still move their bodies |
| Field of view | 50 to 90 degrees | Only while the camera follows Vexx; scenes with a width of their own keep it |
| Brightness | 50 to 150 % | |
| Bloom | Off, Low, High | Soft glow around bright areas (claws, hearts, fire, sky). Off by default |
| Motion blur | Off, On | Not a constant blur: only the blur while a shattersphere speaks, and the traces after the last blow against a few enemies |
| Glowing lights | Off, On | Lava, fire, lamps, claws and fireballs light up what is near, see [lights.md](lights.md). Off by default |
| Screen shake | 0 to 100 % | How far the picture shakes, for example after a ground blast or when a boss lands |
| Show frame rate | Off, On, Details | Details is the table of [frame-times.md](frame-times.md) |
| Graphics system | Those of the computer | Only shown if there are several. Needs a new start |
| Defaults | | Everything as at the first start |

An orange value counts after the next start.

While fingers play on a phone, the rows of all pages are as high as a fingertip and scroll with the finger (see [android.md](android.md)).

The choices are in `settings.txt`, next to the folder `saves`: a line for each, with its name and value. What is damaged or unknown is left
out. `--window` and `--height` count for one start only. Benchmarks, pictures and clips without `--saves` do not read the file, so they
always look the same.

## 2. Where it is

- `src/menu/graphics_settings.cpp`: the values, the levels of quality, and the text of the file. `settings.cpp` adds the language and saves it.
- `src/menu/graphics_page.cpp` and `graphics_words.cpp`: the rows, the buttons, and the words in five languages. No graphics, so tests can use it.
- `src/menu/graphics_screen.cpp`: draws the page with fonts, pictures and sounds of the disc.
- `src/menu/graphics_entry.cpp`: puts the entry into the options, and the hint into the pause menu. No picture on the disc says "Settings", so the port
  makes one at run time from letters of the other entries.
- `SettingsKeeper` in `src/app/settings_keeper.cpp`: tells Aurora and the drawing code what has changed.

To add a setting: a member and a line in `ForAll` (`graphics_settings`), a row (`graphics_page`), and its words (`graphics_words`).

## 3. Speed

With the usual settings, a frame costs the same as before. Ultra (3840 x 2160, 4x) runs at about 119 frames a second in Dagger Crag on an Apple M6.

## 4. Not certain, or missing

- Aurora cannot read a picture back with anti-aliasing. So `--screenshot` and `--record` switch it off, and say so.
- Aurora only offers 4x, not 2x or 8x.
- On a Mac there is only Metal, so the row "Graphics system" was never seen or tried. The graphics settings still need testing on Windows and Linux.
- Motion blur, shake and detail distance were not looked at in the moments where they matter.
- **Bloom** is implemented as an optional additive GX TEV post-process pass (`DrawBloom` in `src/video/picture_effects.cpp`), off by default so vanilla visuals and benchmarks stay unchanged. High blurs in five passes and Low in two, with a smaller glow strength.
- **HDR output** is currently blocked upstream in Aurora (`extern/aurora/lib/webgpu/gpu.cpp`): `g_efbFormat` is hardcoded to `wgpu::TextureFormat::RGBA8Unorm` and surface configuration only selects `RGBA8Unorm` or `BGRA8Unorm`. True 10-bit/FP16 HDR requires Aurora to expose an `RGBA16Float` EFB, an HDR swapchain format (scRGB / PQ / Metal extended linear sRGB), and a tonemapping resolve pass.
- There is no ambient occlusion, because the port uses the GameCube GX fixed-function pipeline.
