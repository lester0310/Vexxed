# Creatures: the enemies

How the enemies of the original live, and how the port has them. File names are those of Vexx Decompiled, `src/game`. The
port's code is in `src/creatures`. Numbers in brackets are the modes of the original.

## 1. Which ones

| Creature | In the levels | Port |
|---|---|---|
| Podling, also Fuegore, which uses the same code | 161 | walks, attacks, is hit |
| Flymbee, also Stinger | 116 | the same; it flies |
| Puggle | 115 | the same |
| Hulk | 60 | the same |
| ShadowMinion, ShadowCreep, HobbleTrod, Whisper, GooBeast, BlastBug, Krunk, bosses, ... | about 200 | still only stand there |

`CreatureSettings` reads their numbers from the `.atr` file, and those of a single creature from the `.ati` file of the level.

## 2. What they do

A creature has a mode for a certain time, or until its animation ends: idle (1), patrol (2), alert (3), approach (4), attack (5),
evade (6), flank (7), stunned (8 to 10), taunt (13), retreat (14), return (15), die (16), turn away from an obstacle (18). It has only those
for which its settings give a time and an animation (`Setup`).

- **Sight:** Vexx within 20 units, or 10 if he sneaks, and in front of it: `hva` degrees. Once it is excited it also feels him behind it.
- **Home:** it follows him only a certain distance from where it began (`led`), and does not walk down where the ground is lower than `cccdd`.
- **Walking:** its animation carries it. The port reads the way from the animation, as for Vexx's slashes.
- **Podling:** follows him, goes around him, and jumps at him. Only this jump hurts.
- **Puggle:** runs to him and then charges past him. If it misses, it turns around in an arc.
- **Flymbee:** stays 3.3 above his head, and comes down.
- **Hulk:** becomes faster and faster, and strikes with its fist. This throws Vexx through the air.

## 3. Being hit

An animation of Vexx says when and where he strikes (the event `jatd` in `jinx.atr`): a ball of a certain size, its damage, and how far it pushes
back and up. What is between the blows of the same attack is hit too, and everybody only once by each attack.
Slashes 1 and 2 stun; the third one throws it away (9); uppercut, kick and smash throw it up (10). Without health it dies once it has landed.

If Vexx falls on a creature's head, he bounces off, higher with the jump button held.

## 4. Vexx is hurt

He has a health of 6. After a hit nothing can hurt him for 3 s (`hstime`). He flinches (105, 106), or a Hulk throws him (102 to 104). At 0 he dies,
loses a life and starts again at the beginning of the level. A creature that dies leaves health behind.

## 5. Not certain, or missing

- The **ground blast** hits everything in a ball of 1 along its way down. In the original its effect does this, and that was not found.
  These numbers are a guess.
- What the flags `mf` of an animation mean. Here all of its way counts, but the height only for those that fly.
- Obstacles in the air, for those that fly: they only slide along walls and keep away from the ground.
- Creatures do not push each other. Their faces do not move. Those that died do not come back, except when the level is loaded again.
- Missing: Vexx blinking after a hit. For his health on the screen, lives and hearts see [hud](hud.md).
- Distances and times were not compared with the running original.

## 6. How it was tested

`tests/creatures_test.cpp` uses a made-up floor. All 452 creatures of all levels also lived 25 s for themselves, and 60 s with a Vexx
who stands in front of them and does nothing. 4 Hulks fell out of an unfinished level without a floor. Alone, 2 Podlings walked into water in world 3 and died,
and 2 creatures came down more than 8 units; with Vexx there were 4 Podlings and a Puggle that died, and 3 that came down. All others stayed where they
belong. Whether the original's creatures keep away from water is not known. A step of one creature takes about 0.001 milliseconds.

Two mistakes that this test and the clips showed:

- The body of a Hulk is 0.74 in front of its position, so it looked for cliffs too far back.
- A link of the game pushes a Podling forward during its attack. The port put it at the new place without looking for walls, so two of them went
  into the edge of a pool in Dragonsreach, fell through the ground and died. Now such a push is a part of its next step (`Creature::Carry`), and
  walls stop it. The test of all levels has no links, so it could not show this.
