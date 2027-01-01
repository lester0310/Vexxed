// Actor health/damage, radius damage, update distance, passenger carrying, stepping, nudging, turning/scaling collisions,
// water depth/floating physics, region signed distance, weighted mode selection, and link inheritance.
#include "level_links.hpp"
#include "animation/pose.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace vexxed {

using namespace vector_math;

// CRegion::SignedDistanceToBoundary: negative inside, positive outside.
float LevelLinks::RegionSignedDistance(std::size_t index, const Vector& point) const {
  if (index >= m_regions.size())
    return std::numeric_limits<float>::infinity();
  const Region& region = m_regions[index];
  const Vector local = Transform(region.inverse, point);
  const Vector& scale = m_objects[region.object].state.scale;
  const float minScale = std::max({std::min({std::fabs(scale[0]), std::fabs(scale[1]), std::fabs(scale[2])}), 1e-4f});
  switch (region.shape) {
  case Region::Shape::Box: {
    const float dx = (std::fabs(local[0]) - 0.5f) * std::fabs(scale[0]);
    const float dy = (std::fabs(local[1]) - 0.5f) * std::fabs(scale[1]);
    const float dz = (std::fabs(local[2]) - 0.5f) * std::fabs(scale[2]);
    const float outside = std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f), std::max(dz, 0.0f));
    return outside > 0 ? outside : std::max({dx, dy, dz});
  }
  case Region::Shape::Sphere:
    return (Length(local) - 0.5f) * minScale;
  case Region::Shape::Cylinder: {
    const float radial = (std::hypot(local[0], local[2]) - 0.5f) * std::min(std::fabs(scale[0]), std::fabs(scale[2]));
    const float vertical = (std::fabs(local[1]) - 0.5f) * std::fabs(scale[1]);
    const float outside = std::hypot(std::max(radial, 0.0f), std::max(vertical, 0.0f));
    return outside > 0 ? outside : std::max(radial, vertical);
  }
  case Region::Shape::Mesh:
    return IsInRegion(index, point) ? -0.5f : 0.5f;
  }
  return 0;
}

// CActor::HandleDamage / SetHealth / UpdateHealth: enforces minDamage and clamps to [0, maxHealth].
bool LevelLinks::DamageObject(std::size_t object, float amount, Output& output, std::size_t source) {
  if (object >= m_objects.size() || amount <= 0)
    return false;
  State& state = m_objects[object].state;
  const LinkedLevel::Object& def = m_level.objects[object];
  const float maxHp = state.maxHealth > 0 ? state.maxHealth : def.maxHealth.value_or(def.type->maxHealth);
  const float minDmg = state.minDamage > 0 ? state.minDamage : def.minDamage.value_or(def.type->minDamage);
  if (state.health <= 0 && maxHp > 0)
    state.health = def.health.value_or(def.type->health);
  if (!state.IsActive() || state.health <= 0 || amount < minDmg)
    return false;
  const OutputInUse inUse(*this, output);
  state.health = std::clamp(state.health - amount, 0.0f, maxHp > 0 ? maxHp : state.health);
  LinkTrigger trigger;
  trigger.kind = CauseKind::Damaged;
  trigger.health = state.health;
  trigger.other = source == kNone ? 0 : OtherOf(source);
  Handle(object, trigger);
  if (state.health <= 0) {
    trigger.kind = CauseKind::Died;
    Handle(object, trigger);
  }
  return true;
}

// CLevel::DamageActors & DamageActorsWithinRadiusOfParticle
void LevelLinks::DamageInRadius(const Vector& center, float radius, float amount, Output& output, std::size_t source) {
  if (radius <= 0 || amount <= 0)
    return;
  const OutputInUse inUse(*this, output);
  for (std::size_t i = 1; i < m_objects.size(); ++i) {
    if (i == source || i == m_vexx.object)
      continue;
    const State& state = m_objects[i].state;
    if (!state.IsActive())
      continue;
    const LinkedLevel::Type& type = *m_level.objects[i].type;
    const float reach = radius + std::max({type.hitRadius, type.fallRadius, type.flyRadius, 0.3f});
    if (Length(state.position - center) > reach)
      continue;
    if (type.creature) {
      output.HurtCreature(i, amount);
    } else if (state.health > 0 || m_level.objects[i].health.value_or(type.health) > 0) {
      DamageObject(i, amount, output, source);
    }
  }
}

// CLevel::FindUpdateReferencePoint / ListUpdatingActors
Vector LevelLinks::UpdateReferencePoint() const {
  return m_vexx.object != kNone ? m_vexx.middle : m_vexx.eye.value_or(Vector{});
}

bool LevelLinks::IsWithinUpdateDistance(std::size_t object) const {
  if (object >= m_objects.size())
    return false;
  const LinkedLevel::Object& def = m_level.objects[object];
  const std::uint32_t flags = def.updateFlags.value_or(def.type->updateFlags);
  if ((flags & 1) != 0) // always updates
    return true;
  const float limit = def.updateDistance.value_or(def.type->updateDistance);
  if (limit <= 0)
    return true;
  return Length(m_objects[object].state.position - UpdateReferencePoint()) <= limit;
}

// CActor::ShouldBeCarriedBy / AddPassenger / RemovePassenger / SetCarrier
bool LevelLinks::ShouldBeCarriedBy(std::size_t passenger, std::size_t carrier) const {
  if (passenger == carrier || passenger >= m_objects.size() || carrier >= m_objects.size())
    return false;
  return m_objects[passenger].state.IsActive() && m_objects[carrier].state.IsActive();
}

void LevelLinks::AddPassenger(std::size_t carrier, std::size_t passenger) {
  if (!ShouldBeCarriedBy(passenger, carrier))
    return;
  RemovePassenger(carrier, passenger);
  m_passengers.emplace_back(carrier, passenger);
}

void LevelLinks::RemovePassenger(std::size_t carrier, std::size_t passenger) {
  std::erase_if(m_passengers, [&](const auto& pair) { return pair.first == carrier && pair.second == passenger; });
}

void LevelLinks::CarryPassengers(std::size_t carrier, const Matrix& delta) {
  for (const auto& [owner, passenger] : m_passengers) {
    if (owner != carrier || !m_objects[passenger].state.IsActive())
      continue;
    State& state = m_objects[passenger].state;
    state.position = Transform(delta, state.position);
    SetPlace(passenger);
  }
}

// CActor::MoveWithStepping / UseStep / HandleFailedStep
bool LevelLinks::StepObject(std::size_t object, const Vector& way, float stepHeight, Output& output) {
  if (object >= m_objects.size() || !m_objects[object].state.IsActive())
    return false;
  const OutputInUse inUse(*this, output);
  State& state = m_objects[object].state;
  const LinkedLevel::Type& type = *m_level.objects[object].type;
  const float radius = std::max({type.hitRadius, type.fallRadius, type.flyRadius, 0.25f}) * state.scale[0];
  const auto bump = state.isSolid ? output.FindBump(object, state.position, way, radius) : std::nullopt;
  if (!bump) {
    state.position = state.position + way;
    SetPlace(object);
    return true;
  }
  if (stepHeight > 0 && bump->normal[1] < 0.5f) {
    const Vector raised = state.position + Vector{0, stepHeight, 0};
    if (!output.FindBump(object, state.position, {0, stepHeight, 0}, radius) && !output.FindBump(object, raised, way, radius)) {
      const Vector over = raised + way;
      const auto down = output.FindBump(object, over, {0, -stepHeight * 1.5f, 0}, radius);
      state.position = down ? over + Vector{0, -stepHeight * 1.5f * down->part, 0} : over;
      SetPlace(object);
      return true;
    }
  }
  const Vector contact = state.position + way * bump->part;
  const Vector left = way * (1 - bump->part);
  const Vector slide = left - bump->normal * std::min(Dot(left, bump->normal), 0.0f);
  const auto second = output.FindBump(object, contact, slide, radius);
  state.position = contact + slide * (second ? second->part : 1);
  SetPlace(object);
  Collide(object, bump->object, bump->types);
  return false;
}

// CActor::Nudge / GetShoved / HandleCollisionToActor / HandleCollisionFromActor
void LevelLinks::NudgeObjects(std::size_t a, std::size_t b, Output& output) {
  if (a == b || a >= m_objects.size() || b >= m_objects.size())
    return;
  State &sa = m_objects[a].state, &sb = m_objects[b].state;
  if (!sa.IsActive() || !sb.IsActive())
    return;
  const LinkedLevel::Type &ta = *m_level.objects[a].type, &tb = *m_level.objects[b].type;
  const float ra = std::max({ta.hitRadius, ta.fallRadius, ta.flyRadius, 0.3f}) * sa.scale[0];
  const float rb = std::max({tb.hitRadius, tb.fallRadius, tb.flyRadius, 0.3f}) * sb.scale[0];
  const Vector delta = sa.position - sb.position;
  const float dist = Length(delta), minDist = ra + rb;
  if (dist >= minDist)
    return;
  const Vector normal = dist > 1e-5f ? delta * (1.0f / dist) : Vector{1, 0, 0};
  const float overlap = (minDist - dist) * 0.5f;
  const float ma = std::max(ta.mass, 0.01f), mb = std::max(tb.mass, 0.01f);
  const float rel = Dot(sa.speed - sb.speed, normal);
  if (rel < 0) {
    const float e = std::min(ta.elasticity, tb.elasticity);
    const float j = -(1 + e) * rel / (1 / ma + 1 / mb);
    sa.speed = sa.speed + normal * (j / ma);
    sb.speed = sb.speed - normal * (j / mb);
  }
  sa.position = sa.position + normal * overlap;
  sb.position = sb.position - normal * overlap;
  const OutputInUse inUse(*this, output);
  SetPlace(a);
  SetPlace(b);
  Collide(a, b, 0);
}

// CActor::Turn / ResolveCollision{To,From}SpinningObject
bool LevelLinks::TurnObject(std::size_t object, const Vector& deltaDegrees, Output& output) {
  if (object >= m_objects.size() || !m_objects[object].state.IsActive())
    return false;
  const OutputInUse inUse(*this, output);
  State& state = m_objects[object].state;
  for (std::size_t i = 0; i < 3; ++i)
    state.degrees[i] += deltaDegrees[i];
  SetPlace(object);
  return true;
}

// CActor::Scale / HandleScaleCollisions
bool LevelLinks::ScaleObject(std::size_t object, const Vector& newScale, Output& output) {
  if (object >= m_objects.size() || !m_objects[object].state.IsActive())
    return false;
  const OutputInUse inUse(*this, output);
  State& state = m_objects[object].state;
  state.scale = newScale;
  SetPlace(object);
  for (std::size_t other = 1; other < m_objects.size(); ++other)
    if (other != object && other != m_vexx.object && m_level.objects[other].type->fallRadius > 0)
      NudgeObjects(other, object, output);
  return true;
}

// EstimateDepth & CFloatingPhysics buoyancy for loose objects
float LevelLinks::EstimateDepth(std::size_t object) const {
  if (object >= m_objects.size())
    return 0;
  const Vector& pos = m_objects[object].state.position;
  float deepest = 0;
  for (std::size_t i = 0; i < m_regions.size(); ++i) {
    if (m_level.objects[m_regions[i].object].region.density <= 0)
      continue;
    const float sd = RegionSignedDistance(i, pos);
    if (sd < 0)
      deepest = std::max(deepest, -sd);
  }
  return deepest;
}

void LevelLinks::ApplyFloatingPhysics(std::size_t object, float seconds) {
  State& state = m_objects[object].state;
  const RegionPush push = PushAt(state.position);
  if (push.speed)
    state.speed = *push.speed;
  const float mass = std::max(m_level.objects[object].Mass(), 0.01f);
  state.speed = state.speed + push.force * (seconds / mass) + push.dragForce * (seconds / mass);
  state.position = state.position + push.movement * seconds;
  const float depth = EstimateDepth(object);
  const float density = m_level.objects[object].type->density;
  if (depth > 0 && density > 0) {
    constexpr float kGravity = 9.8f;
    const float buoyancy = std::min(depth, 1.0f) * kGravity / density;
    state.speed[1] += buoyancy * seconds;
    state.speed = state.speed * std::max(1.0f - 2.0f * seconds, 0.0f);
  }
}

// CActor::TakeLinksFrom
void LevelLinks::TakeLinksFrom(std::size_t target, std::size_t source) {
  if (target < m_objects.size() && source < m_objects.size() && target != source)
    m_objects[target].runner = m_objects[source].runner;
}

// CActor::GetModeAnimation / PlayAnyModeAnimation: weighted random pick by FREQ
LinkedLevel::Mode LevelLinks::PickMode(const LinkedLevel::Mode& mode) {
  if (mode.clips.size() <= 1)
    return mode;
  float total = 0;
  for (const auto& clip : mode.clips)
    total += clip.chance;
  if (total <= 0)
    return mode;
  float pick = Random(0, total);
  const LinkedLevel::Mode::Clip* chosen = &mode.clips[0];
  for (const auto& clip : mode.clips) {
    chosen = &clip;
    pick -= clip.chance;
    if (pick < 0)
      break;
  }
  LinkedLevel::Mode out = mode;
  out.animation = chosen->animation;
  out.expressions = chosen->expressions;
  out.speed = chosen->speed;
  out.repeats = chosen->repeats;
  out.backwards = chosen->backwards;
  return out;
}

Matrix PlaceEffect(const EffectStart& effect, const Matrix& object, const Matrix* hotPoint) {
  const Matrix& base = hotPoint ? *hotPoint : object;
  Matrix onlyMoved = kNoChange;
  for (std::size_t i = 0; i < 3; ++i)
    onlyMoved[i][3] = base[i][3];
  if (!effect.usesOffset)
    return effect.isRelative ? base : onlyMoved;
  if (effect.follows)
    return Multiply(effect.isRelative ? base : onlyMoved, PlaceObject(effect.offset, effect.degrees, {1, 1, 1}));
  const Matrix turn = PlaceObject({}, effect.degrees, {1, 1, 1});
  if (effect.isRelative) {
    Matrix place = Multiply(turn, object);
    const Vector pos = Transform(object, effect.offset);
    for (std::size_t i = 0; i < 3; ++i)
      place[i][3] = pos[i];
    return place;
  }
  if (hotPoint)
    return *hotPoint;
  Matrix place = turn;
  for (std::size_t i = 0; i < 3; ++i)
    place[i][3] = object[i][3] + effect.offset[i];
  return place;
}

Matrix PlaceEffect(const EffectStart& effect, const LinkedLevel& level) {
  if (effect.target >= level.objects.size())
    return kNoChange;
  const LinkedLevel::Object& object = level.objects[effect.target];
  if (effect.hotPoint < 0)
    return PlaceEffect(effect, object.place, nullptr);
  const Matrix hotPoint = PlaceHotPoint(*object.type, static_cast<std::size_t>(effect.hotPoint), object.place);
  return PlaceEffect(effect, object.place, &hotPoint);
}

Matrix PlaceHotPoint(const LinkedLevel::Type& type, std::size_t hotPoint, const Matrix& object, const Character* character,
                     const std::vector<Matrix>& bones) {
  if (hotPoint >= type.hotPoints.size()) {
    const std::size_t shape = hotPoint - type.hotPoints.size();
    Matrix local = kNoChange;
    if (shape < type.balls.size())
      for (std::size_t i = 0; i < 3; ++i)
        local[i][3] = type.balls[shape].middle[i];
    else if (shape < type.touchBalls.size())
      for (std::size_t i = 0; i < 3; ++i)
        local[i][3] = type.touchBalls[shape].middle[i];
    else
      return kNoChange;
    return Multiply(object, local);
  }
  const LinkedLevel::HotPoint& point = type.hotPoints[hotPoint];
  Matrix local = kNoChange;
  for (std::size_t i = 0; i < 3; ++i)
    local[i][3] = point.position[i];
  if (point.bone < 0 || !type.isCharacter)
    return Multiply(object, local);
  const auto bone = static_cast<std::size_t>(point.bone);
  if (character && bone < bones.size() && bone < character->bones.size()) {
    local = bones[bone];
    const Vector placed = PlaceOnBone(*character, bones, bone, point.position);
    for (std::size_t i = 0; i < 3; ++i)
      local[i][3] = placed[i];
  }
  local[1][3] += type.ground;
  return Multiply(object, local);
}

// CLevel::TriggerClockEvents: whenever the minute changes. As time goes by that is once for all the minutes of a frame
// (CLevel::UpdateClock). When a link has set the time, as a sundial does, the clock goes there minute by minute, the shorter way
// round, and the links hear of every minute (CLevel::SetTimeOfDay): so a range that the jump passes over still begins and ends.
void LevelLinks::UpdateDay() {
  constexpr int kDayMinutes = 24 * 60;
  const int minute = std::clamp(static_cast<int>(m_day * kDayMinutes), 0, kDayMinutes - 1);
  const bool steps = std::exchange(m_stepsDay, false) && m_minute >= 0;
  if (minute == m_minute)
    return;
  const int forwards = ((minute - m_minute) % kDayMinutes + kDayMinutes) % kDayMinutes;
  const int step = !steps ? forwards : forwards > kDayMinutes / 2 ? -1 : 1;
  while (m_minute != minute) {
    const int before = std::exchange(m_minute, m_minute < 0 ? minute : ((m_minute + step) % kDayMinutes + kDayMinutes) % kDayMinutes);
    LinkTrigger trigger;
    trigger.kind = CauseKind::TimeOfDayRange;
    trigger.previous = before;
    trigger.value = m_minute;
    for (const std::size_t object : m_dayObjects)
      Handle(object, trigger);
    trigger.kind = CauseKind::TimeOfDay;
    for (const std::size_t object : m_dayObjects)
      Handle(object, trigger);
  }
}

} // namespace vexxed
