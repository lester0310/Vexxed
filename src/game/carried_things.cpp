// Things that Vexx lifts, carries and throws, such as the stone heads in ac3. It follows PickUpNearbyCarryableActor, LiftActor,
// LiftActorAdvance, SetCarriedActorPositionRotation, ThrowCarriedActor and DropCarriedActor in PlayerObject.cpp of Vexx Decompiled. What Vexx
// does with them: src/player/vexx_carrying.cpp
#include "level_links.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {

constexpr float kPi = 3.14159265f, kDegrees = 180 / kPi;
constexpr Vector kBefore = {0, 0.901352f, -0.219518f}; // from Vexx to what he lets go

// Where it is while he lifts it, and how far it leans, 29 times a second
struct Lifted {
  float up, ahead, lean;
};
constexpr std::array<Lifted, 30> kLifted = {{
    {0, -0.868869f, 0}, {0, -0.868869f, 0}, {0, -0.868869f, 0}, {0, -0.868869f, 0}, {0, -0.868869f, 0}, {0, -0.868869f, 0},
    {0, -0.868869f, 0}, {0, -0.868869f, 0}, {0, -0.868869f, -0.000894f}, {0.130222f, -0.848284f, -0.020406f},
    {0.332461f, -0.813363f, -0.085604f}, {0.516737f, -0.791944f, -0.141346f}, {0.884186f, -0.612295f, -0.153f},
    {1.346429f, -0.325044f, -0.133726f}, {1.618767f, -0.148507f, -0.100077f}, {1.695159f, -0.093621f, -0.05546f},
    {1.679196f, -0.077609f, -0.007151f}, {1.640927f, -0.037186f, 0.036963f}, {1.523843f, -0.017875f, 0.069653f},
    {1.273881f, -0.0511f, 0.094206f}, {0.972469f, -0.133121f, 0.090926f}, {0.942737f, -0.148382f, 0.016054f},
    {0.885322f, -0.168424f, -0.046748f}, {0.829609f, -0.187462f, -0.02993f}, {0.790864f, -0.19512f, -0.008453f},
    {0.779832f, -0.211102f, 0.021386f}, {0.796078f, -0.218853f, 0.04809f}, {0.819723f, -0.218913f, 0.057578f},
    {0.854938f, -0.218904f, 0.046513f}, {0.901352f, -0.219518f, 0.03153f},
}};

Lifted LiftedAt(float seconds) {
  const float at = std::clamp(seconds * 29, 0.0f, 29.0f);
  const auto first = std::min(static_cast<std::size_t>(at), kLifted.size() - 2);
  const float part = at - static_cast<float>(first);
  const Lifted &a = kLifted[first], &b = kLifted[first + 1];
  return {a.up + (b.up - a.up) * part, a.ahead + (b.ahead - a.ahead) * part, a.lean + (b.lean - a.lean) * part};
}

float Between(float angle) { return std::remainder(angle, 2 * kPi); }

Vector Turned(const Vector& v, float yaw) { return Rotate(PlaceObject({}, {0, yaw * kDegrees, 0}, {1, 1, 1}), v); }

} // namespace

// Of all that are near enough, the one that he looks at the most
std::size_t LevelLinks::FindCarriable(const Vector& position, float yaw) const {
  constexpr float kNear = 3, kAside = kPi / 4;
  std::size_t best = kNone;
  float least = 0;
  for (const std::size_t i : m_carriables) {
    const State& state = m_objects[i].state;
    const Vector way = state.position - position;
    if (!state.IsActive() || !state.mayBeCarried || Length(way) >= kNear)
      continue;
    const float angle = std::fabs(Between(std::atan2(-way[0], -way[2]) - yaw));
    if (angle < kAside && (best == kNone || angle < least)) {
      best = i;
      least = angle;
    }
  }
  return best;
}

bool LevelLinks::Lift(const Vector& position, float yaw, Output& output) {
  const std::size_t best = FindCarriable(position, yaw);
  if (best == kNone)
    return false;
  const OutputInUse inUse(*this, output);
  Object& one = m_objects[best];
  m_burden = best;
  one.state.speed = {};
  one.gravity = 0;
  one.state.isSolid = false;
  m_output->ShowChange(best);
  Handle(best, TriggerByVexx(CauseKind::Taken));
  return true;
}

bool LevelLinks::HasBurden() const { return m_burden != kNone && m_objects[m_burden].state.IsActive(); }

void LevelLinks::MoveBurden(const Vector& position, float yaw, float liftTime, const std::optional<Matrix>& hands, float seconds, Output& output) {
  if (!HasBurden())
    return;
  constexpr float kStart = 0.35f, kTurn = 1.5384615f, kLean = 0.2094395f;
  const OutputInUse inUse(*this, output);
  State& state = m_objects[m_burden].state;
  if (hands) {
    const float s = std::sin(kPi / 4), c = std::cos(kPi / 4);
    Matrix lean = kNoChange;
    lean[1][1] = lean[2][2] = c;
    lean[1][2] = -s;
    lean[2][1] = s;
    const Matrix place = Multiply(*hands, lean);
    state.position = {place[0][3], place[1][3], place[2][3]};
    state.degrees = DegreesOf(place);
  } else if (liftTime > kStart) {
    const Lifted at = LiftedAt(liftTime);
    const Vector target = position + Turned({0, at.up - 0.05f * liftTime, at.ahead + 0.21f * liftTime}, yaw);
    // The original goes 0.3 of the way with each of its 60 pictures a second.
    state.position = state.position + (target - state.position) * (1 - std::pow(0.7f, seconds * 60));
    state.degrees[0] = (at.lean + liftTime * kLean) * kDegrees;
    const float left = Between(yaw - state.degrees[1] / kDegrees);
    state.degrees[1] += left * std::min(kTurn * seconds, 1.0f) * kDegrees;
  }
  SetPlace(m_burden);
  Work(m_burden);
}

void LevelLinks::DropBurden(const Vector& position, float yaw, bool isThrown, Output& output) {
  const std::size_t object = std::exchange(m_burden, kNone);
  if (object == kNone || !m_objects[object].state.IsActive())
    return;
  constexpr Vector kThrow = {0, 3, -6};
  const OutputInUse inUse(*this, output);
  Object& one = m_objects[object];
  one.state.position = position + Turned(kBefore, yaw);
  one.state.degrees = {0, yaw * kDegrees, 0};
  one.state.speed = isThrown ? Turned(kThrow, yaw) : Vector{};
  one.state.isSolid = true;
  one.gravity = m_level.objects[object].type->gravity;
  SetPlace(object);
  m_output->ShowChange(object);
  Handle(object, TriggerByVexx(CauseKind::Dropped));
  Work(object);
}

} // namespace vexxed
