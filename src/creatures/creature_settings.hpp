// The numbers that decide how a creature behaves, and what it can do. They are in its .atr file, and an .ati file can change
// some of them for a single creature.
//
// ACTOR_VARIABLES has the numbers, MODES what it can do, each with its animations, and COLS the ball that is its body. The
// names follow ParseProperty of CCreature in creature_class.hpp of Vexx Decompiled. See docs/notes/creatures.md.
#pragma once

#include "animation/transitions.hpp"
#include "files/compiled_text.hpp"
#include "files/expression_names.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

enum class Species {
  Podling, Puggle, Flymbee, Hulk,
  // See creature_kinds.cpp, creature_brutes.cpp, creature_ghosts.cpp, creature_holders.cpp, creature_diggers.cpp,
  // creature_bugs.cpp, creature_swimmers.cpp, creature_dog.cpp, creature_sumo.cpp, creature_mummy.cpp, creature_yabu.cpp, creature_monster.cpp and creature_last_yabu.cpp.
  ShadowMinion, Flemblossom1, Flemblossom2, ShadowCreep, ShadowWraith,
  Krunk, Moddax, YabuGuard, GooBeast, MiniGooBeast,
  Whisper, Snicker, HobbleTrod, Flopper, BlastBug, Sliph, Shark, BoulderDasher, Rex, Sumo,
  TikTok, Snuffle, // creature_prototypes.cpp: only the preview of the PS2 version has their models
  Yabu, YabuMonster, LastYabu, Mummy, YabuWraith, YabuWraith2 // YabuWraith2: those that he takes into himself at the end
};

// The values up to TurnAway are those of the original.
enum class CreatureMode {
  None, Idle, Patrol, Alert, Approach, Attack, Evade, Flank, Stunned, StunnedFar, StunnedHigh, StunnedByFury, Recover, Taunt,
  Retreat, Return, Die, Tumble, TurnAway,
  StunRecover,     // only Podlings
  Charge, Missed,  // only Puggles
  IdleLook, SwingLow, SwingHigh, Throw, IdleAttack, // only Shadow Minions
  Sink, IdleSink, Hide, Rise1, Rise2,               // only Shadow Creeps; Hide: also Sliphs
  SwingAxe, PullAxe,                                // only Yabu Guards
  FadeAway, SwoopAttack,                            // only ghosts
  Dive, Bump, LookAround, Jump, HoldPosition,       // only Floppers
  ReadyToJump, HitGround, Uncurl,                   // only Boulder Dashers
  Peek, ComeOut, GoIn, Seize, Attack1, Attack2, Attack3, Attack4, Attack5, Attack6, Attack7, // only Sliphs
  Run, Bark, Growl,                                 // only Rex; Jump: also he
  Flinch, ComeOn, PreAttack, Presummon, BellyBounce, Laugh, EdgeGrab, SummonRock, ThrowRock, Knockout, // only the Sumo
  SummonPrey, PickUp, Punch, Toss, FirstKnockout, SecondKnockout, // only the first Sumo
  RollUp, Unroll, SlamAttackJump, SlamAttackLand, LockedOn, BallBounce, // only the Mummy; Attack: it rolls
  Inhibit, SummonWraiths, SummonWraiths2, Point, Scream, Idle2, Disappear, Reappear, Victory, BattleIntro, ThrowSmall, // only Yabu
  SummonWraithsToSelf, SummonWraithsToSelf2,
  Arise, AttackStab, AttackSlap, AttackJump, AttackLand, Inhale, FireBreathe, SlapHit, SlapMiss, HitInFace, HitInAss, OnBack, HitReaction, JumpTurn, // only the monster
  MissingAmulet, SummonColumn, ThrowBig, DeathReaction, // only the last form of Yabu
  Ignite,     // only TikToks
  Suck, Blow, // only Snuffles
  Count
};
inline constexpr std::size_t kCreatureModes = static_cast<std::size_t>(CreatureMode::Count);
std::string_view NameOf(CreatureMode mode); // as in MODES
CreatureMode FindCreatureMode(std::string_view name); // None if there is no such mode

// The attacks of Vexx, as PlayerAttackType counts them. An event has one less.
enum class AttackKind { None, Slash1, Slash2, Slash3, Uppercut, Elbow, Tackle, Kick, Pound, Throw, Slam, Count };

struct CreatureSettings {
  struct Seconds { // of a mode
    float least = 0, more = 0; // up to `more` is added at random. `least` below 0: as long as the animation; 0: it has no such mode
    bool IsUnlimited() const { return least < 0; }
  };
  // A distance or an angle, which grows while the creature is excited
  struct Growing {
    float usual = 0, added = 0;
    float At(float excitement) const { return usual + added * excitement; }
  };
  struct Clip {
    std::string file;
    float speed = 1;
    bool repeats = true;
    bool isBackwards = false;
    float chance = 100;
    std::string mode; // the name in the file
    ExpressionNames expressions;
    // Whoever loads the file sets the rest.
    float length = 1;         // seconds
    std::vector<Vector> way;  // where the animation carries it, at equal times; in the space of the creature
  };
  std::optional<BlinkNames> blink;
  Transitions transitions; // from one animation to the next
  // Animations of nothing, which only move the creature while it does something else: CCreatureAnimationOverlays. Most only turn, and the original
  // does not use that; but it stops going around Vexx when they end.
  std::vector<Clip> approaching; // a Flymbee: one of them by chance, again and again
  float circlesFor = 0;          // seconds; 0: without such an animation
  using ByAttack = std::array<float, static_cast<std::size_t>(AttackKind::Count)>;

  Species species = Species::Podling;
  float scale = 1;
  float ground = 0;           // its model stands this much below its position
  Vector middle{};            // of its body, from its position
  float radius = 0.5f;
  struct Part { // a ball that moves with a bone of its model
    std::size_t bone;
    Vector place{}; // from the bone, not scaled
    float radius;
  };
  std::vector<Part> parts; // besides the body; only of kinds that hurt, or are hurt, with them
  float health = 1, gravity = 1;
  bool flies = false; // or swims
  bool swims = false;
  Growing pitchSpeed;     // degrees a second, only of a Shark
  float maxUpPitch = 60, maxDownPitch = 60; // degrees (cmup, cmdp)
  bool usesWays = false;  // it walks along the way points of the level
  bool staysHome = false; // it stands there until it sees Vexx, and goes back afterwards
  bool leashedToRegion = false; // lear: stays in the region where it began
  bool noLostDespawn = false;   // cf bit 16
  bool noFallDeath = false;     // cf bit 128
  bool isRooted = false;  // it never leaves its place
  int returns = 0;        // so often it comes back after its death; less than 0: always
  float returnsAfter = 0; // seconds, or later: only when nobody looks
  float safeTime = 0;     // seconds in which nothing hurts it, after it was hit
  float swingChance = 0;  // of a Yabu Guard: from 0 to 1, that it takes its axe with both hands
  float axeWait = 0;      // and seconds until it pulls it out of the ground
  float turnsWithin = 0;  // Flemblossom2: only so many degrees around where it looked first
  float stepHeight = 0;
  Growing moveSpeed, turnSpeed; // units and degrees a second
  Growing sight;                // degrees: half above it and half below
  Growing leash, patrol;        // how far it goes from where it began; 0: as far as it likes
  Growing patrolHeight;         // pahd + pahdi
  float excitedFor = 1;         // seconds after it has lost Vexx
  Seconds idle, patrolling, alert, approach, evade, flank, attack, stunned, recover, taunt, retreat, ignore;
  Seconds hidden; // in its hole, only of a Sliph
  float attackDistance = 0, attackHeight = 0; // height above his head, for those that fly
  float leapDistance = 0, leapHeight = 0;
  float evadeDistance = 0, flankDistance = 0, retreatDistance = 0, retreatDistanceVariation = 0;
  float evadeChance = 0, flankChance = 0; // 0 to 1
  std::uint32_t evades = 0;       // a bit for each kind of attack; 0 means all
  bool fliesWhenHit = false, risesWhenHit = false; // StunnedFar and StunnedHigh are possible
  float touchDamage = 0, touchPause = 0;
  float throwsBack = 0, throwsUp = 0; // Vexx, when it hurts him
  float recoilsBack = 0, recoilsUp = 0; // itself
  float heldHeight = -0.35f;    // while Vexx stabs it, above his middle
  float squashed = 1;           // its height when he jumps on it
  float cliffDepth = 0.5f;      // it does not walk where the ground is this much lower
  float approachRamp = 0, attackRamp = 0; // seconds until it is at its full speed
  float obstacleDistance = 0, obstacleRadius = 0, obstacleHeight = 0, groundDistance = 0; // what those that fly keep away from
  // Only of the Sumo, who is faster in each round: units a second, degrees a second, and units a second when he dashes
  std::array<float, 4> roundMoves{}, roundTurns{}, roundDashes{};
  bool grabs = false;                        // the first Sumo, who does not throw rocks: he pulls Vexx to him
  float pulls = 0, pullsFor = 0, punchesFor = 0; // how strongly he pulls; seconds
  float dashEvery = 0, dashVaries = 0, summonEvery = 0, summonVaries = 0; // seconds
  float dashThrows = 1, flinches = 1; // how much more he throws Vexx back in a dash, and blows push him from behind
  // The Mummy as a ball: with full health, and after the first and the second blow
  struct Rolling {
    std::array<float, 3> moves{7.5f, 7.5f, 7.5f}, turns{180, 180, 180}; // units and degrees a second
    std::array<float, 3> times{8, 8, 8}, varies{2, 2, 2};               // seconds until it unrolls
    float radius = 1.5f, damage = 1, throwsBack = 5, throwsUp = 8;
    float looksAhead = 2.5f, looksDown = 6; // for the edge of the arena
  };
  Rolling rolls;
  float growsAfter = 0; // seconds; only the small Goo Beast
  struct Breath { // of a Snuffle
    float radius = 0, angle = 0; // how far it reaches, and radians to each side
    float near = 0, far = 0;     // how much of the force there is at its snout, and at the end
    float force = 0;             // units in a step
    float time = 0;              // seconds
  };
  Breath breath;
  void ReadBall(const TextPart& actor, float scale); // MummyBall.atr
  ByAttack damage{}, back{}, up{}; // how much each attack counts
  std::array<std::vector<Clip>, kCreatureModes> clips;

  const std::vector<Clip>& ClipsOf(CreatureMode mode) const { return clips[static_cast<std::size_t>(mode)]; }
  bool Can(CreatureMode mode) const; // Setup of CCreature

  // `actor` is that of the .atr file, `own` the settings of a single creature, or null. `scale`: its size in the level.
  // Nothing if it is no creature that the port knows.
  static std::optional<CreatureSettings> Read(const TextPart& actor, const TextPart* own, float scale);
  static std::optional<Species> FindSpecies(std::string_view code); // of ACTOR_CODE
};

} // namespace vexxed
