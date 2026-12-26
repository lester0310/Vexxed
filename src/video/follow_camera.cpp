#include "follow_camera.hpp"

#include "video/flying_camera.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

using namespace vector_math;

constexpr float kPi = 3.14159265f;
constexpr float kRadians = kPi / 180;
constexpr float kStep = 1.0f / 60;
// CFollowCameraParameters: closer than the first distance, the camera moves away fast; between the second and
// the third it stays; farther than the last, it follows fast.
constexpr float kNear = 3.2f, kWanted = FollowCamera::kDistance, kFar = 6;
constexpr float kFastest = 0.5f; // part of the way in one step
constexpr float kHeight = 1;     // above the target
constexpr float kHeightAtSurface = 1.5f; // WaterSurfaceIdleSetup in fn_8016f20c.cpp

float Blend(float from, float to, float amount) { return from + (to - from) * amount; }
float Line(float x0, float y0, float x1, float y1, float x) { return y0 + (y1 - y0) * std::clamp((x - x0) / (x1 - x0), 0.0f, 1.0f); }

// CalculatePosBlendFromActorCameraDistance
float FollowSpeed(float distance) {
  if (distance < kNear)
    return 1;
  if (distance < kWanted)
    return Line(kNear, kFastest, kWanted, 0, distance);
  return Line(kWanted, 0, kFar, kFastest, distance);
}

// DesiredPositionVerticalBlendSpeed. `above`: how much higher than the target the camera is. It must not stay below the
// surface of the water.
float HeightSpeed(float above, float distance, bool isMoving, bool isPlayer, bool isAtSurface) {
  constexpr float kSlow = 0.003f;
  if (isPlayer || distance < kWanted - 0.01f)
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

} // namespace

void FollowCamera::Start(const Vector& target, float yaw) {
  *this = {};
  eye = target + Vector{std::sin(yaw) * kWanted, kHeight, std::cos(yaw) * kWanted};
  lookAt = target;
  m_place = eye;
}

void FollowCamera::Carry(const Vector& movement) {
  for (Vector* const position : {&eye, &lookAt, &m_place})
    *position = *position + movement;
}

void FollowCamera::GoThrough(const Matrix& through, const Vector& middle, const Vector& front) {
  for (Vector* const position : {&eye, &lookAt, &m_place})
    *position = Transform(through, *position);
  m_ahead = Transform(through, m_ahead) - Transform(through, {});
  m_rift = Rift{middle, front};
}

float FollowCamera::Yaw() const { return std::atan2(eye[0] - lookAt[0], eye[2] - lookAt[2]); }

void FollowCamera::Step(const SolidWorld& world, const Vector& target, const Vector& velocity, const FollowControls& controls,
                        const std::optional<Vector>& underWater, bool isAtSurface,
                        const std::optional<std::array<Vector, 2>>& ends, const std::optional<float>& wallYaw) {
  const float speed = Length(velocity);

  // Where it looks. UpdateCameraTrackingPosition and UpdateLookatYBlend
  constexpr float kRunSpeed = 6, kAhead = 2;
  const Vector way = Direction(velocity, {});
  const float towards = std::max(Dot(way, Direction(eye - target, {})), 0.0f);
  if (underWater) // UseUnderwaterSwimCam in JinxedCamera.cpp: a little in front of him
    m_ahead = m_ahead + (*underWater - m_ahead) * 0.1f;
  else
    m_ahead = m_ahead + (way * (kAhead * std::min(speed / kRunSpeed, 1.0f) * (1 - towards)) - m_ahead) * 0.025f;
  m_lookOffset = Blend(m_lookOffset, LookOffset(velocity[1]), 0.035f);
  const Vector view = Transform(LookFrom(eye, lookAt), target);
  // 1 is the top of the picture, -1 the bottom
  const float onScreen = view[2] < -0.1f ? view[1] / (-view[2] * std::tan(kFieldOfView / 2 * kRadians)) : 1;
  float lookBlend = wallYaw ? 0.15f : underWater ? 0.1f : m_lookTime > 0 ? m_lookBlend : 0.01f;
  if (onScreen >= 1 || onScreen <= -0.9f) {
    lookBlend = std::max(std::min(onScreen * onScreen * onScreen * onScreen * 0.5f, 1.0f), lookBlend);
    m_lookTime = 1;
  } else if (std::fabs(velocity[1]) < 0.001f) {
    m_lookTime -= kStep;
  }
  m_lookBlend = Blend(m_lookBlend, lookBlend, 0.03f);
  const Vector ahead = m_ahead * (m_room / kWanted); // close to him, it would look past him
  lookAt = {target[0] + ahead[0], Blend(lookAt[1], target[1] + ahead[1] + m_lookOffset, m_lookBlend), target[2] + ahead[2]};

  // The height that the player wants. CalculateUserDesiredYOffset
  constexpr float kHeightSpeed = 10, kLowest = -3.3f, kHighest = 5, kHeightForDegree = 0.06f;
  const float up = controls.turnUp * kHeightSpeed * kStep + controls.degreesUp * kHeightForDegree;
  m_height = std::clamp(m_height - up, kLowest, kHighest); // to look up, it goes down

  if (underWater) {
    m_place = PlaceBehind(target, *underWater, controls);
    return StayInFrontOfWalls(world, target, controls, ends, wallYaw);
  }
  m_underWaterTurn = m_underWaterHeight = 0;
  // Where it goes. CalculateDesiredPosition
  Vector offset = {m_place[0] - target[0], 0, m_place[2] - target[2]};
  const float distance = Length(offset);
  offset = Direction(offset, {0, 0, 1});
  m_heightBlend = Blend(m_heightBlend, HeightSpeed(m_place[1] - target[1], distance, speed > 0.1f, up != 0 || m_lift > 0, isAtSurface), 0.1f);
  Vector next = m_place + (Vector{target[0], m_place[1], target[2]} + offset * kWanted - m_place) * FollowSpeed(distance);
  constexpr float kClimbingBlend = 0.08f; // while he climbs, his speed is 0, and the camera would stay below him
  if (wallYaw)
    m_heightBlend = kClimbingBlend;
  next[1] = Blend(m_place[1], target[1] + (isAtSurface ? kHeightAtSurface : kHeight) + m_height + m_lift, m_heightBlend);
  // If he runs towards the camera, it goes out of his way. DoNextPosition
  constexpr float kPush = 0.1f;
  const Vector flat = Direction({velocity[0], 0, velocity[2]}, {});
  const Vector across = {offset[2], 0, -offset[0]};
  const float beside = Dot(across, flat);
  // Straight ahead, it has no side to go to; choosing one again and again would shake the picture.
  const float side = std::fabs(beside) < 0.05f ? 0.0f : beside > 0 ? -1.0f : 1.0f;
  if (!wallYaw)
    next = next + across * (side * kPush * std::max(Dot(offset, flat), 0.0f));

  // Around him, as the player wants. UpdateYawSpeed
  constexpr float kTurnSpeed = 160 * kRadians;
  m_turnSpeed = Blend(m_turnSpeed, controls.turnRight * kTurnSpeed, 0.75f);
  const float turn = -(m_turnSpeed * kStep + controls.degreesRight * kRadians); // to the right is towards smaller angles
  m_place = target + Turn(next - target, turn);
  if (wallYaw)
    GoBehindClimber(world, target, *wallYaw, controls);
  StayInFrontOfWalls(world, target, controls, ends, wallYaw);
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
Vector FollowCamera::PlaceBehind(const Vector& target, const Vector& ahead, const FollowControls& controls) {
  constexpr float kMostTurn = kPi / 2, kMostHeight = 1, kHeightForDegree = 0.06f, kBlend = 0.1f;
  const float turnBlend = controls.turnRight != 0 ? 0.2f : 0.02f;
  m_underWaterTurn = std::clamp(Blend(m_underWaterTurn, -controls.turnRight * kMostTurn, turnBlend) - controls.degreesRight * kRadians,
                                -kMostTurn, kMostTurn);
  m_underWaterHeight = std::clamp(Blend(m_underWaterHeight, -controls.turnUp * kMostHeight, kBlend) - controls.degreesUp * kHeightForDegree,
                                  -kMostHeight, kMostHeight);
  const Vector wanted = Turn(ahead * -1, m_underWaterTurn);
  const Vector now = Direction(m_place - target, wanted);
  const float cosine = std::clamp(Dot(now, wanted), -1.0f, 1.0f);
  const float step = std::acos(cosine) * kBlend * std::min(1 - cosine, 1.0f) * std::sqrt(1 - cosine * cosine);
  const Vector side = Direction(wanted - now * cosine, {0, 1, 0}); // at a right angle to where it is
  return target + (now * std::cos(step) + side * std::sin(step)) * kWanted + Vector{0, m_underWaterHeight, 0};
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
  const Vector movement = m_place - head;
  const float whole = Length(movement);
  auto hit = world.FindHit(head, movement, kRadius);
  const auto isSeen = [&](const Vector& end) { return !world.FindHit(end + kHead, m_place - end - kHead, kRadius); };
  if (hit && ends && (isSeen((*ends)[0]) || isSeen((*ends)[1])))
    hit.reset();
  const float room = hit ? whole * hit->fraction : whole;
  m_room = std::min(m_room + kAwaySpeed * kStep, room);
  eye = head + Direction(movement, {}) * m_room;
  // Too close to him: it turns to the nearest side with more room, and from higher up there often is more, too.
  constexpr float kTooClose = 2.5f, kMostLift = 4, kRise = 4, kSink = 1; // the last two for each second
  if (room < kTooClose) {
    m_lift = std::min(m_lift + kRise * kStep, kMostLift);
    constexpr float kLook = 30 * kRadians, kAvoidSpeed = 180 * kRadians;
    float best = room + 0.3f, bestSide = 0;
    for (int i = 2; i <= 12 && best < kTooClose; ++i) {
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
