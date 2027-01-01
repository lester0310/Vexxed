// How Vexx moves: he stands, crouches, walks, runs, jumps, also from wall to wall, hangs on ledges, climbs walls and
// poles, moves along bars above him, attacks, swims, falls, lands and
// slides on the solid surfaces of a level.
//
// The rules follow the files of CPlayerObject and basic_physics.cpp of Vexx Decompiled; vexx.cpp names the
// functions. Only the calculation, so that it can be tested without a window.
#pragma once

#include "game/harm.hpp"
#include "game/region_push.hpp"
#include "input/touch_hints.hpp"
#include "collision/solid_world.hpp"
#include "files/vector.hpp"
#include "player/ledge_hands.hpp"
#include "player/vexx_settings.hpp"
#include "player/wall_hands.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string_view>

namespace vexxed {

struct VexxControls {
  float right = 0, forward = 0; // the stick, from -1 to 1, as the player sees it
  bool jump = false;            // pressed just now
  bool jumpHeld = false;
  bool crouchHeld = false;
  bool attack = false; // pressed just now
  bool attackHeld = false;
  float swim = 0; // how far the button is pressed that moves him in the water, from 0 to 1
  // Only while he flies, the cheat: up is 1 and down is -1; four times as fast; along the axes of the world instead of where he looks
  float flyUp = 0;
  bool flyFast = false, flyByAxes = false;
};

class Vexx {
public:
  // The game calculates this many times a second.
  static constexpr float kStep = 1.0f / 60;
  // His position is in the middle of his body. The ground is this much lower.
  static constexpr float kSole = 0.62f;

  enum class Action {
    Idle, Move, Skid, Crouch, CrouchedSkid, Jump, DoubleJump, LongJump, HighJump, WallGrab, WallJump, WallJumpFall,
    LedgeHang, ShimmyLeft, ShimmyRight, PullUp, Fall, LandHard, LandSplat, Slide,
    WallSneak, WallSneakLeft, WallSneakRight, WallPeekLeft, WallPeekRight, // his back is to a wall, and he looks around its corner
    LookAround,          // the player looks over his shoulder, see look_around.hpp
    Push,                // something heavy
    Lift, CarryIdle, CarryWalk, CarryJump, CarryFall, Throw, ThrowInAir, // he carries something
    // On a wall that he can climb. A leap goes along the wall.
    ClimbIdle, ClimbUp, ClimbLeft, ClimbRight, ClimbSlide, ClimbLeapStart, ClimbLeap, ClimbCatch,
    BarMove, BarHangLeft, BarHangRight, // below a surface that is marked as a monkey bar, or by one hand
    PoleIdle, PoleClimb, PoleSlide, PoleOnto, PoleSit, PoleLeap, // he sits on its top
    // Attacks. After two slashes a third one, or a smash that is stronger if the button is held.
    Slash1, Slash2, Slash3, Charge, ChargeHold, Smash, ChargedSmash, Launch,
    Stab, LastStab, // one after another at an enemy, as long as the player presses fast enough
    ThrowFire, // from his burning claws, see ClawFire
    Uppercut, FlareKick, ThrowFireInAir, GroundBlast, CancelJump, Dive, DiveLand, // in the air; CancelJump ends an uppercut or a dive
    SurfaceIdle, SurfaceSwim, WaterIdle, WaterSwim, WaterSwimUp, WaterSwimDown, // the last four are below the surface
    LeapToShore, Drown,
    Flinch, FlinchBackwards, KnockedBack, KnockedBackLand, GetUp, // something has hurt him
    Dangle, // something holds him in the air
    PickedUp, Punched, // in the hands of the first Sumo
    Shocked,
    Struggle, BreakFree, // something holds him, and he gets free
    WallKnockback,       // he has run into a wall
    Burn,                // he has touched fire, and jumps
    FakeRun,             // links move him, for example through a door
    OpenDoors, GateBlast, Finale, SceneCrouch, // poses that links ask for: he pushes a door open, throws the heart, and two of the last scene
    GetGlide, GetStone, GetSwim, // he gets a power, and has it when this is over
    Die, DieSquashed, DieLava, DieQuicksand, DieInAir,
    FallToDeath, // below the level
    Celebrate, // he has a new heart, and disappears
    Glide, GlideDive, GlideBrake, // on wings: straight ahead, down or up
    BurstLeap, // out of the water, if he swims with the power
    Ignite, // his claws begin to burn
    Fly // a cheat of the original: through walls, and nothing touches him
  };
  // What some places in the levels give him for a short time. See docs/notes/powers.md.
  enum class Power { None, Glide, Stone, Swim };

  Vector position{};
  Vector velocity{};
  float yaw = 0; // radians around the vertical axis: 0 looks towards smaller z, a quarter turn towards smaller x
  float lean = 0; // radians; less than 0 is forward, like the wall that he holds on to. In the water: up or down
  float bank = 0; // radians; how far he lies on his side in the water. More than 0 is to the left.
  float bob = 0;  // how much higher he is shown, because of the waves
  bool hasDrowned = false, hasDied = false; // then he must start again
  static constexpr float kWaitsDead = 2; // seconds after the end of his animation, in which the picture gets black (DeathAdvance)
  bool fadesOut = false; // he is dead, and the picture gets black until then
  static constexpr float kMostHealth = 6;
  float health = kMostHealth;
  Action action = Action::Fall;
  Power power = Power::None;
  bool onGround = false;
  bool isInvincible = false; // m_bPlayerIsInvincible, a cheat: only falls, crushing and quicksand hurt him
  bool shockAlwaysHurts = false; // HandleDamage: in the level podling_garden a shock counts like those
  std::uint32_t groundTypes = 0; // what the ground is made of on which he stands, or stood last: Hit::types
  Vector carriedSpeed{};  // how fast the ground, or what he holds on to, moves him now
  float averageSpeed = 0; // wanted, over the last 25 steps; decides between sneaking, walking and running

  // `cameraYaw`: the direction in which the camera looks, measured like `yaw`
  void Step(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls, float cameraYaw);

  // `source`: what hurts him, or `thrown`: the speed with which he flies away. For some time afterwards nothing hurts him again.
  void Hurt(const VexxSettings& settings, const Vector& source, float damage, const std::optional<Vector>& thrown = std::nullopt);
  // The same in the small games: it costs no health, and the next blow counts at once.
  void Knock(const VexxSettings& settings, const Vector& source, const std::optional<Vector>& thrown = std::nullopt);
  // A shadow in a small game gets out of a blow with a kick, wherever it lies, once it has felt it for this long: GetUpFromStun
  bool CanKickOutOfBlow() const;
  void KickOutOfBlow(const VexxSettings& settings);
  enum class Grip { Hangs, PickedUp, Punched };
  void HangAt(const Vector& place, Grip grip = Grip::Hangs); // as long as this is called; then he falls
  // Fire and falls, see HarmKind. `chance`: from 0 to 1. False: nothing happened to him
  bool Harm(const VexxSettings& settings, const Vector& source, float damage, HarmKind kind, const std::function<float()>& chance);
  void Perform(const Vector& place, float yaw, bool walks); // a step of a recording; see files/performance.hpp
  void FakeRun(bool runs); // false: he stands still again
  void Idle();             // CLinkEventToChangeMode -> "idle": exits climbing, monkey bars, posing, etc.
  void Fall();             // CLinkEventToChangeMode -> "fall"
  // "open_doors", "gate_blast_start", "powerup_finale", "cinema_crouch", "land_splat", and "idle" to end them. Other modes do nothing here.
  void Pose(std::string_view mode);
  bool IsPosing() const { return action >= Action::OpenDoors && action <= Action::SceneCrouch; }
  // What a link lets him do: "get_stone_powerup" and the like, "lose_powerup", and "idle" or "fall" to end the first ones
  void ChangePower(std::string_view mode);
  bool TakeLostGlide() { return std::exchange(m_lostGlide, false); } // LoseCurrentPowerup: end slow time when wings go
  // CActor::HandleDamage -> HandleCause(20): each time he loses health, his own links hear "Damaged" (his cry, the red flash, the rumble).
  struct Taken {
    HarmKind kind = HarmKind::Usual;
    float health = 0; // after it
  };
  std::optional<Taken> TakeDamaged() { return std::exchange(m_taken, std::nullopt); }
  // Public setting 0x40000 of the original: while a link has taken it away, creatures neither notice nor attack him.
  static constexpr float kMaxSpeed = 40, kMaxSpeedInSmallGame = 12; // CPlayerObject::Setup: the second in levels with flag 16
  float maxSpeed = kMaxSpeed;
  void SetTarget(bool isTarget) { m_isTarget = isTarget; }
  bool IsTarget() const { return m_isTarget; }
  // The small movements while he stands: links and scenes switch them off, and some belong to a world (the value 52 of game.hst).
  void LetTwitch(bool on);
  void SetWorld(int world) { m_world = world; }
  bool IsGliding() const { return action >= Action::Glide && action <= Action::GlideBrake; }
  bool IsFlying() const { return action == Action::Fly; }
  void SetFlying(bool on);
  void Shock(); // for some time he can do nothing
  void Struggle(bool isStrong); // against what holds him
  void BreakFree();
  bool IsHanging() const { return action == Action::LedgeHang || action == Action::ShimmyLeft || action == Action::ShimmyRight; }
  bool CanBeHurt() const;
  bool SeemsHurt() const; // creatures leave him alone for a moment after a hit. They do not know about cheats
  // The button for attacks uses something instead, if it stands before him
  bool HangsStill() const { return action == Action::BarHangLeft || action == Action::BarHangRight; } // from a bar
  bool CanLook() const { return (action == Action::LookAround && onGround) || action == Action::SurfaceIdle || HangsStill(); }
  bool StartLooking();
  void EndLooking() { if (action == Action::LookAround) Change(Action::Idle); }
  void TurnsWhileLooking(bool turns) { m_turnsWhileLooking = turns; }
  // He lifts something that is in front of him. Later he lets it go, and maybe throws it.
  bool CanLift() const;
  void Lift();
  bool Carries() const { return m_carries; }
  float ActionTime() const { return m_actionTime; } // seconds since he began what he does now
  bool Threw() const { return m_threw; } // when he let it go for the last time
  void LoseBurden();                     // it is gone
  bool CanUse() const { return onGround && (action == Action::Idle || action == Action::Move || action == Action::Crouch); }
  // For the buttons on a touchscreen: what Jump, Attack and Crouch would do now. The power is not his to know.
  TouchHints ButtonHints(const VexxSettings& settings) const;
  void Guard(bool isGuarded) { m_isGuarded = isGuarded; }
  void DropFromLedge() { if (IsHanging()) LetGo(0, 0); }
  void Kill(const VexxSettings& settings); // a link says that he has no health any more
  // He has lost a round of a small game: CStateHold::Update sets his health to 0. It is no blow, so he does not cry and nothing protects him.
  void Lose();
  // After that round CWaitForRespawnAI holds every player: no speed sideways, and in the air he only falls (mode FALL), whatever he did.
  void HoldAfterRound();
  void Protect(bool isProtected) { m_isProtected = isProtected; } // a link does this, for example in water that is too cold for others
  float UnhurtableFor() const { return IsDying() ? 0 : m_unhurtable; } // seconds after a hit
  void ClearHitStun() { m_unhurtable = 0; }                            // CMiniGameReferee::Update
  // He shows the heart that he has taken for some seconds, and nothing can happen to him. At the end he becomes very small.
  void Celebrate();
  // Where the stunned creatures are: his next slash goes to one of them
  void SetTargets(std::vector<Vector> places) { m_targets = std::move(places); }
  void HasStruck(const Vector& enemy) { m_struck = enemy; } // with a slash, and it still lives
  bool Ignite();                                         // his claws; false: he cannot now
  void SetBurning(bool isBurning) { m_isBurning = isBurning; } // then he throws fire instead of slashing
  int Stabs() const { return action == Action::Stab ? m_stabs : 0; }
  void Throw(const Vector& speed); // something pushes him, such as a steam vent: this comes to his speed
  void Jump(const VexxSettings& settings); // links let him jump off a sundial
  // He stands on the button of a sundial, and turns it to a side: 1 right, -1 left, 0 not now. It ends when he does something else.
  void Balance(int side);
  // A link has fixed him to an object: the stick of the Breakout game or the cannon of the airship. `Sit` says how he sits there, by the name
  // of a mode; false if it is none for this. `Rest` takes the place of a step while he sits.
  bool Sit(std::string_view mode);
  void Rest();
  void GetUpFromSeat() { m_isSeated = false, m_seat.reset(); }
  std::string_view SeatMode() const; // empty while he does not sit
  void JumpHigh(const VexxSettings& settings); // as after crouching, also if he does not stand
  float Size() const; // usually 1
  bool IsDying() const { return (action >= Action::Die && action <= Action::FallToDeath) || action == Action::Drown; }
  void Bounce(const VexxSettings& settings, bool isHigh); // off something that he fell on
  // His blow has hit something that does not give way: he goes back a little, away from `from`, or from where he looks.
  void BounceBack(const std::optional<Vector>& from);
  Vector LinkSpeed() const;                // his speed for links: in a slash without what the animation adds
  void SetLinkSpeed(const Vector& speed);
  void Push(const Vector& speed); // for a moment, and only if nothing is in the way
  // CPlayerObject::LockoutAirControl: so many seconds; -1 until he lands; 0 ends it. After the time he gets the control back little by little.
  void LockAirControl(float seconds) {
    m_lockedFor = seconds;
    m_airControl = seconds == 0 ? 1.0f : 0.0f;
    m_stepsSinceLock = 0;
  }
  // CPlayerObject::HandleCollisionToActor, RestartTouches: whatever he touches gives him his steering back, also what does not stop him.
  void Touch() {
    if (m_stepsSinceLock > 1 && m_airControl < 1)
      LockAirControl(0);
  }
  float AirControl() const { return m_airControl; } // from 0, none, to 1
  bool IsFallingDown() const { return !onGround && velocity[1] < 0 && (IsJumping() || IsFalling() || action == Action::FlareKick || action == Action::Dive || action == Action::CancelJump); }

  // What the camera follows: his middle. While he pulls himself up a ledge, his middle is inside the edge of the wall at first,
  // so this goes up in front of the wall and then over the edge, to where he will stand.
  Vector CameraTarget() const;
  // Only then: where he hung, and where he will stand
  std::optional<std::array<Vector, 2>> PullUpEnds() const;

  // The object to which he holds on with his hands, in SolidWorld::Objects(), or nothing. If it moves, he moves with it.
  std::optional<std::size_t> HeldObject() const;
  // Something has moved against him, and takes him along. Returns true if he cannot get out of its way.
  bool Shove(const SolidWorld& world, const Vector& way);
  void EndShove() { m_shove = {}; }
  void SetPush(const RegionPush& push) { m_regionPush = push; } // wind and currents at his place, for the next Step
  // What carries him has moved like this, so his hands are somewhere else. Play::Carry moves the rest of him.
  void CarryHands(const Matrix& change);
  // He holds on to a wall that he can climb, or leaps along it.
  bool IsClimbing() const { return IsOnWall() || action == Action::ClimbLeap; }

  // Where the wall is that he climbs, as a direction like `yaw`. Also while he jumps off it, because he may want to go back.
  std::optional<float> ClimbedWall() const;

  // What his sounds are about: what he holds on to, or else the ground. Hit::types
  std::uint32_t TouchedTypes() const;
  // Where his hands hold on to a ledge, or nothing
  const LedgeHands* Hands() const { return IsHanging() ? &m_hands : nullptr; }

  // Where his left and his right hand hold on to anything: a ledge, a wall or a bar. One that moves on, or that hangs
  // down, does not hold.
  struct Hold {
    Vector place{};
    bool isHolding = false;
  };
  std::optional<std::array<Hold, 2>> Holds() const;

  // What he looks like at this moment
  Clip CurrentClip(const VexxSettings& settings) const;
  // Where that animation begins, in seconds: he goes on with the hand that is behind.
  float ClipStart() const { return m_clipStart; }

  const Vector& Ground() const { return m_ground; } // the direction away from the ground on which he stands, or stood last
  float SlideTurn() const { return m_slideTurn; } // radians to where the player steers while he slides, more than 0 to the left
  Vector Forward() const;
  float HorizontalSpeed() const;
  Vector Ahead() const; // where he looks, also up or down
  bool IsAtSurface() const { return action == Action::SurfaceIdle || action == Action::SurfaceSwim; }
  // CVexxTimerLinkEvent, for his air: 0 sets the time to `seconds`, 1 to nothing, 2 adds, 3 takes away, 4 at least, 5 at most, 6 stops the
  // clock, 7 lets it go on.
  void ChangeAir(int action, float seconds);
  // How long his air lasts until it hurts him, and how long it was at first, in seconds; nothing above the water
  std::optional<std::array<float, 2>> AirLeft() const;
  bool IsUnderWater() const { return action >= Action::WaterIdle && action <= Action::WaterSwimDown; }

private:
  struct BodyHit : Hit {
    bool isFoot;
  };
  struct Stroke {
    bool isUsed = false;
    float time = 0, peak = 0;
  };
  std::optional<BodyHit> FindBodyHit(const SolidWorld& world, const Vector& from, const Vector& movement) const;
  void GoTo(const SolidWorld& world, const Hit& hit, const Vector& movement);
  void MoveOnGround(const SolidWorld& world, Vector movement);
  bool StepUp(const SolidWorld& world, const Vector& movement);
  void Settle(const SolidWorld& world);
  bool SettleBesideWall(const SolidWorld& world);
  void MoveInAir(const SolidWorld& world, Vector movement);

  void Change(Action next);
  void ReadStick(const VexxSettings& settings, const VexxControls& controls, float cameraYaw);
  void TurnTo(float step);
  void Accelerate(const VexxSettings& settings, const Vector& direction, float wanted);
  void PressCrouch(const VexxSettings& settings);
  bool TryToJump(const VexxSettings& settings);
  void StartJump(const VexxSettings& settings, Action jump);
  Action CrouchedJump() const;
  void Land(const VexxSettings& settings);
  void Slide(const VexxSettings& settings);
  void StartSlide(const VexxSettings& settings);
  void TurnFeet();
  bool JumpOutOfBlow(const VexxSettings& settings);
  void FollowPush(const VexxSettings& settings, const SolidWorld& world);
  Vector Way() const; // of this step
  void ControlInAir(const VexxSettings& settings);
  void TurnInWallJump(const VexxSettings& settings, const SolidWorld& world);
  bool TryToGrab(const VexxSettings& settings, const SolidWorld& world, const Vector& before, float upSpeed);
  bool MayGrabWalls(const VexxSettings& settings, float upSpeed) const;
  bool CanGrabWall(const VexxSettings& settings, const SolidWorld& world, const Hit& hit) const;
  void GrabWall(const Hit& hit);
  bool TryToGrabLedge(const SolidWorld& world, const Hit& hit);
  bool CanStandAt(const SolidWorld& world, const Vector& place, float deeper = 0) const;
  bool CanPullUp(const SolidWorld& world) const;
  void PressJumpAtLedge(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);
  void Hang(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);
  void MoveHand(const VexxSettings& settings, const SolidWorld& world);
  bool MoveTo(const SolidWorld& world, const Vector& place, float backward);
  bool FollowHands(const SolidWorld& world, const Vector& middle, const Vector& target, float backward);
  void FollowLedge(const SolidWorld& world);
  void LetGo(float back, float up);
  void PullUp(const VexxSettings& settings, const SolidWorld& world);

  // vexx_carrying.cpp
  void DropWhenBusy();
  bool PressThrow();
  void Carry(const VexxSettings& settings, const Vector& ahead);
  bool StartPushing(const VexxSettings& settings);
  void Push(const VexxSettings& settings);
  Vector m_pushWay{};
  bool m_carries = false, m_threw = false;

  // vexx_sneaking.cpp
  bool IsSneaking() const { return action >= Action::WallSneak && action <= Action::WallPeekRight; }
  bool StartSneaking(const SolidWorld& world);
  Action WantedSneak() const;
  void Sneak(const VexxSettings& settings, const SolidWorld& world);

  // vexx_climbing.cpp
  bool GrabToClimb(const SolidWorld& world, const Hit& hit, float deeper = 0);
  bool GrabLedgeNear(const SolidWorld& world, const Vector& before);
  bool GrabAhead(const SolidWorld& world);
  void ClimbAsStick(const Vector& stick);
  void StartClimbing(Action next);
  void Climb(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);
  void MoveClimbingHand(const VexxSettings& settings, const SolidWorld& world, const Vector& stick);
  Vector ClimbingStep(const Vector& hand, const Vector& wanted, bool isLeft, const Vector& stick) const;
  WallHands::Side ClimbingHand(float time) const;
  bool GrabLedgeAbove(const SolidWorld& world);
  bool FollowWall(const SolidWorld& world);
  bool StepOffWall(const SolidWorld& world);
  bool LeapFromWall(const VexxSettings& settings, const VexxControls& controls);
  bool PullToWall(const SolidWorld& world);
  void SlideDownWall(const SolidWorld& world, const VexxControls& controls);
  void LeapAlongWall(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);
  void CatchWall(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);
  bool GrabBar(const SolidWorld& world);
  void HangOnBar(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);
  void MoveBarHand(const VexxSettings& settings, const SolidWorld& world, bool isPushed);
  void LetGoOfBar();
  // vexx_poles.cpp
  Vector PlaceOnPole() const;
  Vector PlaceOnTop() const;
  bool MoveOnPole(const SolidWorld& world, const Vector& place);
  bool GrabPole(const SolidWorld& world);
  void HoldPoleSide();
  void TurnAroundPole(const VexxControls& controls);
  void HoldPole(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);
  void MoveAlongPole(const SolidWorld& world);
  void StepOffPole();
  void ClimbOntoPole(const VexxSettings& settings);
  void LeapFromPole(const VexxSettings& settings);

  // vexx_attacks.cpp
  static float ClipTime(const VexxSettings& settings, Clip clip); // seconds
  static float ClipEnd(const VexxSettings& settings, Clip clip);  // when an animation that plays once is over
  float ClipSpeed(const VexxSettings& settings, Clip clip, const std::vector<float>& way) const;
  bool PressAttack(const VexxSettings& settings);
  void FindTarget();
  bool StartStabs(const VexxSettings& settings);
  void Stab(const VexxSettings& settings);
  void StartSlash(const VexxSettings& settings, Action slash);
  void StartUppercut();
  void StartDash(); // an uppercut while running
  void StartInAir(Action next, float upSpeed);
  bool StartGroundBlast(const SolidWorld& world);
  void Slash(const VexxSettings& settings, const SolidWorld& world, bool attackHeld);
  bool IsAtEdge(const SolidWorld& world) const;
  void AttackInAir(const VexxSettings& settings);
  bool IsSlashing() const;
  bool IsAttackingInAir() const;

  // vexx_hurts.cpp
  void Suffer(const VexxSettings& settings);
  void EndLife(float after); // `after` this many seconds of his death
  void HurtByFall(const VexxSettings& settings, float fallTime);
  bool RunsIntoWall(const VexxSettings& settings, const SolidWorld& world, const Vector& speed) const;
  void TakeDamage(const VexxSettings& settings, const Vector& source, float damage, const std::optional<Vector>& thrown, bool flinches = true);
  bool IsDangling() const { return action == Action::Dangle || action == Action::PickedUp || action == Action::Punched; }
  bool IsSuffering() const { return action >= Action::Flinch && action <= Action::FallToDeath; }
  static constexpr float kCelebrates = 5.5f; // until the game would be saved

  // vexx_powers.cpp
  void LosePower();
  void AdvanceSlideExit();
  void ClampSpeed();
  void CountFall(bool counts = true);
  void Twitch(const VexxSettings& settings);
  void Fly(const VexxSettings& settings, const VexxControls& controls, float cameraYaw);
  bool StartGliding(const VexxSettings& settings, const SolidWorld& world); // if he has wings, and is high enough
  void BeginGliding(); // GlideSetup
  void Glide(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);
  void StartBurstLeap(const VexxSettings& settings);
  void AdvanceBurstLeap(const VexxSettings& settings, const SolidWorld& world);
  bool IsStone() const { return power == Power::Stone; }
  bool IsGettingPower() const { return action >= Action::GetGlide && action <= Action::GetSwim; }
  float Weight(const VexxSettings& settings, const SolidWorld& world) const; // how much faster he falls in one step

  // vexx_swimming.cpp
  bool IsSwimming() const { return action >= Action::SurfaceIdle && action <= Action::Drown; }
  bool IsHeadInWater(const SolidWorld& world) const;
  void EnterWater(const SolidWorld& world, bool wasWalking);
  void MoveInWater(const VexxSettings& settings, const SolidWorld& world, const Vector& force);
  bool StandUpInWater(const SolidWorld& world);
  void UpdateStrokes(const VexxSettings& settings, float swim, bool isPressed);
  void SwimAtSurface(const VexxSettings& settings, const SolidWorld& world, float swim, bool isPressed);
  void DiveFromSurface(const VexxSettings& settings);
  void Drift(const VexxSettings& settings, const SolidWorld& world); // under water, without swimming
  void SwimUnderWater(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);
  float AirTime() const;
  void UseAir();
  bool LeapToShore(const VexxSettings& settings, const SolidWorld& world, const Hit& hit);
  void AdvanceLeapToShore(const VexxSettings& settings, const SolidWorld& world);
  void Swim(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);

  void EndStep(const Vector& before);
  bool StandsOnSlide() const;
  bool IsCrouched() const { return action == Action::Crouch || action == Action::CrouchedSkid; }
  bool IsOnWall() const {
    return action == Action::ClimbIdle || action == Action::ClimbUp || action == Action::ClimbLeft || action == Action::ClimbRight ||
           action == Action::ClimbSlide || action == Action::ClimbLeapStart || action == Action::ClimbCatch;
  }
  bool IsOnBar() const { return action == Action::BarMove || action == Action::BarHangLeft || action == Action::BarHangRight; }
  bool IsOnPole() const {
    return action == Action::PoleIdle || action == Action::PoleClimb || action == Action::PoleSlide || action == Action::PoleOnto ||
           action == Action::PoleSit;
  }
  bool IsJumping() const;
  bool IsFalling() const { return action == Action::Fall || action == Action::WallJumpFall || action == Action::CarryFall || action == Action::ThrowInAir; }
  bool CanStandUp(const SolidWorld& world) const;
  float TopSpeed(const VexxSettings& settings) const;

  // The stick at this step
  bool m_isPushed = false;
  float m_strength = 0;    // how far the stick is pushed
  float m_wantedYaw = 0;
  float m_wantedSpeed = 0;

  float m_slideTurn = 0;
  Vector m_ground{0, 1, 0}; // direction away from the ground
  bool m_skidsOutOfSlide = false; // his crouched skid is the one that ends a slide (mode 89 of the original)
  std::optional<Vector> m_walkDirection; // along the ground, of his last step of walking, carrying or pushing; none before the first one
  bool m_isSlippery = false;
  float m_friction = 1;     // of the ground: with less than 1, he needs longer to run, stop and turn
  bool m_isStuck = false;   // between surfaces that are too steep to stand on
  Vector m_edge{};          // to the side, if he stands on the edge of something
  float m_actionTime = 0;
  float m_landingSpeed = 0; // up or down, when he last touched the ground
  float m_fallTime = 0;
  float m_sinceLanding = 1000;
  float m_sinceJumpPressed = 1000;
  float m_sinceAttackPressed = 1000, m_sinceCrouchPressed = 1000;
  std::vector<Vector> m_targets;
  std::optional<float> m_toTarget; // how far he turns before the next slash
  float m_targetAge = 0;
  std::optional<Vector> m_struck;  // the enemy that his first slash has hit
  bool m_isBurning = false;        // his claws
  int m_stabs = 0;                 // since he began with them
  float m_stabTime = 0;            // of this one
  bool m_endsStabs = false;
  float m_attackPause = 1000;      // since the button was pressed, also if that had an effect
  Vector SlashWay() const;
  Action m_cameFrom = Action::Idle; // what he did before
  float CarriedPart(const VexxSettings& settings, float time) const;
  float m_slashSpeed = 0;       // what is left of his speed while he slashes
  std::optional<Clip> m_turn;   // how his feet turn while he stands or skids
  float m_side = 0;             // the stick, to the right
  bool m_fromSlide = false;     // he has jumped or fallen off a slide, and can steer only a little
  bool m_slidesBackwards = false;
  float m_noCarving = 0;        // seconds, after he slid backwards
  float m_slideOffTime = 0, m_slideOffLimit = 0, m_slideAirTime = 0;
  bool m_lostGlide = false;
  std::optional<Taken> m_taken;
  bool m_isTarget = true;
  bool m_isFrozenDeath = false;
  Vector m_sneakWall{};         // the direction away from the wall behind him
  bool m_turnsWhileLooking = false;
  bool m_isInGame = false;      // the last blow was one of a small game, and there he cannot jump out of it as soon
  std::optional<float> m_dash;  // his speed when he began to dash into an uppercut
  bool m_wasReleased = false;   // the attack button, while he charges
  bool m_mayKick = true, m_mayBlast = true; // once in each jump
  bool m_landedSoftly = false;
  bool m_isSeated = false;
  std::optional<Clip> m_seat; // how he sits, or will sit in a moment
  std::optional<Clip> m_balance; // instead of standing as usual
  std::optional<Clip> m_twitch; // a small movement while he stands
  float m_untilTwitch = -1;     // seconds until the next one; below 0: not chosen yet
  float m_twitchTime = 0;       // since it began
  bool m_mayTwitch = true;
  int m_world = 0;
  std::minstd_rand m_random;
  bool m_crouchHeld = false;
  bool m_afterLongJump = false; // he falls, or skids after landing, at the end of a long jump
  float m_downSpeed = 0;        // his speed downwards after the last step, with which he goes on over an edge
  bool m_ranOffEdge = false;    // he falls without having jumped or attacked in the air. As in AttemptAirJump, fire that he throws does not count
  Vector m_realVelocity{};      // how he really moved in the last step
  std::optional<Hit> m_wall;    // that he touched in this step
  int m_stepsWithoutWall = 0;
  Vector m_wallNormal{};        // away from the wall that he holds on to, without its slope
  Vector m_wallForward{};       // where he looked when he grabbed it
  LedgeHands m_hands;
  Vector m_belowHands{};        // from the middle of his hands to him, if he looks towards smaller z
  float m_grabDelay = 0;        // how long he cannot grab a ledge
  WallHands m_wallHands;
  int m_movingHand = -1;        // on a wall or a bar: 0 is the left one, -1 none
  float m_climbDelay = 0;       // how long he cannot grab a wall to climb it
  float m_clipStart = 0;
  Vector m_leap{};              // the speed with which his leap along the wall starts
  float m_leapTime = 0;         // how long he still looks for the wall
  Vector m_keptSpeed{};         // that of the wall which he left in a leap or jump, if it moves
  bool m_jumpedOffClimb = false; // his wall jump began on a wall that he can climb, and he may steer back to it
  int m_leapSide = 0;           // -1 to the left, 1 to the right, 0 up or down
  std::array<Vector, 2> m_barHands{}, m_barProbes{}; // where they hold on to the bar, and the places below it from which they feel for it
  std::size_t m_bar = 0;        // the object that it belongs to
  std::uint32_t m_barTypes = 0, m_wallTypes = 0; // Hit::types; that of the last wall that he touched
  float m_barDelay = 0;         // how long he cannot grab a bar
  float m_barLost = 0, m_barBlocked = 0; // how long his hand found no hold, and he could not move
  Pole m_pole{};
  std::size_t m_poleNumber = 0; // in SolidWorld::Poles()
  float m_poleHands = 0;        // their height, from the middle of the pole
  bool m_poleLeft = true;       // his left hand is the upper one
  bool m_landsOnPole = false;   // he has just arrived on its top from above
  float m_poleDelay = 0;        // how long he cannot grab a pole
  float m_attackDelay = 0; // no attack in the air for so long: he has just let go of a wall or bars with that button
  bool m_barKeepsYaw = false;   // he came from a wall
  float m_pullUpStart = 0;      // his height then
  Vector m_pullUpWay{};         // how far the animation has carried him since
  Vector m_hungAt{};            // where he hung before
  float m_pullUpPart = 0;       // how much of it is done, from 0 to 1
  float m_pullUpHeight = 0;     // how much higher he is at the end
  Vector m_pullUpEnd{};         // where he stands then; only x and z
  float m_pushBackTime = 0;     // how long he still moves backward, out from under something low
  float m_fallHeight = 0; // where he began to fall to his death
  float m_swimForce = 0, m_lastSwimForce = 0; // the second one: a step earlier
  float m_turnLeft = 0; // m_yawStep: how far he still turns, while he stands or is at the surface
  float m_pushedFor = 0; // how long the stick wants him to go while he stands
  std::array<Stroke, 5> m_strokes{};          // at the surface, their forces add up
  float m_sinceStroke = 1000;
  bool m_swimHeld = false;
  float m_bobAngle = 0;
  float m_airTime = 0;          // under water, since he dived or was last hurt
  bool m_airStands = false;     // the clock does not go on
  float m_airWhole = 0;         // the time that a link has set, or 0
  int m_airHits = 0;            // how often he was hurt because he had no air
  float m_unhurtable = 0;       // seconds
  bool m_isGuarded = false;     // by the fight with the first Sumo
  bool m_isProtected = false;   // by a link
  float m_glideSpeed = 0;       // forward
  Vector m_push{};              // speed, for the time m_pushTime
  float m_pushTime = 0;
  float m_pushSlows = 0;        // how much speed it loses each second
  RegionPush m_regionPush;
  float m_sincePush = 1000; // seconds
  Vector m_drift{}; // how far a region moves him in this step, without changing his speed
  Vector m_shove{}; // the way that he has not gone yet, see Shove
  float m_lockedFor = 0; // seconds in which he cannot steer in the air; -1: until he lands
  int m_stepsSinceLock = 2; // what he touches in the step of the lock does not end it (m_touchFrame of the original)
  float m_airControl = 1; // how much of his steering in the air he has
  // The speed that the stick asked for when he last walked: below 1.5 the original calls it SNEAK, below 3 WALK, below 4.5 JOG, else RUN.
  float m_gaitSpeed = 0;
  bool m_isBounce = false;      // his jump began on the head of a creature
  std::array<float, 25> m_speeds{};
  std::size_t m_nextSpeed = 0;
};

} // namespace vexxed
