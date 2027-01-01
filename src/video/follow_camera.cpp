#include "follow_camera.hpp"

#include "game/camera_spring.hpp"

#include "video/flying_camera.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

using namespace vector_math;

constexpr float kPi = 3.14159265f;
constexpr float kRadians = kPi / 180;
constexpr float kStep = 1.0f / 60;
constexpr float kFastest = 0.5f; // part of the way in one step
constexpr float kChange = 0.1f;  // of the way to other distances and heights in one step

float Blend(float from, float to, float amount) { return from + (to - from) * amount; }
float Line(float x0, float y0, float x1, float y1, float x) { return y0 + (y1 - y0) * std::clamp((x - x0) / (x1 - x0), 0.0f, 1.0f); }

// CalculatePosBlendFromActorCameraDistance
float FollowSpeed(const FollowCamera::Distances& distances, float distance) {
  if (distance < distances[0])
    return 1;
  if (distance < distances[1])
    return Line(distances[0], kFastest, distances[1], 0, distance);
  if (distance < distances[2])
    return 0;
  return distance < distances[3] ? Line(distances[2], 0, distances[3], kFastest, distance) : kFastest;
}

// DesiredPositionVerticalBlendSpeed. `above`: how much higher than the target the camera is. It must not stay below the
// surface of the water.
float HeightSpeed(float above, bool isTooClose, bool isMoving, bool isPlayer, bool isAtSurface) {
  constexpr float kSlow = 0.003f;
  if (isPlayer || isTooClose)
    return 0.1f;
  if (!isMoving)
    return kSlow;
  return above > 0 ? Line(0, kSlow, 4, 0.05f, above) : Line(isAtSurface ? 0.0f : -2.0f, kSlow, -3, 0.8f, above);
}

// Turns something around the vertical axis.
Vector Turn(const Vector& v, float angle) {
  const float s = std::sin(angle), c = std::cos(angle);
  return {c * v[0] + s * v[2], v[1], c * v[2] - s * v[0]};
}

// DesiredLookAtYCoordinateOffset: it looks up when he shoots up, and down when he falls.
float LookOffset(float fallSpeed) {
  if (fallSpeed > 10)
    return std::min((fallSpeed - 10) / 10, 1.0f);
  return fallSpeed < -13 ? -5 * std::min((-13 - fallSpeed) / 7, 1.0f) : 0;
}

// DesiredYCoordinate. At the surface: WaterSurfaceIdleSetup in PlayerObject.cpp
float Middle(float below, float above, bool isAtSurface) {
  const float usualBelow = isAtSurface ? 1.0f : 0.0f;
  constexpr float kUsualAbove = 2;
  return ((below == FollowCamera::kUsual ? usualBelow : below) + (above == FollowCamera::kUsual ? kUsualAbove : above)) / 2;
}

// CFreeFollowCameraBehavior::HandleCollisionToActor: slides camera movement along blocking walls.
Vector SlideMove(const SolidWorld& world, const Vector& from, const Vector& move, float radius) {
  const auto hit = world.FindHit(from, move, radius);
  if (!hit)
    return from + move;
  const Vector contact = from + move * hit->fraction + hit->surface * 0.002f;
  const Vector remaining = move * (1 - hit->fraction);
  const Vector slide = remaining - hit->surface * Dot(remaining, hit->surface);
  if (Dot(slide, move) < 0 || Length(slide) < 1e-4f)
    return from + move * hit->fraction;
  const auto nextHit = world.FindHit(contact, slide, radius);
  return contact + slide * (nextHit ? nextHit->fraction : 1.0f);
}

} // namespace

void FollowCamera::Start(const Vector& target, float yaw) {
  Wishes wishes = std::move(m_wishes);
  *this = {};
  m_wishes = std::move(wishes);
  m_distances = m_wishes.distances;
  m_middle = Middle(m_wishes.below, m_wishes.above, false);
  const float distance = m_room = Wanted();
  eye = target + Vector{std::sin(yaw) * distance, m_middle, std::cos(yaw) * distance};
  lookAt = m_look = m_lastLookWanted = target;
  m_place = m_springEye = m_lastSpringTarget = eye;
}

void FollowCamera::SetDistances(const Distances& distances) {
  for (std::size_t i = 0; i < distances.size(); ++i)
    m_wishes.distances[i] = distances[i] == kUsual ? kDistances[i] : distances[i];
}

void FollowCamera::Keep(std::size_t object, const Vector& position, bool isPulled, bool isPersistent) {
  auto& kept = m_wishes.kept;
  const auto found = std::find_if(kept.begin(), kept.end(), [&](const Kept& one) { return one.object == object; });
  if (found == kept.end())
    kept.push_back({object, position, isPulled, isPersistent});
  else if (found->isEnding)
    *found = {object, position, found->isPulled, isPersistent || found->isPersistent};
}

void FollowCamera::Release(std::size_t object) {
  for (Kept& one : m_wishes.kept)
    one.isEnding = one.isEnding || one.object == object;
}

void FollowCamera::ReleaseAll() {
  std::erase_if(m_wishes.kept, [](const Kept& one) { return !one.isPersistent; });
}

std::array<float, 2> FollowCamera::NormalizedScreenCoordinates(const Vector& point, float aspect, float partX, float partY) const {
  const Vector local = Transform(LookFrom(eye, lookAt), point);
  const float yFov = kFieldOfView * kRadians;
  const float xFov = 2 * std::atan(std::tan(yFov * 0.5f) * std::max(aspect, 0.1f));
  const float angleX = std::max(xFov * 0.5f * partX, 1e-4f);
  const float angleY = std::max(yFov * 0.5f * partY, 1e-4f);
  const Vector forward{0, 0, -1};
  float nx = 0;
  if (local[0] != 0 || local[2] != 0) {
    const Vector horizontal = Direction({local[0], 0, local[2]}, forward);
    const float angle = std::acos(std::clamp(Dot(forward, horizontal), -1.0f, 1.0f));
    nx = std::fabs(angle) > angleX ? 1.0f : angle / angleX;
  }
  float ny = 0;
  if (local[1] != 0 || local[2] != 0) {
    const Vector vertical = Direction({0, local[1], local[2]}, forward);
    const float angle = std::acos(std::clamp(Dot(forward, vertical), -1.0f, 1.0f));
    ny = angle > angleY ? 1.0f : angle / angleY;
    if (vertical[1] < 0)
      ny = -ny;
  }
  return {nx, ny};
}

// AdvanceRadii, AdvanceVerticalDifferenceRangeExtents, UpdateUserRadius, UpdateActorsToKeepInViewWeights and CalculateActorsToKeepInViewPull
void FollowCamera::FollowWishes(const Vector& target, bool isAtSurface) {
  for (std::size_t i = 0; i < m_distances.size(); ++i)
    m_distances[i] = Blend(m_distances[i], m_wishes.distances[i], kChange);
  m_middle = Blend(m_middle, Middle(m_wishes.below, m_wishes.above, isAtSurface), kChange);
  m_margin = Blend(m_margin, m_wishes.margin, kChange);

  auto& kept = m_wishes.kept;
  constexpr float kNothing = 0.001f;
  std::erase_if(kept, [](const Kept& one) { return one.isEnding && one.weight < kNothing; });
  Vector pull{};
  m_shared = {};
  int pulled = 0;
  for (Kept& one : kept) {
    constexpr float kSeen = 10, kFull = 0.4f * kSeen, kComing = 0.03f, kGoing = 0.1f;
    const Vector way = one.position - target;
    const float weight = one.isEnding ? 0 : one.isPulled ? 1 - std::clamp((Length(way) - kFull) / (kSeen - kFull), 0.0f, 1.0f) : 1;
    one.weight = Blend(one.weight, weight, one.isEnding ? kGoing : kComing);
    if (one.isPulled) {
      pull = pull + way * (one.weight * 0.5f);
      ++pulled;
    } else { // CalculateCurrentDefaultLookatPosition
      m_shared = m_shared + way * (one.weight * 0.5f);
    }
  }
  if (pulled > 1)
    pull = pull * (2 / static_cast<float>(pulled));
  pull[1] *= 0.25f;
  m_pullWeight = Blend(m_pullWeight, kept.empty() ? 0.0f : 1.0f, kChange);
  m_pull = (m_pull + (pull - m_pull) * 0.2f) * m_pullWeight;
  m_extra = Blend(m_extra, kept.empty() ? 0 : Length(m_pull) + 2 * std::fabs(m_pull[1]), kChange);
}

void FollowCamera::Carry(const Vector& movement) {
  if (m_wishes.stands)
    return;
  for (Vector* const position : {&eye, &lookAt, &m_look, &m_place, &m_springEye, &m_lastSpringTarget, &m_lastLookWanted})
    *position = *position + movement;
}

void FollowCamera::GoThrough(const Matrix& through, const Vector& middle, const Vector& front) {
  const bool wasApproaching = m_portalApproach.has_value();
  m_portalApproach.reset();
  for (Vector* const position : {&eye, &lookAt, &m_look, &m_place, &m_springEye, &m_lastSpringTarget, &m_lastLookWanted})
    *position = Transform(through, *position);
  m_ahead = Transform(through, m_ahead) - Transform(through, {});
  m_eyeVelocity = {};
  m_lookSteps = {};
  m_pull = {};
  if (wasApproaching) {
    FocusActorJustCameBackThroughPortal();
    return;
  }
  m_rift = Rift{middle, front};
  // SetupAdjustingForPortalSettlingState in ThirdPersonCamera.cpp. The original draws the side; here it is that where the camera is.
  constexpr float kBeside = 0.7f, kInFront = 0.8f;
  const Vector side = Direction(Cross({0, 1, 0}, front), {1, 0, 0});
  m_settling = Settling{m_place, middle + front * kInFront + side * (Dot(m_place - middle, side) < 0 ? -kBeside : kBeside)};
}

void FollowCamera::ActorCrossedPortal(bool isFocusActor, const Vector& portalMiddle, const Vector& portalFront,
                                      const Matrix& through, const Vector& exitMiddle, const Vector& exitFront) {
  if (!isFocusActor)
    return;
  if (!m_portalApproach) {
    const Vector front = Direction(portalFront, {0, 0, 1});
    if (Dot(eye - portalMiddle, front) <= 0.1f)
      eye = m_place = m_springEye = m_lastSpringTarget = portalMiddle + front * 4.0f;
    m_portalApproach = PortalApproach{portalMiddle, front, through, exitMiddle, Direction(exitFront, {0, 0, 1}), 0, 0};
    m_settling.reset();
    m_rift.reset();
    m_eyeVelocity = {};
  } else {
    m_portalApproach.reset();
    FocusActorJustCameBackThroughPortal();
  }
}

void FollowCamera::FocusActorJustCameBackThroughPortal() {
  m_portalApproach.reset();
  GoOnFrom(eye);
}

// ResetFollowCoordinates
void FollowCamera::GoOnFrom(const Vector& place) {
  if (m_wishes.stands)
    return;
  eye = m_place = m_springEye = m_lastSpringTarget = place;
  m_eyeVelocity = {};
  m_lookSteps = {};
  m_lastLookWanted = lookAt;
  m_room = Length(place - lookAt);
  m_rift.reset();
  m_settling.reset();
}

void FollowCamera::StepPortalApproach(const Vector& target) {
  constexpr float kSlowest = 3.0f;
  auto& approach = *m_portalApproach;
  approach.stateTime += kStep;
  const auto moveBy = [&](Vector& pos, const Vector& offset, float time) {
    const float distance = Length(offset);
    if (distance <= kStep * kSlowest)
      return true;
    pos = pos + offset * (std::max(kSlowest, distance / time) * kStep / distance);
    return false;
  };
  Vector pos = eye;
  if (approach.state == 0) {
    const float time = 0.7f - approach.stateTime;
    Vector goal = approach.portalMiddle + approach.portalFront * 5.0f;
    goal[1] = target[1] + 1.0f;
    if (time <= 0.001f || moveBy(pos, goal - eye, time)) {
      pos = goal;
      approach.state = 1;
      approach.stateTime = 0;
    }
    eye = m_place = m_springEye = m_lastSpringTarget = pos;
    m_room = Length(eye - target);
  } else {
    const float time = 0.6f - approach.stateTime;
    Vector goal = approach.portalMiddle + approach.portalFront * 0.4f;
    goal[1] = target[1] + 1.0f;
    if (time <= 0.001f || moveBy(pos, goal - eye, time)) {
      eye = m_place = m_springEye = m_lastSpringTarget = goal;
      const Matrix through = approach.through;
      const Vector exitMiddle = approach.exitMiddle, exitFront = approach.exitFront;
      m_portalApproach.reset(); // camera itself is now crossing, not reversing
      GoThrough(through, exitMiddle, exitFront);
    } else {
      eye = m_place = m_springEye = m_lastSpringTarget = pos;
      m_room = Length(eye - target);
    }
  }
}

Vector FollowCamera::StepSpringEye(const SolidWorld& world, const Vector& wanted, bool matchSpeed) {
  constexpr float kStiffness = kCameraStiffness, kDamping = kCameraDamping, kRadius = 0.25f;
  const Vector offset = wanted - m_springEye;
  Vector acceleration;
  if (matchSpeed) {
    const Vector targetVelocity = (wanted - m_lastSpringTarget) * (1.0f / kStep);
    acceleration = offset * kStiffness + (targetVelocity - m_eyeVelocity) * 25.0f;
  } else {
    acceleration = offset * kStiffness - m_eyeVelocity * kDamping;
  }
  m_eyeVelocity = m_eyeVelocity + acceleration * kStep;
  const Vector move = m_eyeVelocity * kStep;
  const Vector next = m_rift ? m_springEye + move : SlideMove(world, m_springEye, move, kRadius);
  m_springEye = next;
  m_lastSpringTarget = wanted;
  return next;
}

Vector FollowCamera::StepLookAt(const Vector& wanted) {
  constexpr float kFullSpeed = 3.0f;
  Vector point = wanted;
  if (m_softLookAtTime > 0) {
    point = lookAt + (point - lookAt) * 0.07f;
    m_softLookAtTime = std::max(m_softLookAtTime - kStep, 0.0f);
  }
  const Vector offset = point - lookAt;
  const float speed = Length(point - m_lastLookWanted) / kStep;
  const float part = std::clamp(speed / kFullSpeed, 0.25f, 1.0f);
  Vector step = (m_lookSteps[0] + m_lookSteps[1] + m_lookSteps[2] + offset) * (part / 4.0f);
  if (Length(step) > Length(offset))
    step = offset;
  m_lookSteps[m_lookStep++ % m_lookSteps.size()] = step;
  m_lastLookWanted = point;
  return {lookAt[0] + step[0], point[1], lookAt[2] + step[2]};
}

float FollowCamera::Yaw() const { return std::atan2(eye[0] - lookAt[0], eye[2] - lookAt[2]); }

void FollowCamera::Step(const SolidWorld& world, const Vector& target, const Vector& velocity, const FollowControls& controls,
                        const std::optional<Vector>& underWater, bool isAtSurface,
                        const std::optional<std::array<Vector, 2>>& ends, const std::optional<float>& wallYaw) {
  const float speed = Length(velocity);
  FollowWishes(target, isAtSurface);

  // Where it looks. UpdateCameraTrackingPosition and UpdateLookatYBlend
  constexpr float kRunSpeed = 6, kAhead = 2;
  const Vector way = Direction(velocity, {});
  const float towards = std::max(Dot(way, Direction(eye - target, {})), 0.0f);
  const bool isOnSlope = std::fabs(m_slope) > 0.1f && !isAtSurface;
  const float level = isOnSlope ? std::max(1 - std::fabs(m_slope), 0.0f) : 1;
  if (underWater) // UseUnderwaterSwimCam in JinxedCamera.cpp: a little in front of him
    m_ahead = m_ahead + (*underWater - m_ahead) * 0.1f;
  else
    m_ahead = m_ahead + (way * (kAhead * std::min(speed / kRunSpeed, 1.0f) * (1 - towards) * level) - m_ahead) * 0.025f;
  m_lookOffset = Blend(m_lookOffset, m_higher.value_or(LookOffset(velocity[1])), m_higher ? 0.25f : 0.035f);
  // 1 is the top of the picture, -1 the bottom (CBlendedCamera::NormalizedScreenCoordinates)
  const float onScreen = NormalizedScreenCoordinates(target)[1];
  float lookBlend = wallYaw ? 0.15f : underWater ? 0.1f : m_lookTime > 0 ? m_wantedLookBlend : 0.01f;
  if (onScreen >= 1 || onScreen <= -0.9f) {
    lookBlend = std::max(std::min(onScreen * onScreen * onScreen * onScreen * 0.5f, 1.0f), lookBlend);
    m_lookTime = 1;
  } else if (std::fabs(velocity[1]) < 0.001f) {
    m_lookTime = m_verticalSpeed < -1 ? 0 : m_lookTime - kStep; // FocusActorLanded: at once
  }
  const bool goesAlong = isOnSlope && std::fabs(m_turnSpeed) < 0.001f; // not while the player turns it
  if (goesAlong)
    lookBlend = 0.5f;
  m_verticalSpeed = velocity[1];
  m_wantedLookBlend = lookBlend; // it is remembered: back in the picture, the look still gets faster until the time is over
  m_lookBlend = Blend(m_lookBlend, lookBlend, 0.03f);
  Vector ahead = m_ahead * (m_room / Wanted()); // close to him, it would look past him
  if (!underWater) // CPlayerObject::CameraTrackingPosition
    ahead[1] = 0;
  const Vector middle = target + m_shared + ahead;
  constexpr float kOverHim = 0.75f;
  m_overHim = Blend(m_overHim, m_isOnGround ? kOverHim : 0, 0.1f);
  m_look = {middle[0], Blend(m_look[1], middle[1] + m_lookOffset + m_overHim, m_lookBlend), middle[2]};
  // AdjustLookatToAvoidCameraFlip: things that pull the look never turn the camera around while he is still in front of it.
  const Vector looked = lookAt - eye, before = {looked[0], 0, looked[2]};
  const Vector wantedLook = m_look + m_pull;
  if (Dot(before, wantedLook - eye) >= 0 || Dot(before, target - eye) <= 0)
    lookAt = StepLookAt(wantedLook);
  if (m_wishes.stands)
    return;
  if (m_portalApproach) {
    StepPortalApproach(target);
    return;
  }
  if (m_settling) { // AdvancePortalSettlingState
    constexpr float kSettles = 0.9f;
    m_settling->time += kStep;
    const float part = (1 - std::cos(std::min(m_settling->time / kSettles, 1.0f) * kPi)) / 2;
    eye = m_place = m_springEye = m_lastSpringTarget = m_settling->from + (m_settling->to - m_settling->from) * part;
    m_eyeVelocity = {};
    m_room = Length(eye - target);
    if (part >= 1) {
      m_settling.reset();
      m_rift.reset();
    }
    return;
  }

  // The height that the player wants. CalculateUserDesiredYOffset
  constexpr float kHeightSpeed = 10, kLowest = -3.3f, kHighest = 5, kHeightForDegree = 0.06f;
  const float up = controls.turnUp * kHeightSpeed * kStep + controls.degreesUp * kHeightForDegree;
  m_height = std::clamp(m_height - up, kLowest, kHighest); // to look up, it goes down

  const bool matchSpeed = controls.turnRight != 0 || controls.degreesRight != 0 || controls.turnUp != 0 || controls.degreesUp != 0 || m_wantedYaw.has_value() || underWater.has_value();
  if (underWater) {
    m_place = PlaceBehind(target, *underWater, m_wishes.behind.value_or(Place{}), controls);
    StepSpringEye(world, m_place, matchSpeed);
    return StayInFrontOfWalls(world, target, controls, ends, wallYaw);
  }
  m_underWaterTurn = m_underWaterHeight = 0;
  // On a slope it rises and sinks with him, and downhill it goes higher, to show what is below.
  constexpr float kDownhill = 0.2f, kHighEnough = 5;
  const float drift = m_drift;
  float added = goesAlong ? m_rise : 0;
  if (m_slope < 0 && std::fabs(m_turnSpeed) < 0.001f && eye[1] - target[1] < kHighEnough)
    added -= kDownhill * m_pace * m_slope;
  m_drift = Blend(m_drift, added, 0.1f);
  // Where it goes. CalculateDesiredPosition
  const bool hasKept = !m_wishes.kept.empty();
  const Vector followed = hasKept ? lookAt : target;
  Distances distances = m_distances;
  if (!hasKept && velocity[0] == 0 && velocity[2] == 0) // he stands: Radius2 and Radius3
    distances[1] = distances[2] = (distances[1] + distances[2]) / 2;
  for (float& one : distances)
    one += m_extra + m_margin;
  Vector offset = {m_place[0] - followed[0], 0, m_place[2] - followed[2]};
  const float distance = Length(offset);
  offset = Direction(offset, {0, 0, 1});
  m_heightBlend = Blend(m_heightBlend, HeightSpeed(m_place[1] - followed[1], distance < distances[1] - 0.01f, speed > 0.1f, up != 0 || m_lift > 0, isAtSurface), 0.1f);
  constexpr float kKeptBlend = 0.1f;
  const float wanted = distance < distances[1] ? distances[1] : std::min(distance, distances[2]);
  Vector next = m_place + (Vector{followed[0], m_place[1], followed[2]} + offset * wanted - m_place) * (hasKept ? kKeptBlend : FollowSpeed(distances, distance));
  constexpr float kClimbingBlend = 0.08f; // while he climbs, his speed is 0, and the camera would stay below him
  if (wallYaw)
    m_heightBlend = kClimbingBlend;
  next[1] = Blend(m_place[1], followed[1] + m_middle + m_height + m_lift, m_heightBlend) + drift;
  // If he runs towards the camera, it goes out of his way. DoNextPosition
  constexpr float kPush = 0.1f;
  const Vector flat = Direction({velocity[0], 0, velocity[2]}, {});
  const Vector across = {offset[2], 0, -offset[0]};
  const float beside = Dot(across, flat);
  // Straight ahead, it has no side to go to; choosing one again and again would shake the picture.
  const float side = std::fabs(beside) < 0.05f ? 0.0f : beside > 0 ? -1.0f : 1.0f;
  if (!wallYaw && !ends)
    next = next + AwayFromWalls(world, target, velocity, next);
  if (!wallYaw)
    next = next + across * (side * kPush * std::max(Dot(offset, flat), 0.0f));

  // Around him, as the player wants. UpdateYawSpeed
  constexpr float kTurnSpeed = 160 * kRadians;
  if (controls.turnRight != 0 || controls.degreesRight != 0 || wallYaw)
    m_wantedYaw.reset();
  if (m_wantedYaw)
    m_turnSpeed = TurnToWanted(world, target);
  else
    m_turnSpeed = Blend(m_turnSpeed, controls.turnRight * kTurnSpeed, 0.75f);
  const float turn = -(m_turnSpeed * kStep + controls.degreesRight * kRadians); // to the right is towards smaller angles
  const Vector desiredPlace = target + Turn(next - target, turn);
  m_place = m_rift ? desiredPlace : SlideMove(world, m_place, desiredPlace - m_place, 0.25f);
  if (wallYaw)
    GoBehindClimber(world, target, *wallYaw, controls);
  StepSpringEye(world, m_place, matchSpeed);
  StayInFrontOfWalls(world, target, controls, ends, wallYaw);
}

// UpdateYawSpeed with a wanted direction, and TestForSpinBlocked. The original leaves the player no say until it is there.
float FollowCamera::TurnToWanted(const SolidWorld& world, const Vector& target) {
  constexpr float kFastest = 8.72664642f, kThere = 0.05f, kSlower = kPi / 2, kLookAhead = 0.25f, kRadius = 0.15f;
  const Vector offset = m_place - target;
  const float left = std::remainder(*m_wantedYaw - std::atan2(offset[0], offset[2]), 2 * kPi);
  if (std::fabs(left) < kThere) {
    m_wantedYaw.reset();
    return 0;
  }
  const bool isClose = std::fabs(left) < kSlower;
  const float speed = std::copysign(isClose ? kFastest * (1 - std::cos(kPi * std::fabs(left) / kSlower)) / 2 : kFastest, left);
  const auto isBlocked = [&](float angle) { return world.FindHit(target, Turn(eye - target, angle), kRadius).has_value(); };
  if (isBlocked(speed * kLookAhead) && isBlocked(speed * kLookAhead * 2))
    m_wantedYaw.reset();
  // to the right is towards smaller angles
  return Blend(m_turnSpeed, -speed, isClose ? 1 : 0.15f);
}

// CalculateTerrainAvoidanceHintVector, GetTAConeApex and CTerrainAvoidanceCone: five rays from behind him
// (opposite horizontal velocity, clamped to walls) to a ring around the place of the camera.
Vector FollowCamera::AwayFromWalls(const SolidWorld& world, const Vector& target, const Vector& velocity, const Vector& place) const {
  constexpr int kRays = 5;
  constexpr float kPart = 0.25f, kNarrow = 0.35f, kRunSpeed = 6;
  const float radius = 0.85f + std::min(Length(velocity) / kRunSpeed, 1.0f) * 0.65f;
  // GetTAConeApex: starts behind the focus actor opposite his forward speed, stopped by walls.
  Vector apex = target;
  const Vector move{-velocity[0], 0, -velocity[2]};
  if (Dot(move, move) > 0.001f) {
    const auto backHit = world.FindHit(target, move, 0);
    apex = backHit ? target + move * backHit->fraction : target + move;
  }
  const Vector axis = Direction(place - apex, {0, 0, 1});
  const Vector side = Direction(Vector{axis[2], 0, -axis[0]}, {1, 0, 0}), up = Cross(axis, side);
  Vector sum{};
  int hits = 0;
  for (int i = 0; i < kRays; ++i) {
    const float angle = 2 * kPi * static_cast<float>(i) / kRays;
    const Vector spoke = (side * std::cos(angle) + up * std::sin(angle)) * radius;
    const Vector from = apex + Direction(place + spoke - apex, axis) * (radius * kNarrow);
    const auto hit = world.FindHit(from, place + spoke - from, 0);
    hits += hit ? 1 : 0;
    sum = sum + spoke * (hit ? hit->fraction : 1);
  }
  return hits == kRays ? Vector{} : sum * kPart; // everywhere: there is no better side
}

// Not in the original, whose camera stays at his side. But up, left and right are those of the wall, so the player should
// see it from the front.
void FollowCamera::GoBehindClimber(const SolidWorld& world, const Vector& target, float yaw, const FollowControls& controls) {
  constexpr float kWait = 1.5f;                 // seconds after the player has moved it
  constexpr float kEnough = 10 * kRadians;      // it need not be exactly behind him
  constexpr float kPart = 0.06f, kFastest = 150 * kRadians * kStep;
  constexpr float kLeastRoom = 3;
  const bool isTurned = controls.turnRight != 0 || controls.degreesRight != 0;
  m_sinceTurned = isTurned ? 0 : m_sinceTurned + kStep;
  const Vector offset = m_place - target;
  const float beside = std::remainder(yaw - std::atan2(offset[0], offset[2]), 2 * kPi);
  if (m_sinceTurned < kWait || std::fabs(beside) < kEnough)
    return;
  const float left = beside - std::copysign(kEnough, beside);
  const Vector next = Turn(offset, std::clamp(left * kPart, -kFastest, kFastest));
  // Not into a place from which it would have to come closer
  const float length = Length(next);
  const auto wall = world.FindHit(target, next, 0.25f);
  if (!wall || wall->fraction * length >= std::min(kLeastRoom, m_room))
    m_place = target + next;
}

// CalculateDesiredPositionVectorRelativeToFocusActor: it goes around him to the place behind him, first quickly, then
// more and more slowly.
Vector FollowCamera::PlaceBehind(const Vector& target, const Vector& ahead, const Place& place, const FollowControls& controls) {
  constexpr float kHeightForDegree = 0.06f, kBlend = 0.1f;
  const float mostTurn = place.mostTurn * kRadians, mostHeight = place.mostHeight;
  const float turnBlend = controls.turnRight != 0 ? 0.2f : 0.02f;
  m_underWaterTurn = std::clamp(Blend(m_underWaterTurn, -controls.turnRight * mostTurn, turnBlend) - controls.degreesRight * kRadians,
                                -mostTurn, mostTurn);
  m_underWaterHeight = std::clamp(Blend(m_underWaterHeight, -controls.turnUp * mostHeight, kBlend) - controls.degreesUp * kHeightForDegree,
                                  -mostHeight, mostHeight);
  const float distance = Length(place.offset);
  const Vector back = ahead * -1, across = Direction({back[2], 0, -back[0]}, {1, 0, 0});
  const Vector wanted = Turn(Direction(across * place.offset[0] + Vector{0, place.offset[1], 0} + back * place.offset[2], back), m_underWaterTurn);
  const Vector now = Direction(m_place - target, wanted);
  const float cosine = std::clamp(Dot(now, wanted), -1.0f, 1.0f);
  const float step = std::acos(cosine) * place.blend * std::min(1 - cosine, 1.0f) * std::sqrt(1 - cosine * cosine);
  const Vector side = Direction(wanted - now * cosine, {0, 1, 0}); // at a right angle to where it is
  return target + (now * std::cos(step) + side * std::sin(step)) * distance + Vector{0, m_underWaterHeight, 0};
}

void FollowCamera::StayInFrontOfWalls(const SolidWorld& world, const Vector& target, const FollowControls& controls,
                                      const std::optional<std::array<Vector, 2>>& ends, const std::optional<float>& wallYaw) {
  // In front of the walls: closer at once, but farther away only little by little
  constexpr float kRadius = 0.25f; // more than the nearest thing that the camera shows
  if (m_rift && Dot(m_place - m_rift->middle, m_rift->front) < kRadius) {
    eye = m_place;
    m_room = Length(m_place - target);
    return;
  }
  m_rift.reset();
  constexpr float kAwaySpeed = 6;
  // From his head, so that something low beside him is not in the way
  constexpr Vector kHead = {0, 0.3f, 0};
  Vector head = target + kHead;
  if (wallYaw) { // He is so close to the wall that the ball would touch it from the beginning.
    constexpr float kFromWall = 0.4f;
    const Vector away = Vector{std::sin(*wallYaw), 0, std::cos(*wallYaw)} * kFromWall;
    const auto behind = world.FindHit(target, away, 0.1f);
    head = head + away * (behind ? behind->fraction : 1);
  }
  const Vector movement = m_springEye - head;
  const float whole = Length(movement);
  auto hit = world.FindHit(head, movement, kRadius);
  const auto isSeen = [&](const Vector& end) { return !world.FindHit(end + kHead, m_springEye - end - kHead, kRadius); };
  if (hit && ends && (isSeen((*ends)[0]) || isSeen((*ends)[1])))
    hit.reset();
  const float room = hit ? whole * hit->fraction : whole;
  m_room = std::min(m_room + kAwaySpeed * kStep, room);
  eye = head + Direction(movement, {}) * m_room;
  // Too close to him: it turns to the nearest side with more room, and from higher up there often is more, too.
  const float tooClose = std::min(2.5f, 0.6f * (m_wishes.behind ? Length(m_wishes.behind->offset) : Wanted()));
  constexpr float kMostLift = 4, kRise = 4, kSink = 1; // the last two for each second
  if (room < tooClose) {
    m_lift = std::min(m_lift + kRise * kStep, kMostLift);
    constexpr float kLook = 30 * kRadians, kAvoidSpeed = 180 * kRadians;
    float best = room + 0.3f, bestSide = 0;
    for (int i = 2; i <= 12 && best < tooClose; ++i) {
      const float side = i % 2 == 0 ? m_side : -m_side;
      const auto wall = world.FindHit(head, Turn(movement, side * kLook * static_cast<float>(i / 2)), kRadius);
      const float there = wall ? wall->fraction * whole : whole;
      if (there > best) {
        best = there;
        bestSide = side;
      }
    }
    // Not against the player
    if (bestSide != 0 && std::fabs(controls.turnRight) < 0.1f) {
      m_side = bestSide; // and it stays with this side while both are equally good
      m_place = target + Turn(m_place - target, bestSide * kAvoidSpeed * kStep);
    }
  } else if (m_lift > 0 && !world.FindHit(head, movement - Vector{0, 0.5f, 0}, kRadius)) {
    m_lift = std::max(m_lift - kSink * kStep, 0.0f);
  }
}

Matrix LookFrom(const Vector& eye, const Vector& lookAt) {
  const Vector way = lookAt - eye;
  FlyingCamera camera;
  camera.eye = eye;
  camera.degrees = std::atan2(way[0], way[2]) / kRadians;
  camera.tilt = std::clamp(std::atan2(way[1], std::hypot(way[0], way[2])) / kRadians, -89.0f, 89.0f);
  return camera.View();
}

} // namespace vexxed
