// One creature of a level: it stands around, walks to and fro, sees Vexx, comes closer, attacks him, and is hit by him.
//
// The rules follow CCreature (enemies_ccreature_core.cpp and enemies_creature_*.cpp) and Podling.cpp, Puggle.cpp, Flymbee.cpp
// and Hulk.cpp of Vexx Decompiled; creature_kinds.cpp has the rules of all other kinds. Only the calculation, so that it can be tested without a window.
// docs/notes/creatures.md tells what is different from the original.
#pragma once

#include "collision/solid_world.hpp"
#include "creatures/creature_settings.hpp"
#include "files/vector.hpp"
#include "files/way_points.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

namespace vexxed {

// Vexx, as creatures see him
struct Prey {
  Vector position{}; // his middle
  float yaw = 0;
  bool canBeHurt = true; // false for some time after he was hurt
  bool isThere = true;   // false while he dies
  bool isTarget = true;  // false while a link has taken his setting 0x40000: they leave him alone
  bool isInvincible = false; // a cheat: their touch neither hurts nor throws him. They do not know it
  bool passes = false;       // a cheat: he flies through them
  bool isInWater = false;
  bool isSneaking = false;
  bool isHanging = false; // at a ledge
  bool canBounce = true; // on their heads: he falls
  bool isOnGround = false;
  bool breaksFree = false; // from a HobbleTrod
  Vector view{0, 0, -1}; // where the camera looks, level
  bool isStone = false;    // what he touches dies
  bool isStabbing = false; // one stab after another: he holds the creature that he struck before, and strikes only this one
  int attack = 0;        // the number of his attack, while he attacks; else 0
  AttackKind attackKind = AttackKind::None;
  // His blows since his mode changed: a ball on the way from where each began to where it is now. A creature that one of them
  // covers does not touch him (CCreature::HandleCollisionToActor asks CRecentPlayerAttacks::FindAttack).
  struct Cover {
    Vector from{}, to{};
    float radius = 0;
  };
  std::vector<Cover> blows;
};

// A blow of Vexx: a ball that moves from one point to another
struct Blow {
  AttackKind kind = AttackKind::Slash1;
  // Where it pushes: where Vexx looks, or the same but never towards him, or away from him, or away from the ball
  enum class Way { Forward, ForwardAway, FromVexx, FromPoint };
  Way way = Way::Forward;
  float damage = 1, radius = 0.75f;
  float back = 0, up = 0; // speeds that it gives
  Vector from{}, to{};
  int number = 0; // the same for all that belong to one attack: each creature is hit once by it
};

class Creature {
  friend class Creatures;

public:
  static constexpr float kStep = 1.0f / 60; // the game calculates this many times a second
  using Random = std::minstd_rand;

  struct Event {
    enum class Kind {
      ModeChange,
      Burnt,   // by a ball of fire; `amount` is the damage
      Hit,     // by Vexx; `attack`, and `amount` is the damage
      Died,    // it still plays its last animation
      Gone,    // that is over, too
      Touched, // Vexx
      Hurt,    // Vexx; `amount`: the damage. If `isThrown`, he flies away with the speed `push`
      Bounced, // Vexx jumped on it
      Shocks,  // Vexx, who can do nothing for a while
      Seizes,  // Vexx: he hangs at it until it hurts him
      Says,    // `name`: a cause for its links
      BallSays, // the same for those of the Mummy's ball
      Pushed,  // Vexx, away from it
      Shoved,  // the same, but at once and this far: it is too heavy to be stopped by him
      LostRound, // the Sumo, and he is ready for the next one. `amount` 1: it was the last one
      WonRound,  // the same
      Scores,    // the first Sumo: `name` is a cause for the board of his ring
      Pulled,    // Vexx, this far
      Loosens,   // Vexx, from the ledge where he hangs
      Tossed,    // Vexx, with the speed `push`
      Restarts,  // the fight of the first Sumo, because Vexx has died
      Summons, // Yabu, a creature of the type `name`: at `push`, and it looks along `amount`
      Becomes, // Yabu, the monster: at `push`
      Calls,   // Vexx runs to the middle of the ring by himself, and looks to `push`
      Raises, Topples, // Yabu, the pillar number `amount`; or Vexx has struck his fire at it
      Bursts,  // his ball of fire
      Spits,   // the monster, fire, which will be at `push` very soon
      Splits,  // a Goo Beast that dies: one small one comes out of it
      Grows,   // a small one: a Goo Beast takes its place
      Lost,    // outside its leash for 20 s: tells its links "DespawnLostCreature"
      HitWater, // fell into water: tells its links "CreatureHitWater"
      Ended,   // its animation, the last one that it plays: the cause "AnimEnd"
    };
    Kind kind;
    CreatureMode from = CreatureMode::None, to = CreatureMode::None;
    AttackKind attack = AttackKind::None;
    float amount = 0;
    bool isThrown = false;
    Vector push{};
    std::string_view name{};
  };

  // `settings` must stay where it is. `yaw`: as that of Vexx
  Creature(const CreatureSettings& settings, const Vector& position, float yaw, Random& random);

  // `prey`: null if there is nobody. What happened is added to `events`.
  void Rest(const SolidWorld& world, const Prey* prey, Random& random, std::vector<Event>& events); // instead of Step, when it does not think
  void Step(const SolidWorld& world, const Prey* prey, Random& random, std::vector<Event>& events);
  void Take(const Blow& blow, const Prey& prey, Random& random, std::vector<Event>& events); // does nothing if it does not hit
  void Burn(float damage, Random& random, std::vector<Event>& events); // it neither falls nor flies
  // One of the blows in its animations has hit Vexx.
  void HasHit() { m_hasHit = true; }
  void MoveTo(const Vector& place); // something else did that
  void Carry(const Vector& way) { m_carried = vector_math::operator+(m_carried, way); } // with its next step, so that walls stop it
  // Whether other creatures stop it. A Boulder Dasher in its jump and wraiths that Yabu takes in go through them.
  bool IsSolid() const;
  static void KeepApart(Creature& one, Creature& other); // neither goes into the other
  void EndCarry(); // at once, for one that does not step
  // Where its parts are, see CreatureSettings::parts: from its position, before it is turned
  void SetParts(std::vector<Vector> places) { m_parts = std::move(places); }
  void SetOpacity(float opacity) { m_opacity = opacity; } // links change how much is seen of it
  void Hear(std::string_view message, const Prey* prey, bool isAboutVexx = true); // the event "Hey" of a link; only bosses listen
  // A place to fight, such as the ring of the Sumo: a circle
  struct Ring {
    Vector middle{};
    float radius = 0;
  };
  // Where Yabu can appear again: the objects ReappearPoint1 to 6
  static constexpr std::size_t kYabuPoints = 6;
  void SetPoints(const std::array<Vector, kYabuPoints>& points);
  bool HasPoints() const { return m_yabu.hasPoints; }
  bool IsYabu() const { return m_settings->species == Species::Yabu; }
  bool IsMonster() const { return m_settings->species == Species::YabuMonster; }
  bool IsLastYabu() const { return m_settings->species == Species::LastYabu; }
  // The Mummy: its ball, while it is seen, and where that will land
  struct Rolled {
    Vector place{};
    float angle = 0; // radians
  };
  bool IsMummy() const { return m_settings->species == Species::Mummy; }
  bool IsSumo() const { return m_settings->species == Species::Sumo; }
  std::optional<Rolled> Ball() const;
  std::optional<Vector> Cursor() const;
  static constexpr std::string_view kBallFile = "data\\actors\\creatures_boss_characters\\mummyboss\\mummyball\\mummyball.atr";
  bool IsAwake() const { return m_isAwake; } // the last form, since the level has called him
  void SetPillars(const std::array<Vector, kYabuPoints>& tops); // those of the last form
  std::optional<Vector> BallOfFire() const { return m_last.ball == LastStand::Ball::None ? std::nullopt : std::optional(m_last.place); }
  bool IsServant() const; // one of his wraiths
  void Serve(const Creature& yabu); // at the beginning
  static constexpr std::string_view kGooFile = "data\\actors\\creatures\\goobeast\\goobeast.atr";
  static constexpr std::string_view kSmallGooFile = "data\\actors\\creatures\\goobeast\\minigoobeast.atr";
  static constexpr std::string_view kWraithFile = "data\\actors\\creatures_boss_characters\\yabu\\yabu_in_game\\shadowwraith\\shadowwraith.atr";
  static constexpr std::string_view kLegionFile = "data\\actors\\creatures_boss_characters\\yabu\\yabu_in_game\\shadowwraith2\\shadowwraith2.atr";
  static constexpr std::string_view kFireballFile = "data\\actors\\level_specific\\world6\\endgame\\bigfireballs\\monsteryabubigfireball\\monsteryabubigfireball.atr"; // of the monster
  static constexpr std::string_view kModeMessage = "mode: "; // the event "Change mode" of a link; the name follows
  static constexpr std::string_view kResetMessage = "Reset"; // the event "Reset" of a link has put it back
  using HomeRegion = std::function<bool(const Vector&)>;
  void SetHomeRegion(HomeRegion region) { m_homeRegion = std::move(region); }
  bool HasHomeRegion() const { return static_cast<bool>(m_homeRegion); }
  void SetLifeTime(float seconds) { m_lifeTime = seconds; }
  void CommandTo(const Vector& point, Random& random, std::vector<Event>& events);
  bool AlwaysUpdates() const {
    // After a ring-out Vexx can land far below Sumo. Leaving Laugh triggers
    // the level links that return him to the ring and restore control.
    const bool resolvingRingOut = m_settings->grabs && (m_sumo.hasScored || m_mode == CreatureMode::Laugh);
    return resolvingRingOut || m_settings->flies || velocity[1] < 0 || m_mode == CreatureMode::Die || m_lost > 0 || IsHolding();
  }
  void SetRing(const Ring& ring) { m_ring = ring; }
  const Ring& PlaceToFight() const { return m_ring; }
  void SetWays(const WayPoints* ways) { m_ways = ways; } // must stay where they are
  // It walks from point to point instead of around its home, and home is where it has left its way. An addition of the port
  struct Route {
    std::vector<Vector> points;
    bool isRound = false; // from the last point to the first one; else it turns back
    std::size_t next = 0;
    bool goesBack = false;
  };
  void SetRoute(Route route) { m_route = std::move(route); }
  const Route& GetRoute() const { return m_route; }
  void SetTool(int tool) { m_tool = tool; } // what it holds, see creature_kinds.cpp

  Vector position{};
  float yaw = 0;
  Vector velocity{}; // when it was pushed, or falls; not from walking
  float health = 1;
  float pitch = 0; // radians, up
  float lean = 0;  // radians, to the side: only a Snicker
  bool isPaired = false; // a Blast Bug, with another one, which is here:
  Vector partner{};
  float height = 1;  // less than 1 while it is squashed
  bool onGround = false;
  std::uint32_t groundTypes = 0; // what the ground is made of on which it stands, or stood last: Hit::types

  // Moves it with the platform on which it stands, and returns the way.
  Vector RideGround(const SolidWorld& world);

  CreatureMode Mode() const { return m_mode; }
  // While a Sliph bites, its neck bends up or down to the place where Vexx was.
  struct NeckBend {
    Vector to{};
    float more = 0; // radians; this belongs to the animation
  };
  static constexpr std::size_t kNeckBone = 5;
  std::optional<NeckBend> Neck() const;
  // The head of a Goo Beast, of Rex or of the monster looks at Vexx, and that of a Shark to where it swims.
  struct HeadTurn {
    std::size_t bone;
    Vector to;
    float mostUp, mostAside; // radians
    std::size_t axis;        // for turning aside: 0 x, 2 z
    bool ownsDown = false;   // it bends down around its own axis, and turns aside around that of the neck; for most it is the other way around
  };
  std::optional<HeadTurn> HeadAim(const Vector& prey) const;
  bool IsGone() const { return m_isGone; }
  bool IsStunned() const; // by Vexx, or flying from his blow
  int StunCount() const { return m_stunCount; } // blows of Vexx since it could last do what it wants
  bool IsHarmless() const { return m_mode == CreatureMode::Die || m_isGone; }
  bool IsGhost() const;
  std::optional<std::size_t> Ground() const { return onGround && m_ground ? std::optional(m_ground->object) : std::nullopt; } // its number in the solid world
  bool Leans() const { return m_settings->species == Species::Snicker; }
  bool Pitches() const { return m_settings->species == Species::Flopper || m_settings->swims; }
  bool IsSeizing() const; // he hangs at its hot point "Mouth"
  float ModeTime() const { return m_modeTime; }
  bool CanPair() const; // a Blast Bug with another one
  bool HasInHands() const { return m_sumo.hasPrey; } // the first Sumo, Vexx
  float NextPullIn() const { return m_sumo.summonIn; } // seconds; below 0 he pulls Vexx, or calls rocks, as soon as he can
  bool HasPunched() const { return m_sumo.hasPrey && m_sumo.hasPunched; } // since then, he can free himself
  bool ShowsPunch() const { return HasPunched() && m_sumo.sincePunch > 0.04f; } // false for a moment, so that the animation begins again
  // AllowActions(player, kNoActions): the buttons do nothing during the pull and after a tackle, but the stick still moves Vexx.
  bool StopsButtons() const { return m_sumo.stopsFor > 0; }
  bool StopsPrey() const { return m_sumo.hasPrey && StopsButtons(); } // in his hands Vexx can do nothing
  bool GuardsPrey() const; // nothing but this creature hurts Vexx
  bool IsHolding() const { return m_heldFor >= 0; } // Vexx, with lightning
  bool IsHidden() const { return m_isHidden; } // nobody sees or hits it
  bool IsStriking() const { return m_mode == CreatureMode::SwingLow || m_mode == CreatureMode::SwingHigh; } // with what it holds
  Vector Middle() const { return vector_math::operator+(position, Turned(m_settings->middle)); } // of its body
  const CreatureSettings& Settings() const { return *m_settings; }

  // The animation that it shows, and its time in seconds. Null if it has none
  const CreatureSettings::Clip* CurrentClip() const { return m_clip; }
  float ClipTime() const { return m_clipTime; }
  // The moment of the animation that is shown; different if it plays backwards
  float PoseTime() const { return m_clip && m_clip->isBackwards ? m_clip->length - m_clipTime : m_clipTime; }
  Vector Turned(const Vector& v) const; // from its model to the level

private:
  using Events = std::vector<Event>;
  struct Context {
    const SolidWorld* world; // null while it is hit
    const Prey* prey;
    Random& random;
    Events& events;
  };

  Vector Forward() const;
  float Draw(Random& random, float low, float high) const;
  bool Happens(Random& random, float chance) const { return Draw(random, 0, 1) < chance; }
  float Draw(Random& random, const CreatureSettings::Seconds& seconds) const;

  void Enter(CreatureMode mode, Context& context);
  float AdvanceClip(); // returns the time before
  void NoticeDeath(std::vector<Event>& events);
  void EnterFirst(std::initializer_list<CreatureMode> modes, Context& context); // the first one that it can, or else Idle
  void StartClip(Random& random);
  void Advance(Context& context);
  void AdvanceApproach(Context& context);
  void AdvanceAttack(Context& context);
  void AdvanceInAir(Context& context);
  void Calm(float seconds); // it does not care about Vexx for so long
  void Notice(Context& context);
  void Evade(Context& context);
  Vector PushWay(const Blow& blow, const Prey& prey) const;
  bool IsFlying() const { return m_settings->flies && m_mode != CreatureMode::StunnedHigh && m_mode != CreatureMode::StunnedFar && m_mode != CreatureMode::Die; }

  bool Sees(const Prey* prey) const;
  bool Ignores(const Prey* prey) const;
  bool IsOutside(const Vector& place, const CreatureSettings::Growing& range, bool checkPatrolHeight = false) const;
  void EnterEvade(Context& context);
  void AdvanceEvade(Context& context);
  void AdvanceRetreat(Context& context);
  void UpdateOutside(Context& context);
  float AngleTo(const Vector& place) const; // in radians; more than 0 is to the left
  Vector PlaceToRetreat(const Prey& prey) const;
  bool Dodges(const Context& context);
  Vector PlaceToPatrol(Random& random);
  Vector NextOnRoute();
  void FollowPrey(const Prey& prey);

  void FollowWay();
  void Turn();
  bool GoesAhead() const;
  bool MustTurnFirst(const Vector& way) const;
  Vector Walk(float before) const; // how far its animation and its own speed carry it
  void Move(Context& context, const Vector& walk);
  void Fall(const SolidWorld& world, float wanted);
  bool MoveOnGround(const SolidWorld& world, const Vector& movement); // false: something is in the way
  bool IsAtCliff(const SolidWorld& world, const Vector& way) const;
  void TurnAway(Context& context);
  void Touch(Context& context);

  // creature_kinds.cpp and others: what the kinds do in their own way. For all others, these change nothing.
  CreatureMode OwnMode(CreatureMode mode, Context& context) const; // what it does instead of this
  void EnterOwn(CreatureMode before, Context& context);
  bool AdvanceOwn(Context& context); // false: it does the same as all
  bool AdvanceMinion(Context& context);
  bool AdvanceFlemblossom(Context& context);
  bool AdvanceFlopper(Context& context); // creature_diggers.cpp
  bool AdvanceSliph(Context& context);
  Vector Head() const;
  void EnterFlopper();
  bool HasShell(AttackKind attack, const Prey& prey) const;
  bool AdvanceDasher(Context& context); // creature_brutes.cpp
  bool AdvanceShark(Context& context); // creature_swimmers.cpp
  void SwimOn(Context& context);
  void PitchToAim();
  Vector StayInWater(const SolidWorld& world, Vector movement) const;
  bool AdvanceDog(Context& context); // creature_dog.cpp
  void TurnToPrey(const Prey& prey);
  bool LeapsAtPrey() const; // Shadow Creeps and wraiths
  void FollowWay(std::size_t goal);
  void BarkAtPrey(Context& context);
  void JumpAtPrey(Context& context);
  void HuntPrey(Context& context);
  void WalkAround(Context& context);
  void Swallow(Context& context);
  void TouchDog(Context& context);
  bool AdvanceSumo(Context& context); // creature_sumo.cpp
  void HearRound(std::string_view message);
  void BeginRound(Random& random);
  void RestCall(Random& random);
  void EnterSumo(Context& context);
  bool AdvanceFirstSumo(Context& context); // creature_first_sumo.cpp
  void EnterFirstSumo(Context& context);
  bool IsGrabbing() const;
  bool IsKnockedOut() const;
  float SumoSpeed() const;
  void TurnSumo();
  bool IsSumoFloating() const;
  void AdvanceSumoApproach(Context& context);
  void SummonRocks(Context& context);
  bool BounceWithBelly(Context& context);
  bool LooksOverEdge(float margin) const;
  float EdgeDistance(const Vector& place) const;
  void TouchSumo(Context& context);
  void TakeAsSumo(const Blow& blow, const Prey& prey, Context& context);
  bool AdvanceMummy(Context& context); // creature_mummy.cpp
  void HearMummy(std::string_view message, bool isAboutVexx);
  void SayAsMummy(std::string_view mummy, std::string_view ball, Context& context);
  void EnterMummy(CreatureMode before, Context& context);
  bool IsRolling() const;
  std::size_t RollLevel() const;
  void StartBounce(Context& context);
  void Unroll(Context& context);
  void AdvanceBall(Context& context);
  void RollOn(const SolidWorld& world);
  bool PassesPrey() const;
  void TouchWithBall(Context& context);
  void TakeAsMummy(const Blow& blow, Context& context);
  bool AdvanceYabu(Context& context); // creature_yabu.cpp
  void HearOrder(std::string_view message);
  void EnterYabu(Context& context);
  void ChangeYabu(CreatureMode mode, Context& context);
  void EndYabu(Context& context);
  Vector PlaceToReappear(Context& context) const;
  void SummonBeside(float side, Context& context);
  void SummonLegion(Context& context);
  bool AdvanceLastYabu(Context& context); // creature_last_yabu.cpp
  void HearLastOrder(std::string_view message);
  void EnterLastYabu(Context& context);
  void WatchAsLastYabu(Context& context);
  bool HasPillars() const;
  void BurstBall(Context& context);
  void FlyBall(Context& context);
  bool StrikeBall(const Blow& blow, const Prey& prey, Context& context);
  bool AdvanceMonster(Context& context); // creature_monster.cpp
  void EnterMonster(CreatureMode before, Context& context);
  void RestMonster(Random& random);
  float MonsterTurn() const;
  bool SlapsPrey(float widest, Context& context);
  bool StabsPrey(Context& context);
  bool AttacksAsMonster(Context& context);
  void HuntAsMonster(Context& context);
  void HearMonster(std::string_view message);
  void TouchMonster(Context& context);
  void TakeAsMonster(const Blow& blow, Context& context);
  bool AdvanceServant(Context& context);
  void EnterServant(Context& context);
  void TurnBack(Context& context);
  void Send(Random& random);
  bool AdvanceTikTok(Context& context); // creature_prototypes.cpp
  void WakeTikTok(Context& context);
  bool AdvanceSnuffle(Context& context);
  bool IsBlowing() const;
  void BlowAtPrey(const Prey& prey, Context& context) const;
  bool AdvanceBug(Context& context); // creature_bugs.cpp
  bool AdvanceHobbleTrod(Context& context); // creature_holders.cpp
  bool HoldPrey(Context& context);
  void LetGo(Context& context);
  bool AdvanceGhost(Context& context); // creature_ghosts.cpp
  void EnterGhost(CreatureMode before, Context& context);
  void AppearNear(Context& context);
  bool IsDangerousGhost() const;
  bool AdvanceKrunk(Context& context);  // creature_brutes.cpp
  bool AdvanceModdax(Context& context);
  bool AdvanceGooBeast(Context& context);
  bool AdvanceSmallGoo(Context& context);
  bool AdvanceFlymbee(Context& context);
  bool AdvanceGuard(Context& context);
  void RestGuard(Context& context);
  bool AdvanceCreep(Context& context);  // ShadowCreep and ShadowWraith
  void LandLeap(Context& context);
  bool LeapAtPrey(Context& context);
  bool TurnsNow() const;
  bool HasHeadToJumpOn() const;
  bool GoesOnAfterTouch(Context& context); // true: it has done what its kind does after it has hurt him by a touch
  bool MovesNow() const;  // towards its aim, besides what its animation does
  bool StaysCalm() const; // it does not become excited: no faster, and it does not see behind itself
  bool IsGuarding() const; // blows do nothing to it
  bool HurtsByTouch(const Prey& prey) const;
  bool TouchesWithPart(const Vector& low, const Vector& high) const; // a line in the middle of Vexx
  bool IsInReach(const Context& context, float factor = 1) const; // of its attack
  bool HasFreeWay(const Context& context, const Vector& to) const;
  bool SeesAttack(const Context& context, float reach); // Vexx begins one, close to it

  // What Rex knows. The messages of the level change it.
  struct Dog {
    bool isAsleep = true, isInScene = false;
    bool hunts = false, isOnFloor = false; // Vexx, on the floor
    bool mustGrowl = false, hasGrowled = false;
    bool isChasing = false, mustChase = false, canJump = false, isHeld = false;
    bool canBeStunned = true;
    float forgetsIn = -1; // seconds; less than 0: he does not
    float barksIn = 3, jumpsIn = 2;
    std::size_t next = WayPoints::kNone, last = WayPoints::kNone; // while he walks around
    std::size_t goal = WayPoints::kNone;
    std::vector<std::size_t> way; // to the goal
  };

  // What the Sumo knows. The first round begins with the message of the level.
  struct Wrestler {
    bool isFighting = false, mustBegin = false, mustReset = true, isInRing = true;
    bool canFallOut = false;     // out of the ring: he dashes, or somebody has pushed him
    bool approachesNext = false; // after his taunt; else he dashes
    bool hasHit = false;         // Vexx, with his belly
    int lost = 0;                // rounds
    // Only the first Sumo:
    int won = 0;
    bool hasPrey = false, hasPunched = false, mustPunch = false, mustToss = false, hasScored = false, mayBounce = true;
    float stopsFor = 0;          // seconds in which the buttons of Vexx do nothing
    float pulledFor = 0, sincePunch = 0;
    int rocks = 0, thrown = 0;   // in this attack
    float dashIn = 0, summonIn = 0, callIn = 0, waited = 0; // seconds
    Vector dash{};               // the way of his dash
    std::optional<Vector> looksAt; // else he does not turn
    float turnFactor = 1;
  };

  // What the Mummy knows
  struct Roller {
    bool isPreyInside = false;            // the arena
    bool mustShow = false, isShown = false; // the ball, while it rolls up
    bool hasHit = false;                  // Vexx, as a ball
    bool feelsNext = false;               // the next blow
    bool keepsWay = false;
    int bounces = 0;
    float left = -1;                      // seconds as a ball
    float overTarget = -1;                // seconds above him, before it falls
    float angle = 0;
    Vector before{}, cursor{}, preyRuns{}; // preyRuns: units a second
    std::optional<Vector> preyBefore;
  };

  // What Yabu knows. The level gives him orders, too.
  struct Sorcerer {
    static constexpr std::size_t kLastPoint = 3; // there he becomes the monster
    std::array<Vector, kYabuPoints> points{};
    bool hasPoints = false;
    bool summonsRight = false, summonsLeft = false, summonsLegion = false; // his animations say when
    bool mustSend = false, hasSent = false;                                // the wraiths
    bool mustEnd = false;                                                  // the scene is skipped
    CreatureMode ordered = CreatureMode::None;
    int left = -1, summons = 2; // so often he still makes wraiths in this round, or -1: it has not begun; and so often in each
    int summoned = 0, servants = 0; // how many he has made, and how many of them live
    int rounds = 0;                 // that Vexx has won
    int fireballs = 0, throws = -1; // attacks with fire, and animations of this one
    bool throwsAlways = false;      // also while he watches
    float throwsIn = 6, hiddenFor = -1, beatenFor = 0; // seconds
    Vector next{};                  // where he appears again
    bool mustVanish = false, canTaunt = false, isBeaten = false;
  };

  // What Yabu knows in his last form, besides Sorcerer
  struct LastStand {
    enum class Ball { None, InHand, Follows, Passes, Away, Back }; // Back: Vexx has struck it at its goal; Away: somewhere else
    std::array<Vector, kYabuPoints> tops{};
    std::array<bool, kYabuPoints> stands{};
    std::size_t pillar = 1; // the one of now
    Ball ball = Ball::None;
    Vector place{}, before{}, goal{}; // of the ball
    CreatureMode ordered = CreatureMode::None;
    bool missesAmulet = true;  // until the fight begins
    bool makesWraiths = true, waitsForWraiths = false;
    bool mustRaise = false, isRaised = false; // the pillar
  };

  // What the monster knows
  struct Beast {
    CreatureMode previous = CreatureMode::None;
    float approachesFor = 0, stabIn = 0, slapIn = 0, fireIn = 0; // seconds
    float flanksFor = -1, fallsIn = -1; // flanksFor: below 0 when it is not in the middle of a walk around him
    float side = 1, turnFactor = 1;
    int repeats = 0, quickTurns = 0;
    bool mustArise = false, mustSpit = false;
    bool firesNext = false, leapsOver = false, isCharging = false; // what its leap is for
    bool onlyFire = false, wasHit = false;
    Vector leap{}, preyBefore{}, preyRuns{}; // preyRuns: units a second
  };

  struct Servant {
    bool isWeak = false; // one slash is enough: those of his last form
    bool waits = true;   // until Yabu points at Vexx
    float startsIn = -1; // seconds
    Vector chest{};      // of Yabu
  };

  const CreatureSettings* m_settings;
  Sorcerer m_yabu;
  Beast m_beast;
  LastStand m_last;
  bool m_isAwake = false; // the last form of Yabu
  Servant m_servant;
  float m_age = 0; // seconds, of a small Goo Beast
  const CreatureSettings::Clip* m_flight = nullptr; // of `approaching`
  float m_flightTime = 0;
  bool m_circlesShortly = false; // see CreatureSettings::circlesFor
  Ring m_ring;
  Wrestler m_sumo;
  Roller m_roller;
  const WayPoints* m_ways = nullptr;
  std::vector<std::size_t> m_way;            // points on the way to m_aim, for those that use them,
  std::size_t m_wayGoal = WayPoints::kNone; // and the last of them
  std::optional<Vector> m_wayPoint;         // where it goes now, instead of m_aim
  Dog m_dog;
  CreatureMode m_mode = CreatureMode::None;
  const CreatureSettings::Clip* m_clip = nullptr;
  float m_clipTime = 0;
  bool m_clipEnded = false;  // in this step, also when it starts again
  float m_modeTime = 0;
  float m_left = -1;         // seconds of the mode; below 0: until its animation ends
  bool m_isOver = false;     // one of both

  struct Standing {
    std::size_t object;
    Matrix place, inverse; // when it stood there last
  };
  std::optional<Standing> m_ground;

  Vector m_home;
  Route m_route;
  HomeRegion m_homeRegion;
  std::optional<Vector> m_commanded;
  std::optional<Vector> m_aim; // where it wants to go, or looks
  float m_lifeTime = 0;        // seconds until it ends; 0: unlimited
  float m_aliveTime = 0;       // seconds since it began
  float m_retreatTargetDistance = 0;
  bool m_wasInWater = false;
  float m_excitement = 0;      // from 0 to 1, since it saw Vexx
  float m_ignoring = 0;        // seconds
  float m_touchPause = 0;
  float m_lift = 0;   // how fast it still rises away from the ground, while it flies
  Vector m_carried{}; // by links of the level
  float m_squashedFor = 0;
  float m_fallTime = 0;
  float m_blocked = 0;         // how long something has been in its way
  float m_lost = 0;            // how long it has been too far from home
  float m_heldOn = 0;          // after its time in the combo of Vexx
  int m_stunCount = 0;
  int m_circles = 0;          // of a Flymbee: how often it has gone around Vexx one after the other
  bool m_attacksNext = false; // then it attacks at once
  int m_attacks = 0, m_taunts = 0; // since it last had nothing to do
  int m_lastBlow = -1;
  std::vector<Vector> m_parts;
  float m_clipSpeed = 1;
  float m_opacity = 1;
  bool m_wasStopped = false; // a ghost, by a wall
  bool m_isLunging = false;
  float m_heldFor = -1; // seconds; less than 0: it does not hold him
  bool m_isTired = false;
  bool m_isHidden = false;
  bool m_looksAway = false;    // a creep that has hit him does not turn to him until it has hidden
  bool m_isLeaping = false;    // through the air, from its own strength: its animation does not carry it
  int m_tool = 0;
  int m_seenAttack = 0;
  float m_homeYaw;
  bool m_hasHit = false, m_hasDied = false, m_isGone = false;
};

} // namespace vexxed
