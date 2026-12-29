// Balls that Vexx can strike and push, such as the football in Timberdale: a creature of the plain kind with a model, and without a will.
// See CPlayerAttack::BounceVictimBack in PlayerAttack.cpp of Vexx Decompiled. They roll like snowballs, see LevelLinks::Roll in pickups.cpp.
//
// Decision: how Vexx pushes a ball with his body is the port's own, simple version: both have a mass, and the ball springs away from him.
#include "level_links.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {

constexpr float kBodyRadius = 0.3f, kBodyLow = -0.32f, kBodyHigh = 0.26f; // of Vexx, as in player/vexx_body.hpp

Vector NearestOnLine(const Vector& from, const Vector& to, const Vector& point) {
  const Vector way = to - from;
  const float square = Dot(way, way);
  return from + way * (square > 0 ? std::clamp(Dot(point - from, way) / square, 0.0f, 1.0f) : 0);
}

} // namespace

float LevelLinks::BallRadius(std::size_t object) const { return m_level.objects[object].type->fallRadius * m_objects[object].state.scale[0]; }

void LevelLinks::StrikeBalls(const BallBlow& blow, const LinkTrigger& trigger, Output& output) {
  const OutputInUse inUse(*this, output);
  for (Ball& ball : m_balls) {
    State& state = m_objects[ball.object].state;
    const Vector between = state.position - NearestOnLine(blow.from, blow.to, state.position);
    if (ball.struck == blow.number || !state.IsSolid() || Length(between) > blow.radius + BallRadius(ball.object))
      continue;
    ball.struck = blow.number;
    if (blow.back != 0 || blow.up != 0) {
      const Vector away = state.position - blow.to;
      const Vector way = blow.isFromPoint ? Direction({away[0], 0, away[2]}, blow.forward) : blow.forward;
      state.speed = way * blow.back + Vector{0, blow.up, 0};
    }
    Handle(ball.object, trigger); // its links let it go, if it was held
    Work(ball.object);
  }
}

// His body pushes them.
void LevelLinks::PushBalls() {
  constexpr float kVexxMass = 25; // from jinx.atr
  if (m_vexx.object == kNone)
    return;
  for (Ball& ball : m_balls) {
    State& state = m_objects[ball.object].state;
    const float reach = kBodyRadius + BallRadius(ball.object);
    const Vector from = NearestOnLine(m_vexx.middle + Vector{0, kBodyLow, 0}, m_vexx.middle + Vector{0, kBodyHigh, 0}, state.position);
    const Vector between = state.position - from;
    const bool touches = state.IsSolid() && Length(between) < reach;
    const bool isNew = touches && !ball.isTouched;
    ball.isTouched = touches;
    if (!touches)
      continue;
    const LinkedLevel::Type& type = *m_level.objects[ball.object].type;
    const Vector normal = Direction(between, {0, 1, 0});
    if (const float into = Dot(m_vexx.velocity - state.speed, normal); into > 0)
      state.speed = state.speed + normal * (into * (1 + type.elasticity) * kVexxMass / (kVexxMass + type.mass));
    if (isNew)
      Handle(ball.object, TriggerByVexx(CauseKind::Collided));
    if (state.heldFor == 0) { // out of his body, but not into a wall
      const Vector way = normal * (reach - Length(between));
      const auto bump = m_output->FindBump(ball.object, state.position, way, BallRadius(ball.object));
      state.position = state.position + way * (bump ? bump->part : 1);
      SetPlace(ball.object);
    }
    Work(ball.object);
  }
  // CBasicPhysics::Nudge between loose balls
  for (std::size_t i = 0; i < m_balls.size(); ++i) {
    State& a = m_objects[m_balls[i].object].state;
    if (!a.IsSolid())
      continue;
    const float ra = BallRadius(m_balls[i].object), ma = std::max(m_level.objects[m_balls[i].object].type->mass, 0.001f);
    for (std::size_t j = i + 1; j < m_balls.size(); ++j) {
      State& b = m_objects[m_balls[j].object].state;
      if (!b.IsSolid())
        continue;
      const Vector between = b.position - a.position;
      const float reach = ra + BallRadius(m_balls[j].object), dist = Length(between);
      if (dist >= reach)
        continue;
      const Vector normal = Direction(between, {1, 0, 0});
      const float mb = std::max(m_level.objects[m_balls[j].object].type->mass, 0.001f);
      const float sa = Dot(a.speed, normal), sb = Dot(b.speed, normal);
      if (sa > sb) {
        const float bounce = std::max(m_level.objects[m_balls[i].object].type->elasticity, m_level.objects[m_balls[j].object].type->elasticity);
        const float diff = (sa - sb) * (1 + bounce);
        a.speed = a.speed - normal * (diff * mb / (ma + mb));
        b.speed = b.speed + normal * (diff * ma / (ma + mb));
        Work(m_balls[i].object);
        Work(m_balls[j].object);
      }
      const float push = (reach - dist) * 0.5f;
      if (a.heldFor == 0) {
        a.position = a.position - normal * push;
        SetPlace(m_balls[i].object);
      }
      if (b.heldFor == 0) {
        b.position = b.position + normal * push;
        SetPlace(m_balls[j].object);
      }
    }
  }
}

// It turns as it rolls over the ground.
void LevelLinks::TurnBall(std::size_t object, const Vector& velocity, float seconds) {
  State& state = m_objects[object].state;
  const Vector axis = Cross({0, 1, 0}, velocity);
  const float speed = Length(axis);
  if (speed < 0.01f)
    return;
  const Vector a = axis * (1 / speed);
  const float angle = speed * seconds / BallRadius(object), c = std::cos(angle), s = std::sin(angle);
  Matrix turn = PlaceObject({}, state.degrees, {1, 1, 1});
  for (std::size_t column = 0; column < 3; ++column) {
    const Vector v = {turn[0][column], turn[1][column], turn[2][column]};
    const Vector turned = v * c + Cross(a, v) * s + a * (Dot(a, v) * (1 - c));
    for (std::size_t row = 0; row < 3; ++row)
      turn[row][column] = turned[row];
  }
  state.degrees = DegreesOf(turn);
}

// AdvanceMovementAlongSlidingPath in PathFollower.cpp, for something that cannot leave its path. The only ones go through everything.
void LevelLinks::SlideOnWire(std::size_t object, float seconds) {
  constexpr float kGravity = 9.8f, kShort = 0.05f; // metres, to find the direction of the path
  const LinkedLevel::PathSlide& slide = m_level.objects[object].slide;
  Object& one = m_objects[object];
  State& state = one.state;
  const LevelPath& path = *one.slidePath;
  const auto direction = [&] {
    return Direction(path.Position(std::min(one.slid + kShort, path.Length())) - path.Position(std::max(one.slid - kShort, 0.0f)), {});
  };
  state.speed[1] -= kGravity * slide.gravity * seconds;
  const float speed = Dot(state.speed, direction());
  const float wanted = one.slid + (slide.push + speed) * seconds;
  one.slid = std::clamp(wanted, 0.0f, path.Length());
  state.speed = one.slid == wanted ? direction() * speed : Vector{}; // PathEndBounce is 0
  if (const Vector to = path.Position(one.slid); to != state.position) {
    state.position = to;
    SetPlace(object);
  }
}

// AdvanceMovementAlongSlidingPath in PathFollower.cpp, for a path that does not say how high it is: a boulder that is driven along it, and
// falls and bounces on its own.
void LevelLinks::SlideAlongPath(std::size_t object, float seconds) {
  constexpr float kGravity = 9.8f, kShort = 0.05f; // metres, to find the direction of the path
  const LinkedLevel::PathSlide& slide = m_level.objects[object].slide;
  Object& one = m_objects[object];
  State& state = one.state;
  const LevelPath& path = *one.slidePath;
  const auto direction = [&](float at) {
    const Vector way = path.Position(std::min(at + kShort, path.Length())) - path.Position(std::max(at - kShort, 0.0f));
    return Direction({way[0], 0, way[2]}, {});
  };
  const auto keepToPath = [&] { // of its speed over the ground, only what goes along the path stays
    const Vector along = direction(one.slid);
    const float up = state.speed[1];
    state.speed = along * Dot(state.speed, along);
    state.speed[1] = up;
  };
  state.speed[1] -= kGravity * m_level.objects[object].type->gravity * seconds;
  keepToPath();
  const float wanted = one.slid + (slide.push + Dot(state.speed, direction(one.slid))) * seconds;
  const float next = std::clamp(wanted, 0.0f, path.Length());
  const Vector before = state.position, to = path.Position(next);
  const Vector way = {to[0] - before[0], state.speed[1] * seconds, to[2] - before[2]};
  Roll(object, way, BallRadius(object), seconds);
  if (!state.IsActive() || state.position == m_level.objects[object].position) // its links have taken it away, or back
    return;
  const Vector flat = {way[0], 0, way[2]};
  const float part = Dot(flat, flat) > 0 ? std::clamp(Dot(state.position - before, flat) / Dot(flat, flat), 0.0f, 1.0f) : 1;
  one.slid += (next - one.slid) * part;
  TurnBall(object, (state.position - before) * (1 / seconds), seconds);
  if (part == 1 && next != wanted) {
    state.speed[0] = state.speed[2] = 0; // PathEndBounce is 0
    if (next > 0 && slide.warpsBack) {
      one.slid = 0;
      one.hasDropped = false;
      state.position = path.Position(0);
      state.speed = {}; // Start
    }
  }
  keepToPath();
  SetPlace(object);
}

} // namespace vexxed
