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
