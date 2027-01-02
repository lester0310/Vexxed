// Vexx and the camera that follows him, at the speed of the game: it calculates 60 steps a second, however often
// the picture is drawn.
#pragma once

#include "collision/solid_world.hpp"
#include "files/performance.hpp"
#include "player/look_around.hpp"
#include "player/stopped_buttons.hpp"
#include "player/vexx.hpp"
#include "video/follow_camera.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace vexxed {

class Play {
public:
  // `position`: that of his start in the level; `yaw` in radians. `lowest`: below it, he starts again.
  Play(const Vector& position, float yaw, float lowest);

  void Update(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls,
              const FollowControls& camera, float seconds);
  void Restart();
  // What creatures do to him. See the class Vexx.
  void Hurt(const VexxSettings& settings, const Vector& source, float damage, const std::optional<Vector>& thrown = std::nullopt);
  void Knock(const VexxSettings& settings, const Vector& source, const std::optional<Vector>& thrown);
  void ClearHitStun() { m_vexx.ClearHitStun(); }
  void Bounce(const VexxSettings& settings, bool isHigh);
  void Shock();
  void HangAt(const Vector& place, Vexx::Grip grip = Vexx::Grip::Hangs);
  void Face(float yaw) { m_vexx.yaw = yaw; }
  void Guard(bool isGuarded) { m_vexx.Guard(isGuarded); } // nothing hurts him
  void SetInvincible(bool on) { m_vexx.isInvincible = on; }
  void SetShockAlwaysHurts(bool on) { m_vexx.shockAlwaysHurts = on; }
  void SetFlying(bool on) { m_vexx.SetFlying(on); }
  bool IsFlying() const { return m_vexx.IsFlying(); }
  void Stop(bool isStopped) { m_isStopped = isStopped; }  // the stick and the buttons do nothing, but he falls and flies on
  void StopButtons(bool areStopped) { m_buttons.Stop(areStopped); } // but the stick moves him, and the screen shows them as usual
  bool AreButtonsStopped() const { return m_buttons.AreStopped(); }
  void DropFromLedge() { m_vexx.DropFromLedge(); }
  void Kill(const VexxSettings& settings);
  void Lose(); // a round of a small game
  void HoldAfterRound();
  void SetHealth(float health) { m_vexx.health = health; }
  void Celebrate();
  void SetTargets(std::vector<Vector> places) { m_vexx.SetTargets(std::move(places)); }
  bool Ignite();
  void SetBurning(bool isBurning) { m_vexx.SetBurning(isBurning); }
  void Lift();
  // The player looks around over his shoulder, or ends that. He must stand still, or lie on the water.
  void ToggleLook();
  void TurnCameraBehind() { m_turnsBehind = true; } // with the next step
  bool IsLooking() const { return m_look.IsOn(); }
  void LoseBurden() { m_vexx.LoseBurden(); }
  void HasStruck(const Vector& enemy) { m_vexx.HasStruck(enemy); }
  void JumpHigh(const VexxSettings& settings);
  void Jump(const VexxSettings& settings);
  void Balance(int side) { m_vexx.Balance(side); }
  void Throw(const Vector& speed);
  void FakeRun(bool runs);
  void Idle();
  void Fall();
  // From now on he does what was recorded, to its end; nothing: he is free again.
  void Perform(std::optional<Performance> performance);
  bool IsPerforming() const { return m_performance.has_value(); }
  void Pose(std::string_view mode);
  void Protect(bool isProtected) { m_vexx.Protect(isProtected); }
  void ChangePower(std::string_view mode);
  bool TakeLostGlide() { return m_vexx.TakeLostGlide(); }
  std::optional<Vexx::Taken> TakeDamaged() { return m_vexx.TakeDamaged(); }
  void SetTarget(bool isTarget) { m_vexx.SetTarget(isTarget); }
  void SetMaxSpeed(float speed) { m_vexx.maxSpeed = speed; }
  void LetTwitch(bool on) { m_vexx.LetTwitch(on); }
  void SetWorld(int world) { m_vexx.SetWorld(world); }
  bool Harm(const VexxSettings& settings, const Vector& source, float damage, HarmKind kind, const std::function<float()>& chance);
  // The level holds him until the next Update is over: whatever he does, he stays at his place.
  void Stay() { m_stays = true; }
  void Sit(std::string_view mode) { m_vexx.Sit(mode); }
  void StaySeated() { m_sits = true; } // until the next Update is over
  void PassThrough() { m_passes = true; } // the same: nothing is solid for him
  // A small game drops him back into its arena: until he lands he cannot steer, does not drift, and nothing hurts him
  // (CTakeAwayUserControlAI of CNoControlWhileFallingBehavior, which CMiniGameReferee::TakeAwayControlWhileFalling starts).
  void DropIn();
  bool DropsIn() const { return m_dropsIn; }
  void Float() { m_floats = true; }       // the same: nothing pulls him down (a link took the setting 4 from him)
  void TurnHead(bool looks) { m_looksAround = looks; } // the setting 0x2000000: he turns his head to what is interesting
  bool LooksAround() const { return m_looksAround; }
  // With his last life he does not come back to his start.
  void SetLastLife(bool isLast) { m_isLastLife = isLast; }
  // Whether he has died since the last call. Then he is already back at his start.
  bool TakeDeath() { return std::exchange(m_hasDied, false); }
  void Push(const Vector& speed) { m_vexx.Push(speed); }
  void BounceBack(const std::optional<Vector>& from) { m_vexx.BounceBack(from); }
  void ChangeAir(int change, float seconds) { m_vexx.ChangeAir(change, seconds); }
  void LockAirControl(float seconds) { m_vexx.LockAirControl(seconds); }
  void Touch() { m_vexx.Touch(); }
  // Something holds him, or lets him go. Then he is slow, until he has turned the stick often enough.
  void Hold(bool isHeld);
  void HoldInHands(bool isHeld); // the same by hands, which do not make him slow
  void Freeze(bool isFrozen) { m_isFrozen = isFrozen; } // he does not move at all, not even his animation: a ball of ice has hit him
  bool IsHeld() const { return m_isHeld; }
  bool BreaksFree() const { return m_breaksFree; } // in the last Update
  float TimeScale() const { return m_timeScale; }  // of the last Update
  // From 1 to 0, how much still holds him; empty: nothing does
  std::optional<float> HeldPart(const VexxSettings& settings) const { return m_isHeld || m_isInHands ? std::optional(1 - m_struggle / settings.breakValue) : std::nullopt; }
  // The ground under him, or what he holds on to, has moved like this, and takes him along, and the camera too.
  // What he stands on or holds on to has moved. `world`, for the ground: a wall in the way keeps him back, as it does a passenger of
  // the original (CActor::Move); `carrier` is the object that carries him, which is not in his way.
  void Carry(const Matrix& change, const SolidWorld* world = nullptr, std::size_t carrier = SolidWorld::kNone);
  bool Shove(const SolidWorld& world, const Vector& way); // Vexx::Shove
  void EndShove() { m_vexx.EndShove(); }
  void TakeAlong(const Matrix& turn); // CActor::Turn of something heavy: MoveTo, so no wall stops it
  void SetPushes(std::function<RegionPush(const Vector&)> at) { m_pushAt = std::move(at); } // wind and currents, for all steps from now on

  // The camera of a scene looks in this direction, measured like Vexx::yaw. While it is there, the stick follows what the player sees.
  void SetSceneYaw(const std::optional<float>& yaw) { m_sceneYaw = yaw; }
  float SteeringYaw() const { return m_steerYaw ? *m_steerYaw : m_sceneYaw.value_or(m_camera.Yaw()); }
  void SteerBy(const std::optional<float>& yaw) { m_steerYaw = yaw; } // only to compare him with the original game, see state_trace.hpp
  // Links let the camera follow something else (0x20 of the event "Camera"), or stay where it looks now (0x40). Nothing: Vexx
  void SetFocus(const std::optional<Vector>& place) { m_focus = place, m_followsNobody = false; }
  void StopFollowing() { m_focus = m_vexx.CameraTarget(), m_followsNobody = true; }
  bool FollowsNobody() const { return m_followsNobody; }
  FollowCamera& Camera() { return m_camera; } // for the wishes of links

  // Links forbid him to do something, and allow it again (the event "jcnstr"). In both, bit 0 stands for everything that the other one does
  // not name, and the others for his actions: 1 << (1 + number).
  enum class Deed { Jump = 0, Attack = 1, Crouch = 7, Claws = 13 }; // those that the port asks for
  void Allow(std::uint32_t allowed, std::uint32_t forbidden);
  bool May(Deed deed) const { return (m_allowed >> static_cast<int>(deed) & 1) != 0; }

  // Links put him somewhere, or turn him (`yaw` in radians). Far away, the camera begins anew behind him.
  void Put(const Vector& position, float yaw);
  // He came through a rift, as he was in another level before: `through` leads from there to here. See FollowCamera::GoThrough
  void GoThrough(const Play& before, const Matrix& through, const Vector& middle, const Vector& front);
  // He comes back from another level to this one, which has waited, and stands there.
  void ComeBack(const Play& before, const Vector& position, float yaw);
  void SetSpeed(const Vector& speed) { m_vexx.velocity = speed; }
  void SetLinkSpeed(const Vector& speed) { m_vexx.SetLinkSpeed(speed); } // what a link has changed, see Vexx::LinkSpeed

  // What he began to do in the last Update, in order. There can be several, or none.
  struct Change {
    Vexx::Action from, to;
    bool onGround; // after it
  };
  const std::vector<Change>& Changes() const { return m_changes; }

  const Vexx& Get() const { return m_vexx; }
  // Where walls leave the camera no room, it would show him from inside.
  bool IsCameraInside() const;
  // What to show now: between the last two steps, so that he moves smoothly
  Matrix Place() const;  // of his model, which stands on height 0
  Matrix View() const;   // from the level to the camera

private:
  struct Moment {
    Vector position{}, eye{}, lookAt{};
    float yaw = 0, lean = 0, bank = 0;
  };
  Moment Now() const;
  Moment Between() const;

  Vector m_start;
  float m_startYaw, m_lowest;
  Vexx m_vexx;
  FollowCamera m_camera;
  LookAround m_look;
  bool m_turnsBehind = false;
  std::function<RegionPush(const Vector&)> m_pushAt;
  bool m_followsNobody = false; // `m_focus` is only where he was
  std::optional<Vector> m_focus;
  std::optional<float> m_sceneYaw, m_steerYaw;
  std::vector<Change> m_changes, m_changesBetween; // the second ones: not in an Update
  Moment m_last;
  float m_waiting = 0; // time that is less than a step
  float m_seconds = 0; // that the last Update took
  Vector m_carried{};  // the way that he was carried since then
  bool m_hasDied = false;
  StoppedButtons m_buttons;
  bool m_attack = false, m_jump = false; // pressed, but there was no step yet
  void Struggle(const VexxSettings& settings, const VexxControls& controls, float seconds);
  bool m_isFrozen = false, m_isHeld = false, m_isInHands = false, m_isStopped = false, m_breaksFree = false, m_stays = false, m_sits = false, m_isSeated = false, m_passes = false, m_floats = false, m_dropsIn = false, m_looksAround = true, m_isLastLife = false, m_isOver = false;
  static constexpr std::uint32_t kEverything = 0x7FFFFFFF;
  std::uint32_t m_allowed = kEverything;
  float m_struggle = 0, m_sinceTurn = 0, m_timeScale = 1;
  std::optional<Performance> m_performance;
  float m_performed = 0; // seconds
  void StepPerformance();
  Vector m_stick{}; // where he pushed it last
  float m_degreesRight = 0, m_degreesUp = 0;
};

Matrix PlaceOf(const Vexx& vexx); // of the model, as Play::Place, for somebody whom no player moves

} // namespace vexxed
