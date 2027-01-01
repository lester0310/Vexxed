// The part of LevelLinks for objects that throw Vexx or carry him along when he touches them.
#include "level_links.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {

constexpr float kVexxMass = 25; // from jinx.atr

Vector DirectionOr(const Vector& vector, const Vector& other) {
  const float length = Length(vector);
  return length > 1e-6f ? vector * (1 / length) : other;
}

std::array<Vector, 3> FindAxes(BounceSettings::Axes axes, const Matrix& place, Vector away) {
  using Axes = BounceSettings::Axes;
  const Vector up{0, 1, 0};
  switch (axes) {
  case Axes::Object:
  case Axes::Surface: { // nothing in the game uses the surface
    std::array<Vector, 3> out;
    for (std::size_t i = 0; i < 3; ++i)
      out[i] = DirectionOr({place[0][i], place[1][i], place[2][i]}, {i == 0 ? 1.0f : 0, i == 1 ? 1.0f : 0, i == 2 ? 1.0f : 0});
    return out;
  }
  case Axes::Away:
  case Axes::AwayFlat: {
    if (axes == Axes::AwayFlat)
      away[1] = 0;
    const Vector ahead = DirectionOr(away, {0, 0, 1}), side = DirectionOr(Cross(up, ahead), {1, 0, 0});
    return {side, Cross(ahead, side), ahead};
  }
  case Axes::Level: break;
  }
  return {Vector{1, 0, 0}, up, Vector{0, 0, 1}};
}

} // namespace

void BounceSettings::Apply(const TextPart& settings) {
  const auto read = [&](const std::string& name, double now) {
    const TextPart* part = settings.Find(name.c_str());
    const double number = part ? part->Number() : now;
    return std::isfinite(number) ? static_cast<float>(std::clamp(number, -1e6, 1e6)) : 0;
  };
  const auto choose = [&](const std::string& name, auto now, int count) {
    const int number = static_cast<int>(read(name, static_cast<int>(now)));
    return static_cast<decltype(now)>(number >= 0 && number < count ? number : 0);
  };
  const auto bits = [&](const std::string& name, std::uint32_t now) { return static_cast<std::uint32_t>(std::max(read(name, now), 0.0f)); };
  for (std::size_t i = 0; i < pushes.size(); ++i) {
    Push& push = pushes[i];
    const std::string end = i == 0 ? "" : "2";
    push.kind = choose("bouncekind" + end, push.kind, 4);
    push.axes = choose("bouncerelativeto" + end, push.axes, 5);
    for (std::size_t axis = 0; axis < 3; ++axis) {
      const std::string name = std::string(1, "xyz"[axis]) + end;
      push.keeps[axis] = read("bounceadjust" + name, push.keeps[axis]);
      push.adds[axis] = read("bounce" + name, push.adds[axis]);
      push.most[axis] = read("bouncemaxspeed" + name, push.most[axis]);
    }
    push.mostSpeed = read("bouncemaxspeed" + end, push.mostSpeed);
  }
  targets = bits("bouncees", targets);
  nudge = bits("bouncenk", nudge);
  lockTime = read("bouncenp", lockTime);
  pause = read("recharge", pause);
}

// CBounceBehaviour::Apply
Vector Throw(const BounceSettings::Push& push, const Vector& speed, const std::array<Vector, 3>& axes, float mass) {
  const float strength = push.kind == BounceSettings::Kind::ThrowsByMass ? 100 / mass : 1;
  Vector out{};
  for (std::size_t i = 0; i < 3; ++i) {
    float along = Dot(speed, axes[i]) * push.keeps[i] + push.adds[i] * strength;
    if (push.most[i] > 0)
      along = std::clamp(along, -push.most[i], push.most[i]);
    out = out + axes[i] * along;
  }
  const float length = Length(out);
  return push.mostSpeed > 0 && length > push.mostSpeed ? out * (push.mostSpeed / length) : out;
}

// HandleCollisionFromActor
void LevelLinks::UpdateBounces(float seconds) {
  if (m_vexx.belt) { // that of a material. Decision: only sideways. The skins of the drums have one upwards, too, but their objects throw him.
    const auto axes = FindAxes(BounceSettings::Axes::Object, m_objects[m_vexx.belt->object].state.place, {});
    for (std::size_t i = 0; i < 3; ++i)
      m_order.carry = m_order.carry + axes[i] * m_vexx.belt->speed[i];
  }
  constexpr float kResting = -1; // Decision: who only stands on a drum is not thrown again and again.
  for (Bounce& bounce : m_bounces) {
    bounce.untilNext = std::max(bounce.untilNext - seconds, 0.0f);
    const State& state = m_objects[bounce.object].state;
    if (bounce.untilNext > 0 || !state.IsActive() || !Bounces(bounce.object) || m_vexx.object == kNone ||
        std::none_of(m_vexx.touches.begin(), m_vexx.touches.end(), [&](const Touch& touch) { return touch.object == bounce.object; }))
      continue;
    const BounceSettings& settings = *bounce.settings;
    // When he touches it, the ground has already taken his speed.
    Vector speed = m_vexx.velocity;
    if (m_fallSpeed < std::min(speed[1], kResting))
      speed[1] = m_fallSpeed;
    bool isThrown = false;
    for (const BounceSettings::Push& push : settings.pushes) {
      const bool isAway = push.axes == BounceSettings::Axes::Away || push.axes == BounceSettings::Axes::AwayFlat;
      if (push.kind == BounceSettings::Kind::None || (push.kind != BounceSettings::Kind::Carries && !isAway && m_vexx.velocity[1] > 0))
        continue; // on his way up he only just leaves it
      const auto axes = FindAxes(push.axes, state.place, m_vexx.middle - state.position);
      if (push.kind == BounceSettings::Kind::Carries) {
        for (std::size_t i = 0; i < 3; ++i)
          m_order.carry = m_order.carry + axes[i] * push.adds[i];
      } else {
        speed = Throw(push, speed, axes, kVexxMass);
        isThrown = true;
      }
    }
    bounce.untilNext = settings.pause;
    if (isThrown && (settings.nudge & BounceSettings::kKnockedBack) != 0)
      m_order.knock = speed;
    else if (isThrown && Length(speed - m_vexx.velocity) > 0.01f)
      m_order.push = m_order.push + speed - m_vexx.velocity;
    m_order.lockTime = std::max(m_order.lockTime, settings.lockTime);
  }
  // Bounce creatures and loose physics objects when `bouncees` targets non-Vexx kinds.
  if (!m_bounceableReady) {
    m_bounceableReady = true;
    m_bounceable.clear();
    std::uint32_t allTargets = 0;
    for (const Bounce& bounce : m_bounces)
      allTargets |= bounce.settings->targets & ~8u;
    if (allTargets != 0)
      for (std::size_t i = 1; i < m_objects.size(); ++i)
        if ((m_level.objects[i].kinds.value_or(m_level.objects[i].type->kinds) & allTargets) != 0)
          m_bounceable.push_back(i);
  }
  if (m_bounceable.empty())
    return;
  for (Bounce& bounce : m_bounces) {
    const BounceSettings& settings = *bounce.settings;
    const State& state = m_objects[bounce.object].state;
    if (bounce.untilNext > 0 || !state.IsActive() || !state.isOn || (settings.targets & ~8u) == 0)
      continue;
    const float reach = std::max(Length(m_level.objects[bounce.object].type->size) * 0.5f, 1.0f);
    for (const std::size_t i : m_bounceable) {
      if (i == bounce.object || i == m_vexx.object || !m_objects[i].state.IsActive())
        continue;
      const auto& def = m_level.objects[i];
      const std::uint32_t kinds = def.kinds.value_or(def.type->kinds);
      if ((kinds & settings.targets) == 0 || Length(m_objects[i].state.position - state.position) > reach)
        continue;
      Vector vel = m_objects[i].state.speed;
      bool threw = false;
      for (const BounceSettings::Push& push : settings.pushes)
        if (push.kind != BounceSettings::Kind::None && push.kind != BounceSettings::Kind::Carries) {
          vel = Throw(push, vel, FindAxes(push.axes, state.place, m_objects[i].state.position - state.position), std::max(def.Mass(), 1.0f));
          threw = true;
        }
      if (!threw)
        continue;
      if (def.type->creature)
        m_output->PushCreature(i, vel);
      else
        m_objects[i].state.speed = vel;
      bounce.untilNext = settings.pause;
      break;
    }
  }
}

} // namespace vexxed
