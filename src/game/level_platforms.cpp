// The part of LevelLinks for what platforms and hanging bridges do when Vexx stands on them, and for objects that push him.
#include "level_links.hpp"

#include "files/matrix.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace vexxed {

using namespace vector_math;

namespace {
constexpr float kVexxMass = 25; // from jinx.atr

Vector AxisOf(const Matrix& place, std::size_t axis) { return Direction({place[0][axis], place[1][axis], place[2][axis]}, {}); }
}

// HandlePassengerEmbarks and HandlePassengerDisembarks
void LevelLinks::EnterPlatform(std::size_t object) {
  Platform* platform = PlatformOf(object);
  if (!platform)
    return;
  const PlatformSettings& settings = *platform->settings;
  platform->sinker.Land(-m_fallSpeed);
  if (settings.whenEntered == PlatformSettings::Entered::Nothing)
    return;
  if ((settings.enteredBits & PlatformSettings::kEndsOther) != 0)
    platform->untilLeft = 0;
  if (settings.enteredDelay <= 0)
    AnswerEntering(*platform);
  else if (platform->untilEntered <= 0 || (settings.enteredBits & PlatformSettings::kBeginsAgain) != 0)
    platform->untilEntered = settings.enteredDelay;
}

void LevelLinks::LeavePlatform(std::size_t object) {
  Platform* platform = PlatformOf(object);
  if (!platform || platform->settings->whenLeft == PlatformSettings::Left::Nothing)
    return;
  const PlatformSettings& settings = *platform->settings;
  if ((settings.leftBits & PlatformSettings::kEndsOther) != 0)
    platform->untilEntered = 0;
  if (settings.leftDelay <= 0)
    AnswerLeaving(*platform);
  else if (platform->untilLeft <= 0 || (settings.leftBits & PlatformSettings::kBeginsAgain) != 0)
    platform->untilLeft = settings.leftDelay;
}

LevelLinks::Platform* LevelLinks::PlatformOf(std::size_t object) {
  const auto found = std::find_if(m_platforms.begin(), m_platforms.end(), [&](const Platform& one) { return one.object == object; });
  return found == m_platforms.end() ? nullptr : &*found;
}

// The original calls it "disappear", but it only lets go of the platform.
void LevelLinks::DropPlatform(const Platform& platform) {
  m_objects[platform.object].gravity = platform.settings->gravity;
  Hold(platform.object, 0);
}

// Only the middle of its lower side feels the ground, from a little below it, so that it does not feel itself.
bool LevelLinks::LandsPlatform(const Platform& platform, const Vector& way) {
  constexpr float kRadius = 0.2f, kGap = 0.1f;
  const PlatformSettings& settings = *platform.settings;
  Object& one = m_objects[platform.object];
  const Vector low = Transform(one.state.place, {settings.middle[0], settings.middle[1] - settings.size[1] / 2, settings.middle[2]});
  if (!one.state.isSolid || !m_output->FindBump(platform.object, low - Vector{0, kRadius + kGap, 0}, way, kRadius))
    return false;
  one.state.speed = {};
  one.gravity = 0;
  return true;
}

bool LevelLinks::BringPlatformBack(const Platform& platform) {
  if (IsVexxInside(platform))
    return false;
  Object& one = m_objects[platform.object];
  one.gravity = 0;
  one.state.speed = {};
  one.state.heldFor = m_level.objects[platform.object].heldFor;
  Reset(platform.object);
  return true;
}

// CActor::TurnOn and TurnOff, which the answers "go" and "stop" call: the object is on or off then, and its links hear of it.
void LevelLinks::SwitchPlatform(std::size_t object, bool isOn) {
  m_objects[object].holdsCounters = !isOn;
  if (std::exchange(m_objects[object].state.isOn, isOn) != isOn)
    Handle(object, isOn ? CauseKind::TurnedOn : CauseKind::TurnedOff);
}

// DoEmbarkationResponse and DoDisembarkationResponse
void LevelLinks::AnswerEntering(Platform& platform) {
  using Entered = PlatformSettings::Entered;
  PathFollower& follower = m_objects[platform.object].follower;
  switch (platform.settings->whenEntered) {
  case Entered::Goes:
  case Entered::Stops:
    if (follower.Path())
      follower.Do(platform.settings->whenEntered == Entered::Goes ? PathFollower::kGo | PathFollower::kNeverStopAt : PathFollower::kStop, {});
    SwitchPlatform(platform.object, platform.settings->whenEntered == Entered::Goes);
    Work(platform.object);
    break;
  case Entered::Falls: DropPlatform(platform); break;
  case Entered::ComesBack:
    if (!BringPlatformBack(platform))
      platform.untilEntered = 0.1f;
    break;
  case Entered::Nothing: break;
  }
}

void LevelLinks::AnswerLeaving(Platform& platform) {
  using Left = PlatformSettings::Left;
  PathFollower& follower = m_objects[platform.object].follower;
  switch (platform.settings->whenLeft) {
  case Left::Goes:
  case Left::Stops:
    if (follower.Path())
      follower.Do(platform.settings->whenLeft == Left::Goes ? PathFollower::kGo | PathFollower::kNeverStopAt : PathFollower::kStop, {});
    SwitchPlatform(platform.object, platform.settings->whenLeft == Left::Goes);
    Work(platform.object);
    break;
  case Left::GoesToStart:
    if (follower.Path())
      follower.Do(PathFollower::kStopAt, 0);
    Work(platform.object);
    break;
  case Left::Falls: DropPlatform(platform); break;
  case Left::ComesBack:
    if (!BringPlatformBack(platform))
      platform.untilLeft = 0.1f;
    break;
  case Left::Nothing: break;
  }
}

// CPlatformBehaviour::ThereIsRoomForActor: a platform does not come back to where Vexx or a creature/object is.
bool LevelLinks::IsVexxInside(const Platform& platform) const {
  constexpr float kRadius = 0.45f;
  const Matrix& place = m_level.objects[platform.object].place;
  const auto containsPoint = [&](const Vector& point) {
    const Vector away = point - Vector{place[0][3], place[1][3], place[2][3]};
    for (std::size_t axis = 0; axis < 3; ++axis) {
      const Vector along = {place[0][axis], place[1][axis], place[2][axis]};
      const float scale = Length(along);
      if (scale > 0 && std::fabs(Dot(away, along) / (scale * scale) - platform.settings->middle[axis]) > platform.settings->size[axis] / 2 + kRadius / scale)
        return false;
    }
    return true;
  };
  if (containsPoint(m_vexx.middle))
    return true;
  for (const auto& [carrier, passenger] : m_passengers)
    if (carrier == platform.object && m_objects[passenger].state.IsActive() && containsPoint(m_objects[passenger].state.position))
      return true;
  return false;
}

// FirstPassenger and NextPassenger
void LevelLinks::ForEachRider(std::size_t ground, const std::function<void(const Vector& place, float mass)>& act) const {
  if (ground == m_ground && ground != kNone)
    act(m_vexx.middle, kVexxMass);
  for (const Rider& rider : m_riders)
    if (rider.ground == ground && !m_objects[rider.creature].state.isRemoved)
      act(rider.position, m_level.objects[rider.creature].Weight());
  for (const auto& [carrier, passenger] : m_passengers)
    if (carrier == ground && m_objects[passenger].state.IsActive())
      act(m_objects[passenger].state.position, m_level.objects[passenger].Weight());
}

void LevelLinks::UpdatePlatforms(float seconds) {
  for (std::size_t i = 0; i < m_platforms.size(); ++i) {
    Platform& platform = m_platforms[i];
    const std::size_t object = platform.object;
    State& state = m_objects[object].state;
    if (state.isRemoved)
      continue;
    if (state.IsActive()) {
      const bool wasDown = platform.sinker.IsDown(), wasUp = platform.sinker.IsUp();
      const float before = platform.sinker.Depth();
      float all = 0;
      ForEachRider(object, [&](const Vector&, float mass) { all += mass; });
      platform.sinker.Update(all, seconds);
      if (const float moved = platform.sinker.Depth() - before; moved != 0) {
        state.position[1] -= moved;
        SetPlace(object);
      }
      LinkTrigger trigger;
      trigger.kind = CauseKind::Platform;
      trigger.bits = (!wasDown && platform.sinker.IsDown() ? 1U : 0U) | (!wasUp && platform.sinker.IsUp() ? 2U : 0U);
      if (trigger.bits != 0)
        Handle(object, trigger);
    }
    if (platform.untilEntered > 0 && (platform.untilEntered -= seconds) <= 0)
      AnswerEntering(platform);
    if (platform.untilLeft > 0 && (platform.untilLeft -= seconds) <= 0)
      AnswerLeaving(platform);
  }
}

LevelLinks::Tilting* LevelLinks::TiltingOf(std::size_t object) {
  const auto found = std::find_if(m_tilting.begin(), m_tilting.end(), [&](const Tilting& one) { return one.object == object; });
  return found == m_tilting.end() ? nullptr : &*found;
}

// TODO: he also turns some of them by running against their side.
void LevelLinks::LandOnTilting(Tilting& one) {
  constexpr float kRadius = 0.45f; // of Vexx
  const State& state = m_objects[one.object].state;
  if (m_fallSpeed >= 0 || state.heldFor != 0 || !state.isOn)
    return;
  const Vector up = {0, 1, 0}, arm = m_vexx.middle - up * kRadius - state.position;
  Vector levers;
  for (std::size_t axis = 0; axis < 3; ++axis)
    levers[axis] = Dot(AxisOf(state.place, axis), Cross(arm, up));
  one.tilter.Hit(kVexxMass, levers, m_fallSpeed);
}

// CActor::Update: the weight of all who stand there pulls at the points where they are.
void LevelLinks::UpdateTilting(float seconds) {
  constexpr float kGravity = 9.8f;
  for (Tilting& one : m_tilting) {
    State& state = m_objects[one.object].state;
    if (!state.IsActive() || !state.isUpdated || !state.isOn || state.heldFor != 0)
      continue;
    Vector turning{};
    bool isFree = true;
    ForEachRider(one.object, [&](const Vector& place, float mass) {
      isFree = false;
      turning = turning + Cross(place - state.position, {0, -kGravity * mass, 0});
    });
    if (isFree && one.tilter.IsAtRest(state.degrees))
      continue;
    Vector torque;
    for (std::size_t axis = 0; axis < 3; ++axis)
      torque[axis] = Dot(AxisOf(state.place, axis), turning);
    const Vector turn = one.tilter.Update(state.degrees, torque, seconds);
    if (turn == Vector{})
      continue;
    const Vector full = {1, 1, 1};
    state.degrees = DegreesOf(Multiply(PlaceObject({}, state.degrees, full), PlaceObject({}, turn, full)));
    SetPlace(one.object);
  }
}

// CLinkEventRegisterToSpringManager::Apply
void LevelLinks::JoinRope(std::size_t plank, std::size_t rope, const LinkParameters& values) {
  const auto found = std::find_if(m_ropes.begin(), m_ropes.end(), [&](const Rope& one) { return one.object == rope; });
  if (found == m_ropes.end() || plank == kNone || plank == m_vexx.object)
    return;
  const auto number = [&](const char* name, double other) { return static_cast<float>(values.Number(name, other)); };
  found->bridge.Join({plank, values.Integer("id"), number("mass", 1), number("damping", 0.4), m_objects[plank].state.position});
}

void LevelLinks::UpdateRopes(float seconds) {
  std::vector<std::size_t> grounds{m_ground};
  for (const Rider& rider : m_riders)
    grounds.push_back(rider.ground);
  for (auto& [object, bridge] : m_ropes) {
    const float farthest = bridge.Settings().farthest;
    if (m_objects[object].state.isRemoved || (farthest > 0 && Length(m_vexx.middle - m_objects[object].state.position) > farthest))
      continue;
    bridge.Update(seconds, grounds);
    for (std::size_t i = 0; i < bridge.Planks().size(); ++i) {
      const std::size_t plank = bridge.Planks()[i].object;
      m_objects[plank].state.position = bridge.Planks()[i].position;
      m_objects[plank].state.degrees = bridge.Degrees(i);
      SetPlace(plank);
    }
  }
}

// CLinkEventToForceImpulse::Apply: for Vexx and creatures. No level pushes anything else.
void LevelLinks::PushAround(std::size_t self, const LinkParameters& values) {
  constexpr std::uint32_t kVexx = 8;
  constexpr int kMoves = 1, kByMass = 2;
  const std::uint32_t types = values.Bits("types");
  const int kind = values.Integer("kind");
  if (kind == kMoves)
    return;
  const auto number = [&](const char* name, double other) { return static_cast<float>(values.Number(name, other)); };
  const float radius = number("rad", 0);
  const auto pushAt = [&](const Vector& place) -> std::optional<Vector> {
    Vector ahead = place - m_objects[self].state.position;
    float strength = number("cntr", 1);
    if (radius != 0) {
      const float part = Dot(ahead, ahead) / (radius * radius);
      if (part > 1)
        return std::nullopt;
      strength += (number("edge", 0) - strength) * part;
    }
    if (values.Integer("vdir") == 1)
      ahead[1] = 0;
    ahead = Direction(ahead, {1, 0, 0});
    const Vector side = Direction(Cross(ahead, {0, 1, 0}), {1, 0, 0}), up = Direction(Cross(side, ahead), {0, 1, 0});
    return (ahead * number("frcx", 10) + up * number("frcy", 10) + side * number("frcz", 0)) * strength;
  };
  if (m_vexx.object != kNone && self != m_vexx.object && (types == 0 || (types & kVexx) != 0))
    if (const auto push = pushAt(m_vexx.middle))
      m_order.push = m_order.push + (kind == kByMass ? *push * (100 / kVexxMass) : *push);
  if (kind != 0)
    return;
  for (std::size_t i = 0; i < m_objects.size(); ++i) {
    const auto& type = *m_level.objects[i].type;
    if (i == self || !type.creature || !m_objects[i].state.IsActive() || (types != 0 && (types & type.kinds) == 0))
      continue;
    if (const auto push = pushAt(m_objects[i].state.position))
      m_output->PushCreature(i, *push);
  }
}

} // namespace vexxed
