# Mods (loose-file overlay)

**Vexxed** supports loading loose replacement or new files from mod folders alongside the GameCube disc image, without modifying the disc.

## Folder layout

Place each mod in its own folder under `mods/` next to `settings.txt` and `saves/`:

```
mods/
  01-my-textures/
    mod.txt
    data/
      textures/
        environment/
          ...
  02-custom-effects/
    data/
      particle/
        jinx/
          creature_death/
            blood_ball.eff
```

All paths inside a mod folder should be **lowercase** and mirror the game's `data/` tree. Both `/` and `\` lookups from the game resolve cleanly, and `..` / drive-prefix path traversal is rejected.

## Optional `mod.txt`

```
name My Texture Pack
author Your Name
description Higher-resolution textures
enabled true
```

Set `enabled false` (or `0`, `off`, `no`) to keep a mod installed without loading it.

## Priority & CLI options

- Auto-discovered folders in `mods/` load in alphabetical order; **later folders override earlier ones**, and all mods override the disc.
- `--mod <folder>` (repeatable): load additional mod folder(s) with higher priority than auto-discovered ones.
- `--no-mods`: skip loading any mods for this run (automatic for `--benchmark`).

Both level assets and menu assets share the same mod overlay.

## Replacing models and textures with `.glb` and `.png`

In addition to native disc formats (`.atf`, `.mtf`, `.tgax`), Vexxed can load standard **glTF 2.0 Binary (`.glb`)** replacements for models and **`.png`** replacements for textures. Place the replacement file at the same path under `mods/<pack>/data/...` with the file extension changed:

| Disc file | Mod replacement |
|---|---|
| `data/actors/jinx/jinx_model.atf` | `data/actors/jinx/jinx_model.glb` |
| `data/actors/.../crate.mtf` | `data/actors/.../crate.glb` |
| `data/textures/.../wall.tgax` | `data/textures/.../wall.png` |

### Textures (`.png`)

- Any `.tgax` lookup checks for a matching `.png` in registered mod folders first (highest-priority mod wins), falling back to a modded `.tgax` or the disc `.tgax`.
- PNGs (RGB, RGBA, grayscale, palette, 8-bit or 16-bit) are converted to GameCube `RGBA8` with automatic mipmaps for power-of-two sizes. Dimensions above `1024×1024` are downsampled to fit GX's 10-bit texture size limit.

### Fixed models (`.mtf` → `.glb`)

- Replaces the visual mesh, materials, vertex colors, UVs, and textures embedded in the `.glb` (or referenced as relative `.png` files beside the `.glb`).
- `alphaMode` (`OPAQUE`, `MASK`, `BLEND`), `doubleSided`, and Vexxed `extras.layers` are honored.
- **Collision is preserved:** level and prop collision meshes still load from the original disc `.mtf` so gameplay physics never drift.

### Skinned characters (`.atf` → `.glb`)

- Export any character from **Vexxed Explorer** (`.glb`) to get the exact bone names, rest pose, UVs, textures, and facial expression shape keys (`face_1`, `face_2`, …).
- Edit geometry, weights, shape keys, and textures in Blender (or another 3D editor), then export back to `.glb` and place it at the matching `data/.../<name>.glb` path inside your mod folder.
- **Original skeleton & animations are preserved:** Vexxed matches `.glb` skin joints to the original disc skeleton by bone name (`NameBones` / `bone_<N>` / CRC) or index, aligns mesh coordinates automatically via the skin's `inverseBindMatrices` (so both direct exports and Blender re-exports with baked transforms line up), and keeps all disc animations and expressions working.
- Up to 3 bone weights per vertex are supported (normalized automatically). Facial expression shape keys named `face_<index>` are imported onto the new mesh when present.
- If a `.glb` or `.png` mod file fails to parse, Vexxed logs a warning and falls back to the original disc asset cleanly.
