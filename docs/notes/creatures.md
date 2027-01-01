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
| ShadowMinion | 54 | the same; it guards itself, and strikes or throws |
| Flemblossom1, Flemblossom2 | 19 | the same; they spit |
| ShadowCreep, ShadowWraith | 54 | the same; they leap |
| GooBeast | 13 | the same |
| MiniGooBeast | 0 | the small ones that come out of a Goo Beast; one that Vexx leaves alone for 7 seconds becomes a big one |
| Krunk | 12 | the same |
| Moddax, YabuGuard | 8 of each | the same |
| Whisper, Snicker | 17 and 2 | the same |
| HobbleTrod | 31 | holds him and uses lightning, which can branch |
| BlastBug, Flopper | 13 of each | the same |
| Sliph | 9 | the same; its neck bends so that its head comes down on him |
| Shark | 5 | everything |
| BoulderDasher | 3 | everything |
| TikTok, Snuffle | 0 | everything; their models are only in the preview of the PS2 version, see [below](#tiktok-and-snuffle) |
| Rex | 1 | hunts, swallows and turns his head toward Vexx |
| the boss Sumo | 1 | the whole fight, four rounds |
| the first Sumo, in Timberdale | 1 | the whole fight, three rounds |
| the Mummy | 1 | the whole fight, three hits |
| the boss Yabu, first form, and his shadow wraiths | 1 | the whole fight; then he becomes the monster |
| the monster, his second form | 1 | the whole fight, including head tracking |
| Yabu again, his last form | 1 | the whole fight, and the scene of his death |

`CreatureSettings` reads their numbers from the `.atr` file, and those of a single creature from the `.ati` file of the level.

## 2. What they do

A creature has a mode for a certain time, or until its animation ends: idle (1), patrol (2), alert (3), approach (4), attack (5),
evade (6), flank (7), stunned (8 to 10), taunt (13), retreat (14), return (15), die (16), turn away from an obstacle (18). It has only those
for which its settings give a time and an animation (`Setup`).

- **Sight:** Vexx within 20 units, or 10 if he sneaks, on every side. Only what is too far above or below it, it does not see: `vva` degrees, half up and
  half down (`HowWellPlayerIsSeen`). Nothing in the original reads `hva`, the angle to the sides.
- **Dodging** (`DetectPlayerAttack`): while it is alert, comes for him or goes around him, it jumps back with the chance `cevp` when he strikes nearby. `cevat`
  has a bit for each kind of attack that it dodges.
- **After it has hurt him** it taunts once, or minds its own business for 2 s. It goes around him only after a first attack.
- **Retreat:** away from him, step by step, until its time is over.
- **Way points** (`NavigateToTarget`): with bit 64 of `cf`, it goes from one way point of the level to the next, until it is at the one nearest to its aim.
- **Each other** (`HandleCollisionToActor`): they do not go into each other, and one that is on top of another slides off with a small jump. The original stops
  them where they touch; in the port each one gives way by half. Bosses, Rex, ghosts and those that are rooted do not take part.
- **Flying** (`HandleObstacle`, `HandleTooCloseToGround`): `coad`, `coar` and `coao` say how far, how wide and how high they look ahead for walls, and `cogo` how
  close they may come to the ground. Only Flymbees, Flinks and Stingers fly this way.
- **Home:** it follows him only a certain distance from where it began (`led`), and does not walk down where the ground is lower than `cccdd`.
- **Walking:** its animation carries it. The port reads the way from the animation, as for Vexx's slashes.
- **Podling:** follows him, goes around him, and jumps at him. Only this jump hurts.
- **Puggle:** runs to him and then charges past him. If it misses, it turns around in an arc.
- **Flymbee:** stays 3.3 above his head, and comes down.
- **Hulk:** becomes faster and faster, and strikes with its fist. This throws Vexx through the air.
- **Shadow Minion:** its links give it one of five weapons (two swords, a torch, a mace, a throwing star) and one of three shields. It strikes from
  2 to 2.5 away; one with a star keeps 7 away. After each attack, and when Vexx attacks close to it, it hides behind its shield for a second, and
  nothing hurts it then. After it has hit him, it laughs, and waits until he can be hurt again. Both the events of its animation and the
  weapon itself hurt.
- **Flemblossom 1:** a plant that spits high into the air, so that the ball comes down where he stands, up to 12 away and 5 above it. **2** spits straight
  ahead, 15 units a second, and only turns so far as its setting `cfb2yaw` says.
- **Shadow Creep:** comes only while Vexx turns his back to it (60 degrees to each side), and leaps at him from 5 away. The leap always takes 0.65 s. If he looks, it becomes
  slower and sinks into the ground; closer than 5 it hides completely, and nobody can hit it. It comes up again when he is 6 away. **Shadow Wraith:** the
  same leap, but it never hides.
- **Krunk:** scrapes the ground, runs at Vexx and 3.5 past him, and turns around at once if he is still in front of it; else it skids. Only its front hurts.
- **Moddax:** stands before him and bites. Not only its body hurts then, but also its jaw, a ball that moves with a bone (`cols` of its type with a `bone`).
- **Whisper** and **Snicker** (`creature_ghosts.cpp`): ghosts. For some seconds nobody sees them and nothing hits them. Then one appears 7 in front of Vexx, where the camera looks
  (or 45 degrees beside it, if something is in the way), scares him, and flies through him. It hurts only while it attacks or while more than 40 % of it is seen, and only then he can
  hit it. The Snicker first swoops, then follows him, and leaps when he is less than 2 away. The creature says a name ("Appear", "Vanish", "VanishFast", "VanishStunned"), and the
  links of its type change how much is seen of it in some time (channel 17). *Changed:* the camera of the original also looks down; then the floor would nearly always be in the
  way in the port, so it uses only the direction.
- **HobbleTrod** (`creature_holders.cpp`): it does not hurt him. It comes to less than 4 from him and holds him with lightning (`Lightning`, and `ParticleWorld::DrawAlong`), and
  then stays 3 to 5 away. It lets go when he is more than 10 away, in water, or, after a second, when something is between them, and it may take him again at once. The other half is
  `Play::Hold`: his time runs at 30 % (`fInhibitedTimeScale`). Each time he pushes the stick to the other side counts 1, half a second without that takes 1 away; from 3 on he
  struggles, and with more than 10 he is free, throws the creature back, and it leaves him alone for 3 s. *Changed:* his camera is also slower while he is held,
  except when the player turns it. `Play::HeldPart` is there for the bar that the original shows.
- **Flopper** (`creature_diggers.cpp`): in the ground, where nobody sees or hits it; an effect of its links makes the hill. From 3 away it dives at him out of the ground
  (0.75 s, at its `smjd`), and right under him it comes up and throws him into the air. Then it looks around for a second: now he can hit it.
- **Sliph** (`creature_diggers.cpp`): a worm in a hole. It hides for 4 to 10 s and then looks out for a moment. If it sees him, it comes out and bites: it has seven animations, one for
  each distance up to 7.25. If its head (a ball at a bone, `CreatureSettings::parts`) comes closer than 2 to him, he hangs in its mouth (`Play::HangAt`, hot point `Mouth`), and 0.6 s later it
  throws him away, which hurts. Afterwards, and when he hits it, it goes back into the hole. *Missing:* the original bends its neck to the place where he was.
- **Gestures** (`CCreatureAnimationOverlays`): 19 animations of nothing, which only move the creature. Most only turn, and the original does not use the turn; so they only say how long a
  creature goes around Vexx or away from him before it approaches again: 1 second for a Flymbee and mostly for a Hulk, 1/3 for a Podling. The three for an approaching Flymbee do more: it rises and
  sinks by up to 1.5 m on its way.
- **Heads that turn** (`Creature::HeadAim`, `TurnHead` in `creature_looks.cpp`): the head of a Goo Beast (big or small) and of Rex looks at Vexx, up to 50 degrees up or down and 60 aside, and that of a
  Shark to where it swims, up to 10 and 35. That of the monster Yabu looks at Vexx, up to 20 and 60. Each step it goes a tenth of the way. Rex does it only while he patrols, growls or runs.
- **Shark** (`creature_swimmers.cpp`): it swims around its place, up and down too, and points its nose where it goes. It minds him only when he is in the water, and comes at 10 a second.
  After a bite it swims on for 3 s, and leaves him alone for 4 s. It never leaves the water: that rule is the port's own.
- **Blast Bug** (`creature_bugs.cpp`, `Creatures::PairBugs`): two that are less than 7 apart are joined by lightning until they are 9 apart or one is stunned. They run to him, and beside
  each other they run apart. If he touches the lightning (less than 5 from its middle), he can do nothing for 1.5 s (`Play::Shock`), and then it hurts him. Alone, only its front hurts, and
  he must hit it from behind, or from above with the ground blast. *Inferred:* how they run apart; the original has two more animations for that.
- **Rex** (`creature_dog.cpp`): the dog in the castle. Nothing hurts him. The level tells him where Vexx is, with `Hey` events of its regions: `Floor` (he came to the floor, or has left it),
  `Approach: Entered` and `Exited` (he is on a table where Rex can see him), `Jump: Entered` and `Exited` (at its edge), `start_patrol` and `intro_cinema` (wake up). He finds his way with the
  way points of the level (`NAVDATA` in the `.ati` file, `src/files/way_points.hpp`). If nobody is there, he walks from point to point by chance. If Vexx is on a table, he goes
  below it, barks every 3 to 5 s, and jumps every 2 to 3 s. If he is on the floor, Rex growls once and runs to him. Nearer than 10 he bites, and whoever is within 7.56 of his mouth loses a life at once.
  A blow on the head stuns him, and so does Vexx when he falls on him, once in each hunt. Two seconds after Vexx has left the floor, Rex forgets him. He also moves while Vexx is far away.
  *Changed:* on his way to a table he looks where he goes; the original also turns a little to Vexx.
- **Sumo** (`creature_sumo.cpp`): the boss of the ring in world 4 (`Bosses: Sumo2`; `Sumo1` in `ac1` is the next one). Nothing hurts him: Vexx must let him run out of his ring. The level
  begins each round with `Hey` "RoundStarted". He comes closer, and nearer than 4 he throws Vexx back with his belly. Every 7 s or so he calls him. Every 18 to 22 s he taunts,
  takes aim and dashes: 40 units a second in the first round, then 25, 25 and 28. Every 5 to 15 s he lets 3 to 5 rocks come out of the ground and throws them, each for 2 damage. In each round he walks and turns
  a little differently (`ims`, `sak1` to `sak3`, `its`, `tsak1` to `tsak3`). Near the edge he notices when Vexx is behind him. A blow from behind (more than 120 degrees) pushes him; one from the front does nothing.
  Outside the ring he fights for his balance for 2 s. A blow from behind then ends the round; else he comes back. After rounds 1 to 3 (`edgegrab`) the links let the outer ring of stone
  fall away (its radius goes from 22.1 to 17, 11.7 and 6.6) and put him back with `Reset` (`Creature::kResetMessage`). The fourth time (`knockout3`) he flies away, the end of this animation removes him, and the heart
  appears in the middle. *Changed:* he is so heavy that Vexx is moved out of his body at once (`Kind::Shoved`), and what he carries is not solid for himself. "knocked_forward" is shown as a flinch. While Vexx is not on the ring he walks around; the places are always on the ring that is left (*inferred*:
  the original takes them around his start, and with the smallest ring he stood at the edge for ever here).
- **The first Sumo** (`creature_first_sumo.cpp`, `Bosses: Sumo1`): the same rules, but instead of throwing rocks he pulls Vexx to himself
  (after 1.5 s, stronger and stronger, at most 3 s; Vexx can run against it), picks him up, strikes him for 2.5 s and throws him over his back out of the ring.
  During the pull and for half a second after a tackle of any Sumo, the buttons do nothing, but the stick still works (`StoppedButtons`).
  Since the first blow Vexx can free himself by turning the stick, as from a HobbleTrod. During a round nothing hurts Vexx: only who leaves
  the ring counts. Three lost rounds kill him, three won ones bring the heart down. The level's links show the rounds, the board and the
  fades; the values 53 to 55 of `Game.hst` count. If Vexx dies, the fight begins at the first round.
  The maintainer won all three rounds without assistance. In `sumo.atr`, `ctpd` defaults to zero, so the tackle knocks Vexx back without taking health or triggering the red damage flash.
- **The Mummy** (`creature_mummy.cpp`): when Vexx is in the arena, it rolls up. The ball is a second actor in the original; here one creature has
  both forms, and `ShowBall` in `creature_behavior.cpp` shows the ball (`MummyBall.atr`) in its place. It hunts him for 8 to 14 s, faster after each hit, rolls
  past him when he is near, and at the edge of the arena it bounces three times after him; a green mark shows where it lands. If it has hit him,
  it begins again; else it rests for 2 s, and only then each second blow hurts it. Then it jumps and falls on him: who stands on the ground is
  hurt. The ball turns by 15 degrees in each step; whether the original does that 60 or 30 times a second is not known.
- **Yabu, first form** (`creature_yabu.cpp`, `Bosses: NormalYabu1`): he floats at one of six places (the objects `ReappearPoint1` to 6) and never walks. Nothing hurts him. The scene of the level gives him
  his first orders (before it, `MakePlayerRunAI` lets Vexx run to the middle by himself) with `Change mode`; a creature hears this as a message (`Creature::kModeMessage`). He makes ten wraiths, five on each side, and points at Vexx, which sends them. While he watches them he claps once after each hit. When fewer
  than 40 % of them live, he makes ten more, twice in the first round. When all are beaten he screams, disappears, and appears at the point farthest from Vexx or beside it. Then he throws fire four times, two throws each,
  from another place each time. After that he makes wraiths three times, and also throws every 4 to 8 s while he watches. After the second scream he is beaten. Who comes closer than 10 is held as
  by a HobbleTrod for 1.25 s, and Yabu disappears. At the end he appears at point 4, makes twenty wraiths around the middle (`SummonShadowLegion`) and takes them into himself while the scene of the
  level runs. Then he is removed, and `MONSTERYABU` stands there 2.75 higher (`ShowMonster` in `creature_behavior.cpp`).
  Both later forms are hidden until then.
- **The monster** (`creature_monster.cpp`, `Bosses: MonsterYabu`): it stands still until the scene orders `Arise`. Then it walks to Vexx for 5 to 9 s, and nearer than 5 for 2.5 s around him. It stabs with a leg
  (nearer than 10, every 8 to 12 s), slaps with both hands (between 2.5 and 6 away, every 5 to 15 s) and spits fire (farther than 12 away; if he is nearer it leaps away first). Both the stab and the slap hurt only
  who stands on the ground: he must jump. If he is behind it, it turns around or leaps to the other side, and if he runs before it, it may leap over him. The fire reaches the place where he will be in 0.22 s
  (`LaunchFireball`, `SpitFire` in `creature_behavior.cpp`). Only one way hurts it. After a slap that has missed (`slapmiss`), a blow on its head stuns it. Then an uppercut or a kick on the medallion at its back throws it over (`hitinass`),
  and there the ground blast on the medallion takes 1 of its 5 health. When it stands again, it leaps out of sight and comes down on him 0.55 s later (within 6.5). The less health it has, the faster it is and the shorter it is
  helpless (`kWaves`): on its back from 6 s down to 0.75 s. With 2 health or 1 it can spit five times in a row. With the last one it only spits until it has leaped away for that. The rule for the medallion is in the port's class; in the original
  the links of the medallion say it (`JHit` with the attacks 72 and 128), and the port ignores those two messages. The medallion is an object that the monster's links make and fix
  (`SpawnActor`, `MachConn`) to his hot point `Medallion`, below the abdomen; it turns with that bone (`CreatureThings`). *Inferred:* the size of the medallion (radius 1), and how it walks around him.
- **Yabu, last form** (`creature_last_yabu.cpp`, `Bosses: NormalYabu2`, the object `DarkYabu2`): the scene after the monster calls him with the names `Whatever` and `Whatever2`. No link shows him, so `FindShownLater`
  loads him by his code. He appears at `PillarPoint2`, misses his amulet, makes ten wraiths, for whom one slash is enough now, and lifts his pillar (`RaisePillar`: the object `pillar2` hears its own name, and its links do the rest). When the wraiths are beaten he
  screams and throws a big ball of fire (it leaves his hand after 1.37 s, speed 37.5). It follows Vexx, flies straight on when it is nearer than 5, and bursts more than 30 from the middle. It takes 1 health. A kick or a ground blast only bursts it.
  Any other blow sends it away; if Vexx looks at the pillar (within 45°) and the ball is on that side of him, it flies to the pillar. Then the pillar hears `Died`: its links let its part of the ground fall, and 6 s later
  order him to disappear. He comes back on another of the six pillars. The pillars carry him up, he fires from the top, and he falls when his pillar falls. The ball passes through his own pillar on its way down (*inferred*). While one rises, whoever is within 8 of it is pushed away. When no pillar is left he stands at one of the points of the first form, holds who
  comes nearer than 10, and the ball must hit him: then he says `YabuKilled` and dies, and the links show the last scenes.
  *Inferred:* the sizes of the ball where it hits Vexx (1.42) and walls (0.6).
- **His wraiths** (`Bosses: YabuShadowWraith`): they walk around within 18 of the middle and ignore Vexx for 4 to 6 s after they were sent or have leaped. Then they come and leap at him as a Shadow Wraith does. A blow does not stop
  them. At the edge of the citadel they turn around, and if they would leap over it, they run past him instead (`flank`). They are spare objects of the level (`CountSpares`), 14 and 20 for the end.
- **His fire** (`LevelLinks::DropOnVexx`): it appears 10 high within 4.5 of Vexx, waits 0.1 to 0.65 s and falls at 40 units a second. A sign on the ground shows where. It hurts, and so do the flames that
  stay there for 6 s, but only when he comes into them (`ad_ed`).
- **Boulder Dasher:** rolls to him. At a distance of 5 it jumps 3 high to the place where he is, and the shock wave of its landing hurts him within 4.5, if he stands on the ground: he must
  jump. Then it lies on its back for 4 s, and only then the ground blast (`Pound`) hurts it. Any other blow only wakes it up.
- **Goo Beast:** crawls after him until it touches him, and then leaves him alone for some seconds. When Vexx kills one, two drops fly out, and a small one comes where each lands. It only walks
  around, and dies when Vexx touches it. After 7 seconds a big one takes its place. Of the two, one counts as extra; when there are more than 4 extra ones, only one drop comes out. A small one
  that dies makes room again. None of them comes back after its death (`Creatures::Split`). Differences: a big one that grew after that limit was reached never comes back here (in the
  original it can), and a small one looks away from its mother.
- **Yabu Guard:** guards itself with its axe, as the Shadow Minion does with its shield, and has two ways to strike. After the slow one (`csp` percent) the axe stays in the ground
  for a moment. Its `hstime` of 2 s changes nothing: `CCreature::Setup` gives no creature a time of safety.

`creature_kinds.cpp` `creature_brutes.cpp`, `creature_ghosts.cpp`, `creature_holders.cpp`, `creature_diggers.cpp`, `creature_bugs.cpp`, `creature_swimmers.cpp`, `creature_dog.cpp`, `creature_sumo.cpp`, `creature_yabu.cpp`, `creature_monster.cpp` and `creature_last_yabu.cpp` have the rules of all kinds after the first four. `video/creature_things.cpp` shows what creatures hold, throw and spit: the links make it
(`SpawnActor`) and throw it (`Vel.`), `MachConn` fixes it to the hand. `FlyingThings` lets it fly.

### TikTok and Snuffle

The program of the GameCube has their rules (`TikTok.cpp`, `Snuffle.cpp`), but its disc has no files for them. Those are on the disc
"Vexx for Preview Only" of the PS2 version. The port has the rules (`creature_prototypes.cpp`); a mod can bring the files for private use.

- **TikTok** stands or walks until it sees Vexx, or until he strikes it. Then it lights itself (`Ignite`, 19) and runs at him for `catt` seconds, always
  to where it looks, so that it runs in curves. If it touches him, it hurts him and throws him back. Afterwards it rests (`Recover`) for `crct` seconds.
  Only then do blows hurt it; at other times they do nothing but light it. It does not matter that he leaves its home while it runs.
  - `EnterApproachOrNextBestMode` of the original calls itself without an end, except in mode 18. The port lights it there, too.
- **Snuffle** stands still and by chance draws him to its snout (`Suck`, 19) or blows him away (`Blow`, 20) for `sbtm` seconds. That works up to `sbrd` units away and
  within `sbdg` degrees, half to each side. The force is `sbfr` / 100 units in each step, times `sbcs` percent at the snout, and `sbes` percent at the end; it
  grows over the first 60% of the time. It turns to him meanwhile, but slowly. Touching it then hurts him. One blow kills it, the evil one three.
  - The original counts the radius and the time of the first Snuffle for all others. The port takes those of each one.

### Day and night

Most kinds have a second type for the night, with other colours and more health, such as `EvilShadowMinion.atr`. Between 21:30 and 3:30 a link of the type (`GoNight`, and
`GoDay` back again, a few seconds after the start and then every 20 s) makes the creature small, starts a violet cloud, and `jcrespawn.` puts one of the other
type where this one began. The flags of this event (`F`): 1 at its first place, 2 only when nobody looks, 4 only if it is another type.
The port does this for all kinds that it knows. Without `R` the event lets a dead creature come back where it began: after `cmrt` seconds (mostly 180), as soon as the camera is at least 30 away and does not see the place
(`BringBackCreatures` in `creature_looks.cpp`). `creic` says how often; -1 is always, and 0 never. *Changed:* what counts as seen is a little wider than the picture.

**Forward speed** (`fspeed`, and `cmsi` while excited) is added to what the animation moves. A Podling and a Boulder Dasher get it only with the flag
64 of `cf`, which also lets them find ways (`MovesOnlyWhenSet`). The night Fuegores are Podlings with a speed of 7 and without the flag.

## 3. Being hit

An animation of Vexx says when and where he strikes (the event `jatd` in `jinx.atr`): a ball of a certain size, its damage, and how far it pushes
back and up. What is between the blows of the same attack is hit too, and everybody only once by each attack.
Slashes 1 and 2 stun; the third one throws it away (9); uppercut, kick and smash throw it up (10). Without health it dies once it has landed.

A stunned creature forgets him (`CommonStunSetup` resets its targets), and while it stands stunned it looks for nobody
(`IgnoreThisTarget`, mode 8). One with a mode to recover in goes there. The others, like the Puggle, stand idle for a frame, notice him
again and go through their alert (the Puggle: 0.5 s stunned, then about 1.2 s) before they attack. This is the time for the pause in the
combo of two slashes, the blow on the ground and the uppercut. Thrown through the air or held on his claws, it finds him again at once.

If Vexx falls on a creature's head, he bounces off, higher with the jump button held.

## 4. Vexx is hurt

He has a health of 6. After a hit nothing can hurt him for 3 s (`hstime`); after fire and lava only for 0.5 s (`OnFireSetup`). He flinches (105, 106), or a Hulk throws him (102 to 104). At 0 he dies,
loses a life and starts again at the beginning of the level. A creature that dies leaves health behind.

How far a creature throws him: `cpbb` times 5 away from it, and `cpbu` times 8 up (`kPlayerBounceBack`, `kPlayerBounceUp` in `Creature.cpp`).
As stone nothing throws him, and what he touches dies, except the bosses.

## What the port leaves out to save time

A creature that the last picture did not show is not posed, and its vertices and face are not moved. Its sounds and events
go on. "Shown" means by the camera that drew the picture, also that of a scene. With a rift or a painting on the screen,
all creatures are posed, because they show a second view.

## 5. Not certain, or missing

- The flags `mf` of a mode say what becomes of the way of its animation, for each axis (`CActor::SetAnimation`): 1, 2 and 4 carry the object along
  x, y and z, and what is not carried is shown in the pose. 16, 32 and 64 leave the axis out. Without `mf` it is 4. The port follows this for the
  objects of scenes (`TakePose`). For creatures all of the way still counts, but the height only for those that fly.
- Obstacles in the air, for those that fly: they only slide along walls and keep away from the ground.
- Creatures do not push each other. Their faces do not move: the game gives them nothing to
  move with (see [facial expressions](facial-expressions.md)). Only a Blast Bug's lightning joins two of them.
- For his health on the screen, lives and hearts see [hud](hud.md).
- Yabu: missing are the legs of a spider that grow out of him at the end.
  *Inferred:* the wraiths of the end are gone one second after their leap; the original waits until they are transparent.
- The monster turns its head toward Vexx. Check the landing shadow (`YabuShadow`) against the original.
- After Yabu's death the level goes to `frontend\EndgameCinema`: the last film and the credits, see [movies.md](movies.md).
- After the last fall of the Sumo the links take the controller away and never give it back. The port gives it back when their scene ends, after 5 s (`vexxFreeIn` in `creature_behavior.cpp`).
  **Inferred:** what does it in the original was not found.
- The heart that the Sumo leaves leads back to the hub. His level's other way out, to `Lower_Island`, was not tried.
- The fourth round of the Sumo, the monster and the last form were seen in the level only with a test program that gave Vexx health back; the last two also after skipping the forms before them.
- Lightning can branch when the event sets `sb`. See `src/video/creature_things.cpp` and `src/particles/lightning.cpp`.
- The throwing star of a Shadow Minion was tested only with made-up numbers.
- Nothing was compared with the running original: all kinds follow the decompiled code and the numbers in the files.

## 6. How it was tested

`tests/creatures_test.cpp` uses a made-up floor. All 452 creatures of all levels also lived 25 s for themselves, and 60 s with a Vexx
who stands in front of them and does nothing. 4 Hulks fell out of an unfinished level without a floor. Alone, 2 Podlings walked into water in world 3 and died,
and 2 creatures came down more than 8 units; with Vexx there were 4 Podlings and a Puggle that died, and 3 that came down. All others stayed where they
belong. Whether the original's creatures keep away from water is not known. A step of one creature takes about 0.001 milliseconds.

The other kinds had the same test, one after the other (`tests/creature_kinds_test.cpp` has a small test for each). None died alone. A few stand in unfinished levels without a floor
(`igloo_inside_bak`), and those fell. The test has no links, so it cannot show those attacks where an animation strikes: they were looked at in the levels.

Two mistakes that this test and the clips showed:

- The body of a Hulk is 0.74 in front of its position, so it looked for cliffs too far back.
- A link of the game pushes a Podling forward during its attack. The port put it at the new place without looking for walls, so two of them went
  into the edge of a pool in Dragonsreach, fell through the ground and died. Now such a push is a part of its next step (`Creature::Carry`), and
  walls stop it. The test of all levels has no links, so it could not show this.

## Flashes after a hit

`src/game/hit_flash.hpp` says when, and `src/video/hit_looks.cpp` gives all parts of a character one other material for that picture: red for Vexx, white for a creature.
The models `actors\creatures\hit-flash\vexx-material1.atf` to `3` and `ctr-material1.atf` to `3` have them, for materials with one, two and three layers.

- Vexx (`CPlayerObject::Render`): while nothing can hurt him, two pictures red, then 1 to 15 pictures as usual: fewer at first, more at the end.
- Creatures (`CCreature::Render`): every second picture for 0.2 seconds, when they lose health.
- The original counts pictures. The port takes 60 in a second, whatever the display does.

Seen in the port in Dragonsreach, both picture by picture. Not compared with the running original.
