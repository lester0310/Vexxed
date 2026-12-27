#include "ring_game.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {
constexpr float kPi = 3.14159265f, kStep = Vexx::kStep;
constexpr float kRingRadius = 0.209f, kBody = 0.3f; // of a ring, and of the three balls that are the body of Vexx
constexpr std::array kHeights{-0.32f, -0.02f, 0.26f};

bool IsKnocked(Vexx::Action action) { return action == Vexx::Action::KnockedBack; }
bool IsStunned(Vexx::Action action) { return action >= Vexx::Action::Flinch && action <= Vexx::Action::GetUp; }
bool IsSlash(Vexx::Action action) { return action >= Vexx::Action::Slash1 && action <= Vexx::Action::Slash3; }

// AttackModeToAttackStrLevel; 0: it does not fight back
int StrengthOf(Vexx::Action action) { return IsSlash(action) ? 1 : action == Vexx::Action::Uppercut ? 2 : 0; }

AttackKind KindOf(Vexx::Action action) {
  using Action = Vexx::Action;
  switch (action) {
  case Action::Slash1: return AttackKind::Slash1;
  case Action::Slash2: return AttackKind::Slash2;
  case Action::Slash3: return AttackKind::Slash3;
  case Action::Uppercut: return AttackKind::Uppercut;
  case Action::FlareKick: return AttackKind::Kick;
  default: return AttackKind::None;
  }
}

bool TouchesBody(const Vector& body, const Vector& point, float radius) {
  const float reach = kBody + radius;
  return std::any_of(kHeights.begin(), kHeights.end(), [&](float height) {
    const Vector way = point - body - Vector{0, height, 0};
    return Dot(way, way) < reach * reach;
  });
}

// Whether the one who is struck flinches, or `flies` away. False: nothing happens to him
bool Moves(Vexx::Action attack, bool& flies) {
  flies = attack == Vexx::Action::Slash3 || attack == Vexx::Action::Uppercut || attack == Vexx::Action::FlareKick;
  return flies || attack == Vexx::Action::Slash1 || attack == Vexx::Action::Slash2;
}

Vector NearestOnWay(const Vector& from, const Vector& to, const Vector& point) {
  const Vector way = to - from;
  const float length = Dot(way, way);
  return length > 0 ? from + way * std::clamp(Dot(point - from, way) / length, 0.0f, 1.0f) : from;
}
} // namespace

// -- The arena -------------------------------------------------------------------------------------------------------------

bool RingGame::Round::Contains(const Vector& point) const {
  return FlatSquare(point, middle) <= radius * radius && std::fabs(point[1] - middle[1]) <= half;
}

std::optional<RingGame> RingGame::Find(const LinkedLevel& level, int rounds, std::uint32_t seed) {
  RingGame game;
  game.m_random.seed(seed);
  std::array<std::optional<Vector>, 6> points;
  std::optional<Round> arena;
  const auto round = [](const LinkedLevel::Object& object) { return Round{object.position, object.scale[0] / 2, object.scale[1] / 2}; };
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const auto& object = level.objects[i];
    if (object.type->referee) {
      game.m_referee = i;
      game.m_middle = object.position;
    } else if (SameName(object.name, "ArenaRegion")) {
      arena = round(object);
    } else if (SameName(object.name, "ArenaHole")) {
      game.m_hole = round(object);
    }
    for (std::size_t point = 0; point < points.size(); ++point)
      if (SameName(object.name, "VexxPoint" + std::to_string(point + 1)))
        points[point] = object.position;
  }
  if (game.m_referee == kNone || !arena)
    return std::nullopt;
  game.m_arena = *arena;
  if (!level.ways.IsEmpty())
    game.m_ways = &level.ways;

  const TextPart& settings = *level.objects[game.m_referee].type->referee;
  const auto read = [&](const char* name, float& value) {
    if (const TextPart* part = settings.Find(name))
      value = static_cast<float>(part->Number(value));
  };
  const auto count = [&](const char* name, int& value) {
    constexpr double kMost = 50;
    if (const TextPart* part = settings.Find(name))
      value = static_cast<int>(std::clamp(part->Number(value), 0.0, kMost));
  };
  read("rtl", game.m_lostBySmash);
  read("rtl2", game.m_lostByOthers);
  read("sprd", game.m_farthest);
  if (game.m_hole)
    read("excluderadius", game.m_nearest);
  read("rvbs", game.m_ringSpeed);
  read("rvrg", game.m_ringSpeedRange);
  count("minringcount", game.m_fewest);
  count("waveringcount", game.m_wave);
  read("knockupstrong", game.m_knockUp);
  read("uppercutknockaway", game.m_uppercutKnock);
  read("punch3knockaway", game.m_slashKnock);
  game.m_farthest = std::max(game.m_farthest, game.m_nearest);
  game.m_ringSpeedRange = std::max(game.m_ringSpeedRange, 0.0f);

  const int shadows = game.StartingShadows(rounds);
  for (std::size_t i = 0; i < points.size(); ++i) {
    if (!points[i])
      continue;
    game.m_points.push_back(*points[i]);
    if (static_cast<int>(i) >= shadows)
      continue;
    Shadow shadow;
    shadow.home = *points[i];
    shadow.body.position = shadow.goal = shadow.home + Vector{0, kAboveGround, 0};
    shadow.body.yaw = YawTo(shadow.home, game.m_middle);
    game.m_shadows.push_back(shadow);
  }
  return game;
}

// -- Rings -----------------------------------------------------------------------------------------------------------------

bool RingGame::IsRingOut(const Vector& position) const {
  return IsOut(position) || !m_arena.Contains(position) || (m_hole && m_hole->Contains(position));
}

void RingGame::AddRing(const Level& level, const Ring& ring) {
  const std::size_t object = level.appear(ring.position);
  if (object == kNone)
    return;
  std::erase_if(m_rings, [&](const Ring& one) { return one.object == object; });
  m_rings.push_back(ring);
  m_rings.back().object = object;
}

void RingGame::DropRing(const Level& level) {
  const float angle = Random(0, 2 * kPi), distance = Random(m_nearest, m_farthest);
  AddRing(level, {kNone, m_middle + Vector{std::cos(angle) * distance, 0, std::sin(angle) * distance}, {0, Random(0, m_ringSpeed), 0}});
}

// It hardly bounces, and lies still soon.
void RingGame::MoveRing(const Level& level, Ring& ring) const {
  constexpr float kGravity = 9.8f, kElasticity = 0.2f, kFriction = 1, kFlat = 0.7f, kStill = 0.3f;
  if (ring.rests)
    return;
  ring.speed[1] -= kGravity * kStep;
  const Vector way = ring.speed * kStep;
  const auto hit = level.solids.FindHit(ring.position, way, kRingRadius);
  ring.position = ring.position + way * (hit ? hit->fraction : 1);
  level.move(ring.object, ring.position);
  if (!hit)
    return;
  ring.isThrown = false;
  const Vector normal = hit->normal;
  const float into = -Dot(ring.speed, normal);
  if (into <= 0)
    return;
  const Vector along = ring.speed + normal * into;
  const float speed = Length(along), left = std::max(speed - kFriction * into, 0.0f);
  ring.speed = normal * (into * kElasticity) + (speed > 0 ? along * (left / speed) : Vector{});
  ring.rests = normal[1] > kFlat && Length(ring.speed) < kStill;
}

void RingGame::UpdateRings(const Level& level, const Vexx& vexx) {
  if (IsOver()) {
    for (const Ring& ring : m_rings)
      level.remove(ring.object, RingEnd::Lost);
    m_rings.clear();
    return;
  }
  if (static_cast<int>(m_rings.size()) < m_fewest)
    for (int i = 0; i < m_wave; ++i)
      DropRing(level);
  std::erase_if(m_rings, [&](Ring& ring) {
    MoveRing(level, ring);
    if (IsRingOut(ring.position)) {
      level.remove(ring.object, RingEnd::Lost);
      return true;
    }
    if (ring.isThrown)
      return false;
    const auto takes = [&](Player& player, const Vexx& body, RingEnd end) {
      if (player.outFor >= 0 || !TouchesBody(body.position, ring.position, kRingRadius))
        return false;
      ++player.points;
      level.remove(ring.object, end);
      return true;
    };
    return takes(m_vexx, vexx, RingEnd::TakenByVexx) ||
           std::any_of(m_shadows.begin(), m_shadows.end(), [&](Shadow& shadow) { return takes(shadow, shadow.body, RingEnd::TakenByShadow); });
  });
}

// CalculateRingsClosestToPlayers. A shadow leaves a ring to another one that wants it. In the original it only looks at itself there.
void RingGame::FindRings() {
  constexpr float kHighest = 3;
  for (Shadow& shadow : m_shadows) {
    shadow.ring = kNone;
    float least = 0;
    for (const Ring& ring : m_rings) {
      const Vector way = ring.position - shadow.body.position;
      const float distance = Dot(way, way);
      if (ring.position[1] >= kHighest || (shadow.ring != kNone && distance >= least) ||
          std::any_of(m_shadows.begin(), m_shadows.end(), [&](const Shadow& other) { return &other != &shadow && other.ring == ring.object; }))
        continue;
      shadow.ring = ring.object;
      shadow.goal = ring.position;
      least = distance;
    }
  }
}

// ScatterPlayerRings: at least one of them
void RingGame::Scatter(const Level& level, Player& player, const Vector& position, AttackKind kind) {
  constexpr float kAbove = 0.85f;
  const bool isOther = kind == AttackKind::Slash3 || kind == AttackKind::Uppercut || kind == AttackKind::Kick;
  const float percent = kind == AttackKind::Pound ? m_lostBySmash : isOther ? m_lostByOthers : 0;
  if (percent <= 0 || player.points <= 0 || !ShowsPoints())
    return;
  const int lost = std::clamp(static_cast<int>(static_cast<float>(player.points) * percent / 100), 1, player.points);
  player.points -= lost;
  for (int i = 0; i < lost; ++i) {
    const auto speed = [&] { return Random(m_ringSpeed, m_ringSpeed + m_ringSpeedRange); };
    const float angle = Random(0, 2 * kPi), away = speed();
    AddRing(level, {kNone, position + Vector{0, kAbove, 0}, {std::sin(angle) * away, speed(), std::cos(angle) * away}, true});
  }
}

// -- Blows -----------------------------------------------------------------------------------------------------------------

void RingGame::Follow(Fighter& fighter, const Vexx& body, int& attacks) {
  fighter.time += kStep;
  if (body.action == fighter.action)
    return;
  fighter.action = body.action;
  fighter.time = 0;
  fighter.attack = ++attacks;
}

// DetermineAttackResult. Two equal attacks count against both only if they began at almost the same time.
RingGame::Outcome RingGame::Compare(const Fighter& struck, const Fighter& attacker) {
  constexpr float kSameTime = 0.5f;
  const int own = StrengthOf(struck.action), other = StrengthOf(attacker.action);
  if (own == 0 || other == 0 || own < other)
    return Outcome::Works;
  if (own > other)
    return Outcome::Defended;
  return std::fabs(struck.time - attacker.time) < kSameTime ? Outcome::Both : Outcome::Works;
}

// KnockPlayerBack. The original scales the way of the third slash twice along x, and not at all along z.
Vector RingGame::Throw(const Vexx& attacker, Vexx::Action attack) const {
  constexpr float kWeak = 5, kFastest = 30; // the first one of the referee's type, the second one of Vexx
  const Vector ahead = attacker.Forward();
  if (attack == Vexx::Action::Slash1 || attack == Vexx::Action::Slash2)
    return {ahead[0], kWeak, ahead[2]};
  const float away = attack == Vexx::Action::Uppercut ? m_uppercutKnock : attack == Vexx::Action::Slash3 ? m_slashKnock : 1;
  const Vector speed = {ahead[0] * away, m_knockUp, ahead[2] * away};
  return speed * std::min(kFastest / std::max(Length(speed), 1.0f), 1.0f);
}

// NotifyOfPlayerDamage
void RingGame::StrikeShadow(const VexxSettings& settings, const Level& level, Shadow& shadow, const Vexx& vexx, const Blow& blow) {
  if (shadow.outFor >= 0 || shadow.struckBy == blow.number || !TouchesBody(shadow.body.position, NearestOnWay(blow.from, blow.to, shadow.body.position), blow.radius))
    return;
  shadow.struckBy = blow.number;
  Scatter(level, shadow, shadow.body.position, blow.kind);
  if (IsKnocked(shadow.body.action))
    return;
  bool flies = false;
  switch (Compare(shadow, m_fighter)) {
  case Outcome::Both:
    m_knock = Knock{shadow.body.position, Throw(shadow.body, shadow.action)};
    shadow.body.Knock(settings, vexx.position, Throw(vexx, m_fighter.action));
    break;
  case Outcome::Defended: m_knock = Knock{shadow.body.position, std::nullopt}; return;
  case Outcome::Works:
    if (!Moves(m_fighter.action, flies))
      return;
    shadow.body.Knock(settings, vexx.position, flies ? std::optional(Throw(vexx, m_fighter.action)) : std::nullopt);
    break;
  }
  shadow.presses.clear();
}

// Here the blow is a ball in front of the shadow, and not one at each claw.
void RingGame::StrikeVexx(const VexxSettings& settings, const Level& level, Shadow& shadow, const Vexx& vexx) {
  constexpr float kBegins = 0.1f, kEnds = 0.35f, kAhead = 0.6f, kRadius = 0.5f;
  const AttackKind kind = KindOf(shadow.action);
  if (kind == AttackKind::None || shadow.time < kBegins || shadow.time > kEnds || shadow.outFor >= 0 || m_vexx.outFor >= 0 ||
      m_fighter.struckBy == shadow.attack || !TouchesBody(vexx.position, shadow.body.position + shadow.body.Forward() * kAhead, kRadius))
    return;
  m_fighter.struckBy = shadow.attack;
  Scatter(level, m_vexx, vexx.position, kind);
  if (IsKnocked(vexx.action))
    return;
  bool flies = false;
  switch (Compare(m_fighter, shadow)) {
  case Outcome::Both:
    m_knock = Knock{shadow.body.position, Throw(shadow.body, shadow.action)};
    shadow.body.Knock(settings, vexx.position, Throw(vexx, m_fighter.action));
    shadow.presses.clear();
    break;
  case Outcome::Defended:
    shadow.body.Knock(settings, vexx.position);
    shadow.presses.clear();
    break;
  case Outcome::Works:
    if (Moves(shadow.action, flies))
      m_knock = Knock{shadow.body.position, flies ? std::optional(Throw(shadow.body, shadow.action)) : std::nullopt};
    break;
  }
}

// -- What a shadow does ----------------------------------------------------------------------------------------------------

// Without a ring: the nearest point, or one that is less near but for which he turns less
Vector RingGame::FindPoint(const Vexx& body) const {
  Vector best = body.position;
  float distance = -1, angle = 0;
  for (const Vector& point : m_points) {
    const float far = FlatSquare(body.position, point), turn = Turn(body.yaw, YawTo(body.position, point));
    if (distance >= 0 && (far >= distance || turn >= angle))
      continue;
    best = point;
    distance = far;
    angle = turn;
  }
  return best;
}

// Hitting Vexx is only worth it when he is right there, and one shadow at a time does it.
bool RingGame::StartFight(Shadow& shadow, const Vexx& vexx) {
  constexpr float kNear = 0.85f * 0.85f;
  if (m_vexx.outFor >= 0 || FlatSquare(shadow.body.position, vexx.position) >= kNear ||
      std::any_of(m_shadows.begin(), m_shadows.end(), [](const Shadow& other) { return other.fightsVexx; }) || !HappensWith(75))
    return false;
  if (!vexx.onGround ? HappensWith(69) : HappensWith(60))
    shadow.presses = {{Button::Jump, vexx.onGround ? 0.25f : 0.35f}, {Button::Kick, 0}};
  else if (vexx.onGround)
    shadow.presses.assign(3, {Button::Attack, 0.1f});
  else
    return false;
  shadow.fightsVexx = true;
  shadow.goal = vexx.position;
  shadow.speed = kSlow; // only to turn to him
  return true;
}

// The way points lead around the hole.
void RingGame::ChooseWay(Shadow& shadow) {
  if (!m_ways)
    return;
  const Vector& here = shadow.body.position;
  const std::size_t from = m_ways->Nearest(here), to = m_ways->Nearest(shadow.goal);
  if (from == to) {
    shadow.way.clear();
    return;
  }
  if (shadow.wayEnd != to || shadow.way.empty()) {
    shadow.way = m_ways->FindWay(from, to);
    shadow.wayEnd = to;
  }
  if (!shadow.way.empty() && m_ways->IsAt(here, shadow.way.front()))
    shadow.way.erase(shadow.way.begin());
  if (!shadow.way.empty())
    shadow.goal = (*m_ways)[shadow.way.front()].position;
}

// CChaseState::Update
void RingGame::Think(Shadow& shadow, const Vexx& vexx) {
  constexpr float kNearest = 3.5f * 3.5f, kFarthest = 5 * 5, kAhead = 0.20943952f, kBeside = 1.527163f, kStillBeside = 1.6144296f, kThere = 0.5f * 0.5f;
  const Vexx& body = shadow.body;
  if (!shadow.presses.empty())
    return;
  shadow.fightsVexx = false;
  if (body.IsHanging()) {
    shadow.presses = {{Button::Jump, 0.1f}};
    return;
  }
  if (IsStunned(body.action) || !body.onGround || StartFight(shadow, vexx))
    return;
  shadow.speed = kFast;
  if (shadow.ring == kNone) {
    shadow.goal = FindPoint(body);
    if (FlatSquare(body.position, shadow.goal) < kThere)
      shadow.speed = 0;
  } else if (const float distance = FlatSquare(body.position, shadow.goal); // a long jump past the hole
             m_hole && distance > kNearest && distance < kFarthest && Turn(body.yaw, YawTo(body.position, shadow.goal)) < kAhead) {
    if (const float angle = Turn(body.yaw, YawTo(body.position, m_hole->middle)); angle > kBeside && angle < kStillBeside) {
      shadow.presses = {{Button::Crouch, 0.1f}, {Button::LongJump, 0.25f}};
      return;
    }
  }
  ChooseWay(shadow);
}

// Each button is pressed until it has an effect, but not for long.
VexxControls RingGame::PressButtons(Shadow& shadow) {
  constexpr float kLongest = 0.6f;
  VexxControls controls;
  controls.forward = shadow.speed;
  if (shadow.presses.empty())
    return controls;
  using Action = Vexx::Action;
  Press& press = shadow.presses.front();
  const Action now = shadow.body.action;
  const bool isNew = shadow.time < press.time; // he began this after the button was pressed
  switch (press.button) {
  case Button::Jump:
  case Button::LongJump:
    press.isDone = press.isDone || (isNew && !shadow.body.onGround);
    controls.jump = !press.isDone;
    controls.jumpHeld = true;
    controls.crouchHeld = press.button == Button::LongJump;
    break;
  case Button::Crouch:
    press.isDone = controls.crouchHeld = true;
    break;
  case Button::Attack:
    press.isDone = press.isDone || (isNew && IsSlash(now));
    controls.attack = !press.isDone;
    break;
  case Button::Kick:
    press.isDone = press.isDone || now == Action::FlareKick;
    controls.attack = !press.isDone;
    break;
  }
  press.time += kStep;
  if (press.time > (press.isDone ? press.seconds : kLongest))
    shadow.presses.erase(shadow.presses.begin());
  return controls;
}

// -- Everything together ---------------------------------------------------------------------------------------------------

void RingGame::Step(const VexxSettings& settings, const Level& level, const Vexx& vexx) {
  if (!m_start)
    m_start = vexx.position;
  AdvanceRound();
  int unused = 0; // the blows of Vexx have their own numbers
  Follow(m_fighter, vexx, unused);
  for (Shadow& shadow : m_shadows)
    Follow(shadow, shadow.body, m_attacks);
  for (const Blow& blow : m_blows)
    for (Shadow& shadow : m_shadows)
      if (ShowsPoints())
        StrikeShadow(settings, level, shadow, vexx, blow);
  m_blows.clear();
  if (ShowsPoints())
    for (Shadow& shadow : m_shadows)
      StrikeVexx(settings, level, shadow, vexx);
  UpdateRings(level, vexx);
  FindRings();

  if (ComesBack(m_vexx, IsOut(vexx.position))) {
    m_vexx.outFor = -1;
    m_return = *m_start + Vector{0, kReturnsAbove, 0};
  }
  for (Shadow& shadow : m_shadows) {
    if (ComesBack(shadow, IsOut(shadow.body.position))) {
      const float yaw = shadow.body.yaw;
      shadow.body = Vexx();
      shadow.body.position = shadow.home + Vector{0, kReturnsAbove, 0};
      shadow.body.yaw = yaw;
      shadow.outFor = -1;
      shadow.speed = 0;
      shadow.presses.clear();
      shadow.way.clear();
      shadow.fightsVexx = false;
    }
    if (shadow.outFor > 1)
      continue; // far below
    VexxControls controls;
    if (ShowsPoints() && shadow.outFor < 0) {
      constexpr int kFrames = 30; // one chance in so many
      if (shadow.body.CanKickOutOfBlow() && std::uniform_int_distribution<int>(1, kFrames)(m_random) == 1)
        shadow.body.KickOutOfBlow(settings);
      Think(shadow, vexx);
      controls = PressButtons(shadow);
    }
    shadow.body.Step(settings, level.solids, controls, controls.forward > 0 ? YawTo(shadow.body.position, shadow.goal) : shadow.body.yaw);
  }
}

void RingGame::Update(const VexxSettings& settings, const Level& level, const Vexx& vexx, float seconds) {
  Repeat(seconds, [&] { Step(settings, level, vexx); });
}

} // namespace vexxed
