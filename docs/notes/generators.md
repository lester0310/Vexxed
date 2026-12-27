# Generators and Shriekers

A generator is an object that nobody sees and that makes others while it is on. The rules are in `Generator.cpp` of Vexx Decompiled; the port has them in `src/game/generators.cpp`.

## Where they are

26 objects in 7 levels:

| Level | What it makes | When |
| --- | --- | --- |
| `minaret` (6), `podling_garden` (6), `castle_interior` (1) | Puggles | For a second, after a Shrieker has screamed |
| `risingarena` (5; one makes nothing) | Podlings, Flymbees | The Podlings after a counter of the level reaches 6, the Flymbees from the start |
| `hiddencity` (2) | Flymbees | From the start, only where the camera does not look, two in all |
| `igloo_inside` (3), `igloo_inside_bak` (3) | Snowballs | Always; they shrink after 10 seconds |

## The rules

| Setting | Meaning |
| --- | --- |
| `G_A1` | The file of what it makes |
| `G_P1` | Its chance in percent. 0: always |
| `G_N1`, `G_M1` | So many may live at once, and so many it makes in all. 0: no limit |
| `G_T`, `G_TV` | Seconds from one to the next, and up to so much more or less. Without `G_T` it is 10 |
| `G_X`, `G_Y`, `G_Z` | How wide the place is where they appear. 0: as wide as the generator is large |
| `G_D` | Not while the camera is nearer than this |
| `G_F` | 1: only where the camera does not look. 2: only where it does |

- When something is in the way (too many live, the camera looks), it tries again after 0.2 seconds. The first one also comes 0.2 seconds after it was turned on for the first time.
- The generator then gets the cause `Spawned`: its links show the cloud out of which the creature comes.
- A creature from a generator never comes back after its death. Its place in the count is free as soon as it has disappeared.

## Shriekers

They have no code of their own in the original either: the links of the level do everything. A Shrieker sleeps, wakes up for some seconds, and looks through a **cone of light**
(`vision_cone`). When Vexx touches the cone, it screams, and 1.5 seconds later the generators are on for one second. A blow stuns it.

They did nothing in the port because of two mistakes, which are repaired:

- **`Collided` with a file name** (`S`): the files write `$/Data/Actors/Jinx\Jinx.atr`, and the port compared that with `data\actors\jinx\jinx.atr`. So no link that wants only Vexx ever ran.
  There are 108 of them in 7 levels: also the platforms for the ground blast in the castle and the lighthouse, the manta rays of the lower island, two sharks in the ruins, and 88 floor pieces of `sumo_midboss`.
- **Things without collision could be touched** if they never stop Vexx, such as the cone while the Shrieker sleeps. The event `Turn off collision` counts for them too now.

## Decisions, and what is not there

- What generators make is kept from the start of the level (as for `SpawnActor`), at most 64 of one kind. A new one never takes the place of one that lives.
- `AU_D` says how far away Vexx may be before a generator stands still. For those without it the port takes 50, as for creatures. The value of the original was not found.
- Snowballs fall, keep a fifth of their speed when they hit something, and slide until friction stops them. They do not turn, and Vexx can lift, carry and throw them (`src/game/carried_things.cpp`). In the original one
  more setting (bit 2 of `A_SOFF`) belongs to them, whose meaning is not known.
- Nothing was compared with the running original.
