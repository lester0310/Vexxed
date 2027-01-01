// The camera that follows Vexx through a level.
//
// The rules follow CFreeFollowCameraBehavior in FreeFollowCameraBehavior.cpp of Vexx Decompiled. One thing is
// different: when a wall is between them, this camera moves in front of the wall at once. If it gets too close
// to him, it rises and goes to a side with more room. The game goes around first and may lose sight of him. Only the calculation, so that it can be tested without a window.
#pragma once

#include "collision/solid_world.hpp"
#include "files/matrix.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace vexxed {

struct FollowControls {
  float turnRight = 0, turnUp = 0;       // from -1 to 1, as long as a key or stick is held
  float degreesRight = 0, degreesUp = 0; // at once, from the mouse
};

class FollowCamera {
public:
  static constexpr float kFieldOfView = 60; // degrees from the top to the bottom of the picture
  static constexpr float kDistance = 4;      // from the target, if nothing is in the way and no link asks for another one
  // What links ask for instead of a number, to have the usual one
  static constexpr float kUsual = -1;

  // Closer than the first distance, it moves away fast; between the second and the third it stays; farther than the last, it follows fast.
  using Distances = std::array<float, 4>;
  static constexpr Distances kDistances = {3.2f, kDistance, kDistance, 6};

  Vector eye{};
  Vector lookAt{};

  // Wishes of links (the event "Camera"). They stay when the camera begins anew.
  void SetDistances(const Distances& distances);
  // How high it is above the target: the middle of the two
  void SetHeights(float below, float above) { m_wishes.below = below, m_wishes.above = above; }
  // It stays this much farther away than usual, because there are enemies.
  void SetMargin(float margin) { m_wishes.margin = margin; }
  // It tries to show this object, too, as long as it is less than 10 away: it looks between it and the target, and goes back.
  // `isPersistent`: true for link-kept objects so ReleaseAll() (battle cam end) keeps them.
  void Keep(std::size_t object, const Vector& position, bool isPulled, bool isPersistent = false);
  void Release(std::size_t object);
  // CFreeFollowCameraBehavior::RemoveAllActorsToKeepInView / CJinxedCamera::RemoveAllActorsToKeepInView
  void ReleaseAll();
  // CBlendedCamera::DoNextLookAtPosition: slows look-at changes briefly, when something pushes him. Not on slopes: the picture jumps when it ends.
  void SoftLookAt(float seconds = 0.07f) { m_softLookAtTime = std::max(m_softLookAtTime, seconds); }
  // CBlendedCamera::NormalizedScreenCoordinates: x in [0, 1] from center to horizontal edge, y in [-1, 1] from bottom to top.
  std::array<float, 2> NormalizedScreenCoordinates(const Vector& point, float aspect = 4.0f / 3.0f, float partX = 1.0f, float partY = 1.0f) const;
  // Tells where the kept objects are now. `find` gives a place for a number.
  template <typename Find> void MoveKept(const Find& find) {
    for (Kept& one : m_wishes.kept)
      if (!one.isEnding)
        one.position = find(one.object);
  }
  // It stands still, and only turns to the target.
  void Stand(bool stands) { m_wishes.stands = stands; }
  bool Stands() const { return m_wishes.stands; }
  // It turns until it is behind something that looks into this direction, unless a wall stops it or the player turns it.
  void TurnBehind(float yaw) { m_wantedYaw = yaw; }
  // It looks this much higher than usual, and goes there quickly; nothing: as usual.
  void LookHigher(const std::optional<float>& height) { m_higher = height; }
  // It stays right behind the target, as under water: `offset` from it, seen from behind. The player can turn it by so many degrees.
  struct Place {
    Vector offset{0, 0, kDistance};
    float blend = 0.1f, mostTurn = 90, mostHeight = 1;
  };
  void StayBehind(const std::optional<Place>& place) { m_wishes.behind = place; }
  bool StaysBehind() const { return m_wishes.behind.has_value(); }
  void TakeWishes(const FollowCamera& other) { m_wishes = other.m_wishes; }

  // Goes behind something that looks into this direction (radians, like Vexx::yaw).
  void Start(const Vector& target, float yaw);

  // How the target walks in this step. `slope`: 1 goes up a slope of 45 degrees, -1 goes down one. `rise`: how much higher it is than before.
  // `pace`: from 0 to 1, how fast it goes. The camera then rises and sinks with it. ManageCamera and UpdateCameraTrackingYCoordinate
  void Walks(bool isOnGround, float slope = 0, float rise = 0, float pace = 0) { m_isOnGround = isOnGround, m_slope = slope, m_rise = rise, m_pace = pace; }

  // One step of the game, a sixtieth of a second. `velocity`: that of the target. `ahead`: only under water or with StayBehind, where
  // it looks. Then the camera stays right behind it, also if it goes up or down.
  // `isAtSurface`: it floats on water, and the camera must stay above that.
  // `ends`: it climbs over an edge from the first to the second place. The camera does not come closer because of the edge
  // as long as it sees one of them.
  // `wallYaw`: it climbs a wall, and looks at it in this direction. The camera goes behind it, and up and down with it.
  void Step(const SolidWorld& world, const Vector& target, const Vector& velocity, const FollowControls& controls,
            const std::optional<Vector>& ahead = {}, bool isAtSurface = false,
            const std::optional<std::array<Vector, 2>>& ends = {}, const std::optional<float>& wallYaw = {});

  // A scene has let go of the camera here, and it goes on from there.
  void GoOnFrom(const Vector& place);

  // The ground carries the target, and the camera goes with it at once: ManageCamera in PlayerObject.cpp. Otherwise a
  // platform would drag it to his side, and it would be under the floor of a fast lift.
  void Carry(const Vector& movement);

  // The target has gone through a rift into another level, and the camera follows: `through` leads there. The rift is at `middle`, the place of its object,
  // and `front` (length 1) is where the target came out. Walls behind the rift do not stop the camera on its way.
  void GoThrough(const Matrix& through, const Vector& middle, const Vector& front);

  // CThirdPersonCamera::ActorCrossedPortal & SetPositionWhenFocusActorThroughPortal:
  // When the focus actor crosses a portal, the camera waits/moves to 5 m in front (0.7 s), flies to 0.4 m (0.6 s),
  // then crosses via GoThrough. If the focus actor crosses back before the camera crosses, cancels and calls FocusActorJustCameBackThroughPortal().
  // Non-focus actors are ignored.
  void ActorCrossedPortal(bool isFocusActor, const Vector& portalMiddle, const Vector& portalFront,
                          const Matrix& through, const Vector& exitMiddle, const Vector& exitFront);
  // CJinxedCamera::FocusActorJustCameBackThroughPortal: resets follow coordinates in place without crossing.
  void FocusActorJustCameBackThroughPortal();
  bool IsApproachingPortal() const { return m_portalApproach.has_value(); }

  // The direction in which it looks, like Vexx::yaw
  float Yaw() const;

private:
  struct Kept {
    std::size_t object;
    Vector position;
    bool isPulled;
    bool isPersistent = false; // m_isKept: preserved by ReleaseAll()
    bool isEnding = false; // goes when the weight is nearly 0
    float weight = 0;
  };
  struct Wishes {
    Distances distances = kDistances;
    float below = kUsual, above = kUsual, margin = 0;
    std::vector<Kept> kept;
    bool stands = false;
    std::optional<Place> behind;
  };
  void FollowWishes(const Vector& target, bool isAtSurface);
  float Wanted() const { return m_distances[1] + m_extra + m_margin; } // the distance from the target

  float TurnToWanted(const SolidWorld& world, const Vector& target);
  Vector AwayFromWalls(const SolidWorld& world, const Vector& target, const Vector& velocity, const Vector& place) const;
  Vector PlaceBehind(const Vector& target, const Vector& ahead, const Place& place, const FollowControls& controls);
  void StayInFrontOfWalls(const SolidWorld& world, const Vector& target, const FollowControls& controls,
                          const std::optional<std::array<Vector, 2>>& ends, const std::optional<float>& wallYaw);

  void GoBehindClimber(const SolidWorld& world, const Vector& target, float yaw, const FollowControls& controls);
  Vector StepSpringEye(const SolidWorld& world, const Vector& wanted, bool matchSpeed);
  Vector StepLookAt(const Vector& wanted);
  void StepPortalApproach(const Vector& target);

  struct Rift {
    Vector middle, front;
  };
  struct PortalApproach { // CThirdPersonCamera::SetPositionWhenFocusActorThroughPortal (0.7 s + 0.6 s)
    Vector portalMiddle, portalFront;
    Matrix through;
    Vector exitMiddle, exitFront;
    int state = 0;
    float stateTime = 0;
  };
  Wishes m_wishes;
  Distances m_distances = kDistances; // now: it goes to the wishes little by little
  float m_margin = 0, m_middle = 1;   // the same; `m_middle`: how high above the target
  Vector m_shared{};            // from him to the middle between him and what counts as much as he: a heart that he takes
  Vector m_look{}, m_pull{};    // where it would look without kept objects, and what they add
  float m_pullWeight = 0, m_extra = 0; // `m_extra`: how much farther away it is because of them
  std::optional<Rift> m_rift;   // that it still has to go through
  std::optional<PortalApproach> m_portalApproach;
  struct Settling { // on its way to a place beside the rift
    Vector from, to;
    float time = 0; // seconds
  };
  std::optional<Settling> m_settling;
  Vector m_place{};             // where it would be without walls
  Vector m_springEye{};         // spring-smoothed eye position (CBlendedCamera::DoNextPosition)
  Vector m_eyeVelocity{};       // spring velocity
  Vector m_lastSpringTarget{};  // for speed-matching mode when the player turns the camera
  std::array<Vector, 3> m_lookSteps{}; // CBlendedCamera::AverageRecentLookAtMovements
  std::size_t m_lookStep = 0;
  Vector m_lastLookWanted{};
  float m_softLookAtTime = 0;   // CBlendedCamera::m_softLookAtTime
  float m_room = kDistance;     // how far from the target the walls let it be
  float m_turnSpeed = 0;
  std::optional<float> m_wantedYaw; // see TurnBehind
  float m_verticalSpeed = 0;        // of the target, one step ago
  float m_height = 0;           // how much higher or lower the player wants it
  float m_underWaterTurn = 0, m_underWaterHeight = 0; // how far the player has moved it there
  float m_side = 1;             // to which side it last went around a wall
  float m_lift = 0;             // how much higher it is because it has no room behind him
  float m_heightBlend = 0.003f;
  float m_lookBlend = 0.05f;
  float m_wantedLookBlend = 0.05f; // what m_lookBlend goes to (CFreeFollowCameraBehavior: the desired blend)
  float m_lookTime = 0;         // how long it still looks up or down quickly
  Vector m_ahead{};             // looks a little to where the target goes
  float m_lookOffset = 0;
  bool m_isOnGround = false;    // see Walks
  float m_slope = 0, m_rise = 0, m_pace = 0;
  float m_overHim = 0;          // it looks a little over him while he stands or walks
  float m_drift = 0;            // how much it rises or sinks in each step because of a slope
  std::optional<float> m_higher;
  float m_sinceTurned = 1000;   // how long ago the player last moved it, in seconds
};

// From the level to a camera at `eye`
Matrix LookFrom(const Vector& eye, const Vector& lookAt);

} // namespace vexxed
