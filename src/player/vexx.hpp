// How Vexx moves: he stands, crouches, walks, runs, jumps, also from wall to wall, hangs on ledges, falls, lands and
// slides on the solid surfaces of a level.
//
// The rules follow the files of CPlayerObject and basic_physics.cpp of Vexx Decompiled; vexx.cpp names the
// functions. Only the calculation, so that it can be tested without a window.
#pragma once

#include "collision/solid_world.hpp"
#include "files/vector.hpp"
#include "player/ledge_hands.hpp"
#include "player/vexx_settings.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace vexxed {

struct VexxControls {
  float right = 0, forward = 0; // the stick, from -1 to 1, as the player sees it
  bool jump = false;            // pressed just now
  bool jumpHeld = false;
  bool crouchHeld = false;
};

class Vexx {
public:
  // The game calculates this many times a second.
  static constexpr float kStep = 1.0f / 60;
  // His position is in the middle of his body. The ground is this much lower.
  static constexpr float kSole = 0.62f;

  enum class Action {
    Idle, Move, Skid, Crouch, CrouchedSkid, Jump, DoubleJump, LongJump, HighJump, WallGrab, WallJump, WallJumpFall,
    LedgeHang, ShimmyLeft, ShimmyRight, PullUp, Fall, LandHard, LandSplat, Slide
  };

  Vector position{};
  Vector velocity{};
  float yaw = 0; // radians around the vertical axis: 0 looks towards smaller z, a quarter turn towards smaller x
  float lean = 0; // radians; less than 0 is forward, like the wall that he holds on to
  Action action = Action::Fall;
  bool onGround = false;
  std::uint32_t groundTypes = 0; // what the ground is made of on which he stands, or stood last: Hit::types
  float averageSpeed = 0; // over the last 25 steps; decides between sneaking, walking and running

  // `cameraYaw`: the direction in which the camera looks, measured like `yaw`
  void Step(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls, float cameraYaw);

  // Where his hands hold on to a ledge, or nothing
  const LedgeHands* Hands() const { return IsHanging() ? &m_hands : nullptr; }

  // What he looks like at this moment
  Clip CurrentClip(const VexxSettings& settings) const;

  Vector Forward() const;
  float HorizontalSpeed() const;

private:
  struct BodyHit : Hit {
    bool isFoot;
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
  void ControlInAir(const VexxSettings& settings);
  void TurnInWallJump(const VexxSettings& settings);
  bool TryToGrab(const VexxSettings& settings, const SolidWorld& world, const Vector& before, float upSpeed);
  bool MayGrabWalls(const VexxSettings& settings, float upSpeed) const;
  bool CanGrabWall(const VexxSettings& settings, const SolidWorld& world, const Hit& hit) const;
  void GrabWall(const Hit& hit);
  bool TryToGrabLedge(const SolidWorld& world, const Hit& hit);
  bool CanStandAt(const SolidWorld& world, const Vector& place) const;
  bool CanPullUp(const SolidWorld& world) const;
  void PressJumpAtLedge(const SolidWorld& world, const VexxControls& controls);
  void Hang(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls);
  void MoveHand(const VexxSettings& settings, const SolidWorld& world);
  void FollowHands(const SolidWorld& world);
  void LetGo(float back, float up);
  void PullUp(const VexxSettings& settings);

  bool StandsOnSlide() const;
  bool IsCrouched() const { return action == Action::Crouch || action == Action::CrouchedSkid; }
  bool IsHanging() const { return action == Action::LedgeHang || action == Action::ShimmyLeft || action == Action::ShimmyRight; }
  bool IsJumping() const;
  bool IsFalling() const { return action == Action::Fall || action == Action::WallJumpFall; }
  bool CanStandUp(const SolidWorld& world) const;
  float TopSpeed(const VexxSettings& settings) const;

  // The stick at this step
  bool m_isPushed = false;
  float m_strength = 0;    // how far the stick is pushed
  float m_wantedYaw = 0;
  float m_wantedSpeed = 0;

  Vector m_ground{0, 1, 0}; // direction away from the ground
  bool m_isSlippery = false;
  float m_friction = 1;     // of the ground: with less than 1, he needs longer to run, stop and turn
  bool m_isStuck = false;   // between surfaces that are too steep to stand on
  Vector m_edge{};          // to the side, if he stands on the edge of something
  float m_actionTime = 0;
  float m_fallTime = 0;
  float m_sinceLanding = 1000;
  float m_sinceJumpPressed = 1000;
  bool m_landedSoftly = false;
  bool m_crouchHeld = false;
  bool m_afterLongJump = false; // he falls, or skids after landing, at the end of a long jump
  bool m_ranOffEdge = false;    // he falls without having jumped
  Vector m_realVelocity{};      // how he really moved in the last step
  std::optional<Hit> m_wall;    // that he touched in this step
  int m_stepsWithoutWall = 0;
  Vector m_wallNormal{};        // away from the wall that he holds on to, without its slope
  Vector m_wallForward{};       // where he looked when he grabbed it
  LedgeHands m_hands;
  Vector m_belowHands{};        // from the middle of his hands to him, if he looks towards smaller z
  float m_grabDelay = 0;        // how long he cannot grab a ledge
  float m_pullUpStart = 0;      // his height then
  float m_pushBackTime = 0;     // how long he still moves backward, out from under something low
  std::array<float, 25> m_speeds{};
  std::size_t m_nextSpeed = 0;
};

} // namespace vexxed
