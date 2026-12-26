# Recording clips

The port can write what it shows, for videos. It does not run in real time then: every picture is exactly 1/60 s after the
last one, so slow computers and large pictures give smooth clips too.

```bash
./build/release/vexxed orig/rom.rvz --level data/levels/world2/final/dragonsreach/dragonsreach.atr --play \
  --window 1280,720 --height 2160 --input input.txt --record clip --frames 600
```

- `--record clip` writes the pictures to `clip` and the sound to `clip.wav`. `src/video/screenshot.hpp` describes the format.
  The pictures are not compressed and very large, so give it a named pipe that a video encoder reads.
- A recorded level has its music, also without `--play`.
- `--input` plays input from a text file. Each line says from when until when something is held, and how far:

  ```
  0.5 2.0 forward 1
  1.2 1.5 jump
  ```

  `src/input/input_script.hpp` lists the names. The same file always gives the same clip.
- `--path` flies the camera. Each line is a moment, where the camera is, and where it looks at: `SECONDS X Y Z X Y Z`.
- `--no-bars` hides the dark bars of scenes.
- `--day 26` lets a whole day pass in 26 seconds.

The clips show the game, so they do not belong in this repository.
