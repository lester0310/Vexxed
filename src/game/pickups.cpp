// What Vexx can take (hearts, shards, soul jars, lives, health), and objects that appear while the game runs.
//
// A pickup is an object of the kind 512 with a ball around it. When one of the three balls of Vexx's body touches it, its links
// get the cause "Taken", and they do all the rest: count it, make a sound, let it disappear.
// Objects that appear are chosen from spares, which LinkedLevel::Load adds behind those of the level.
// The rules follow HandleCollisionFromActor in actor_collision_response.cpp and CLinkEventToSpawnActor in
// scene_particles_link_events_suite.cpp of Vexx Decompiled. See docs/notes/hud.md.
#include "level_links.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;

// -- Vexx takes something --------------------------------------------------------------------------------------------------

bool LevelLinks::IsTouched(std::size_t object, const std::vector<LinkedLevel::Ball>& balls) const {
  constexpr float kRadius = 0.3f, kHeights[] = {-0.32f, -0.02f, 0.26f}; // of his body, as in player/vexx_body.hpp
  if (m_vexx.passes)
    return false;
  const State& state = m_objects[object].state;
  for (const LinkedLevel::Ball& ball : balls) {
    // CCollisionGeometry::FindClosestBlockingCollisionFromSphere with the kinds 16: only the shapes that meet other objects. A health
    // pickup has a second one of 2 m for this, which does not stop at the level.
    if ((ball.flags & LinkedLevel::kMeetsObjects) == 0)
      continue;
    const Vector way = m_vexx.middle - Transform(state.place, ball.middle);
    const float reach = kRadius + ball.radius * std::max({state.scale[0], state.scale[1], state.scale[2]});
    for (const float height : kHeights)
      if (const Vector from = way + Vector{0, height, 0}; Dot(from, from) < reach * reach)
        return true;
  }
  return false;
}

// The others that he touches have a surface, and whoever knows that surface has found them.
void LevelLinks::AddTouchedBalls() {
  for (const std::size_t object : m_touchBalls)
    if (m_objects[object].state.IsSolid() && IsTouched(object, m_level.objects[object].type->touchBalls)) {
      m_vexx.touches.push_back({object, 0});
      m_isTouchedByVexx = true;
    }
}

bool LevelLinks::IsCollected(std::size_t pickup) const {
  const auto& [file, item] = m_objects[pickup].own;
  return item != 0 && History(file, item) != 0;
}

void LevelLinks::TakePickups() {
  if (!m_vexx.canTake)
    return;
  for (const std::size_t pickup : m_pickups) {
    const LinkedLevel::Type& type = *m_level.objects[pickup].type;
    if ((type.kinds & LinkedLevel::kPickup) == 0) { // Yabu's fire
      if (!m_objects[pickup].state.IsSolid() || !IsTouched(pickup, type.balls))
        continue;
      m_isTouchedByVexx = true;
      constexpr float kOfMonster = 2;
      const HarmSettings& harm = m_level.objects[pickup].harm;
      m_output->HurtVexx(pickup, harm.HurtsVexx() ? std::max(harm.touch, harm.entry) : kOfMonster, harm.kind);
      if (!harm.HurtsVexx()) // that of the monster explodes
        Handle(pickup, TriggerByVexx(CauseKind::Collided));
      continue;
    }
    // Also a heart that he already has: its links lead him back to the hub.
    if (m_objects[pickup].state.IsSolid() && IsTouched(pickup, type.balls)) {
      m_isTouchedByVexx = true;
      Handle(pickup, TriggerByVexx(CauseKind::Taken));
    }
  }
}

void LevelLinks::RemoveCollected(Output& output) {
  const OutputInUse inUse(*this, output);
  for (const std::size_t pickup : m_pickups)
    if (const State& state = m_objects[pickup].state; state.IsActive() && !state.isSolid && IsCollected(pickup))
      Remove(pickup);
}

std::pair<std::string, int> LevelLinks::ValueOf(std::size_t object, const std::string& file, int item) const {
  const auto& own = m_objects[object].own;
  return {SavedName(file.empty() ? own.file : file), file.empty() && item == 0 ? own.item : item};
}

// CActorInstanceValues
int LevelLinks::InstanceValue(std::size_t object) const {
  return History(m_level.objects[0].type->file, static_cast<int>(m_level.objects[object].id));
}

void LevelLinks::SetInstanceValue(std::size_t object, int value) {
  if (const auto id = static_cast<int>(m_level.objects[object].id); id != 0)
    m_history[{SavedName(m_level.objects[0].type->file), id}] = value;
}

void LevelLinks::ForgetInstanceValues() {
  for (auto& [key, value] : m_history)
    if (key.first.ends_with(".atr"))
      value = 0;
}

// CLevelEntryTasks::Clear, from CJinxedGame::ResetHistories: what he made and left in any level does not come back.
void LevelLinks::ForgetLeftBehind() {
  if (m_leftBehind)
    m_leftBehind->clear();
  if (m_forgetLeftBehind)
    m_forgetLeftBehind();
}

// -- Objects that appear ---------------------------------------------------------------------------------------------------

bool LevelLinks::CanAppear(const std::string& type) const {
  for (std::size_t i = 0; i < m_objects.size(); ++i)
    if ((m_level.objects[i].isSpare || m_objects[i].state.isRemoved) && m_level.objects[i].type->file == type)
      return true;
  return false;
}

void LevelLinks::LetThrough(std::size_t object, Output& output) {
  const OutputInUse inUse(*this, output);
  State next = m_objects[object].state;
  next.isSolid = false;
  ChangeState(object, next);
}

std::size_t LevelLinks::Appear(const std::string& type, const Vector& position, const Vector& degrees, std::size_t maker) {
  const auto isRight = [&](std::size_t i) { return i != maker && m_level.objects[i].type->file == type; };
  auto found = std::find_if(m_spares.begin(), m_spares.end(), [&](std::size_t i) { return isRight(i) && m_objects[i].state.isRemoved; });
  if (found == m_spares.end()) { // the one that has been there longest ends early
    if ((found = std::find_if(m_spares.begin(), m_spares.end(), isRight)) != m_spares.end())
      Remove(*found);
  }
  std::size_t object = kNone;
  if (found != m_spares.end()) {
    object = *found;
    std::rotate(found, found + 1, m_spares.end());
  } else {
    // The button of the Block Puzzle makes new blocks where Vexx has broken some. The old ones come back for them: they are as good as
    // new, and have their shape already.
    constexpr float kSamePlace = 0.01f;
    for (std::size_t i = 0; i < m_objects.size() && object == kNone; ++i)
      if (const auto& gone = m_level.objects[i]; isRight(i) && m_objects[i].state.isRemoved && Length(gone.position - position) < kSamePlace)
        object = i;
    if (object == kNone)
      return kNone;
  }

  const LinkedLevel::Object& from = m_level.objects[object];
  Object& one = m_objects[object];
  one.runner = LinkRunner(&from.links, &from.type->links);
  std::fill(one.counters.begin(), one.counters.end(), 0);
  one.own = from.own;
  one.spawned = one.finger = kNone;
  State next = one.state;
  next.position = position;
  next.degrees = degrees;
  next.scale = from.scale;
  next.spin = next.speed = {};
  next.opacity = from.opacity;
  next.hiddenFor = 0;
  next.isRendered = from.isRendered;
  next.isSolid = from.isSolid;
  next.heldFor = from.heldFor;
  one.state = next;
  SetPlace(object);
  next.place = one.state.place;
  next.isRemoved = false;
  ChangeState(object, next);
  if (const auto& modes = from.type->modes; !modes.empty() && !modes[0].repeats) { // what it does once begins now
    one.state.mode = modes[0].name;
    m_output->SetMode(object, modes[0]);
  }
  Handle(object, CauseKind::Setup);
  LinkTrigger started;
  started.kind = CauseKind::UpdateState;
  started.bits = 1;
  Handle(object, started);
  Work(object);
  return object;
}

std::size_t LevelLinks::Spawn(const std::string& type, const Vector& position, Output& output, const Vector& speed) {
  const OutputInUse inUse(*this, output);
  const std::size_t made = Appear(type, position, {}, kNone);
  if (made != kNone && speed != Vector{})
    m_objects[made].state.speed = speed;
  return made;
}

// CLinkEventToSpawnActor::Apply. Hot points do not matter for those that are supported.
// The same with the camera as the target: rain, snow and sand stay before it.
void LevelLinks::SpawnAtCamera(std::size_t self, const LinkEvent& event) {
  const std::size_t made = Appear(LinkedLevel::SpawnedFile(event), m_vexx.eye.value_or(Vector{}), m_vexx.eyeDegrees, self);
  if (made == kNone)
    return;
  m_objects[made].givenName = event.parameters.Text("name");
  if (std::find(m_atCamera.begin(), m_atCamera.end(), made) == m_atCamera.end())
    m_atCamera.push_back(made);
}

void LevelLinks::FollowCamera() {
  std::erase_if(m_atCamera, [&](std::size_t object) { return m_objects[object].state.isRemoved; });
  if (!m_vexx.eye)
    return;
  for (const std::size_t object : m_atCamera) {
    m_objects[object].state.position = *m_vexx.eye;
    m_objects[object].state.degrees = m_vexx.eyeDegrees;
    SetPlace(object);
  }
}

void LevelLinks::Spawn(std::size_t self, const LinkEvent& event, std::size_t target) {
  const LinkParameters& values = event.parameters;
  const auto read = [&](const char* x, const char* y, const char* z) {
    return Vector{static_cast<float>(values.Number(x)), static_cast<float>(values.Number(y)), static_cast<float>(values.Number(z))};
  };
  const std::size_t from = FindSource(self, event, target, 0), source = from == kNone ? self : from;
  Vector position = PositionOf(target);
  int hotPoint = event.hotPoint;
  const auto& points = m_level.objects[source].type->hotPoints;
  if (hotPoint < 0 && !event.hotPointName.empty()) {
    const auto found = std::find_if(points.begin(), points.end(), [&](const auto& point) { return SameName(point.name, event.hotPointName); });
    if (found != points.end())
      hotPoint = static_cast<int>(found - points.begin());
  }
  if (hotPoint >= 0 && static_cast<std::size_t>(hotPoint) < points.size()) {
    if (const auto moving = m_output ? m_output->FindHotPoint(source, hotPoint) : std::nullopt) {
      position = *moving;
    } else {
      const Matrix place = PlaceHotPoint(*m_level.objects[source].type, static_cast<std::size_t>(hotPoint), m_objects[source].state.place);
      position = {place[0][3], place[1][3], place[2][3]};
    }
  }
  const Vector offset = read("offsetx", "offsety", "offsetz");
  enum { kAdd, kAlongAxes, kAbsolute };
  if (const int kind = values.Integer("pkind"); kind == kAdd)
    position = position + offset;
  else if (kind == kAlongAxes)
    position = position + Rotate(PlaceObject({}, m_objects[source].state.degrees, {1, 1, 1}), offset);
  else if (kind == kAbsolute)
    position = offset;
  enum { kLikeSource, kNoTurn, kOwnTurn, kLikeTarget };
  Vector degrees = read("rotp", "roty", "rotr");
  if (const int kind = values.Integer("rkind"); kind == kLikeSource || kind == kLikeTarget)
    degrees = degrees + m_objects[kind == kLikeSource ? source : target].state.degrees;
  else if (kind != kOwnTurn)
    degrees = {};
  if (const std::size_t made = Appear(LinkedLevel::SpawnedFile(event), position, degrees, self); made != kNone) {
    m_objects[target].spawned = made;
    m_objects[made].givenName = values.Text("name");
    m_objects[made].state.speed = FirstSpeed(event, source, target, made);
    if (SameName(m_level.objects[made].type->code, LinkedLevel::kFireball))
      DropOnVexx(made);
  }
}

// CSpawnOnLevelReloadLinkEvent::Apply. The only level text that uses it names no type of its own, so it is always the target itself.
void LevelLinks::LeaveBehind(std::size_t object) {
  if (!m_leftBehind || !m_level.objects[object].isSpare)
    return;
  const Object& one = m_objects[object];
  std::erase_if(*m_leftBehind, [&](const LeftBehind& left) { return left.own.file == one.own.file && left.own.item == one.own.item; });
  m_leftBehind->push_back({m_level.objects[object].type->file, one.state.position, one.state.degrees, one.own});
}

// CLevelEntryTasks::Execute. Not what he has taken in the meantime.
void LevelLinks::BringBack() {
  if (!m_leftBehind)
    return;
  for (const LeftBehind& left : *m_leftBehind)
    if (left.own.file.empty() || History(left.own.file, left.own.item) == 0)
      if (const std::size_t made = Appear(left.type, left.position, left.degrees, kNone); made != kNone)
        m_objects[made].own = left.own;
}

// CLinkEventToSpawnActor::ApplyVelocity
Vector LevelLinks::FirstSpeed(const LinkEvent& event, std::size_t source, std::size_t target, std::size_t made) const {
  const LinkParameters& values = event.parameters;
  const Vector speed = {static_cast<float>(values.Number("vx")), static_cast<float>(values.Number("vy")), static_cast<float>(values.Number("vz"))};
  const auto turned = [&](std::size_t object, const Vector& way) { return Rotate(PlaceObject({}, m_objects[object].state.degrees, {1, 1, 1}), way); };
  enum { kAsIs, kAsSource, kAsMade, kOfTarget };
  switch (values.Integer("vkind")) {
    case kAsIs:
      return speed;
    case kAsSource:
      return turned(source, speed);
    case kAsMade:
      return turned(made, speed);
    case kOfTarget: { // so many times its speed. No file has this, nor 4, the same but turned with the new object.
      const Vector& other = m_objects[target].state.speed;
      return {other[0] * speed[0], other[1] * speed[1], other[2] * speed[2]};
    }
    default:
      return {};
  }
}

// CYabuSmallFireball::Begin: it falls from high above a place near Vexx. Its own links have made a sign, which lies on the ground there.
void LevelLinks::DropOnVexx(std::size_t fireball) {
  constexpr float kNear = 4.5f, kHeight = 10, kSpeed = -40, kGround = 0.6f, kShortest = 0.1f, kLongest = 0.65f, kInside = 16;
  const float angle = Random(0, 2 * 3.14159265f);
  Vector place = m_vexx.middle + Vector{std::cos(angle) * Random(0, kNear), 0, std::sin(angle) * Random(0, kNear)};
  const auto citadel = std::find_if(m_level.objects.begin(), m_level.objects.end(), [](const auto& object) { return SameName(object.name, "CitadelBounds"); });
  if (citadel != m_level.objects.end()) {
    const Vector way = Vector{place[0], 0, place[2]} - Vector{citadel->position[0], 0, citadel->position[2]};
    if (Length(way) > citadel->scale[0] / 2)
      place = citadel->position + Direction(way, {1, 0, 0}) * kInside;
  }
  Object& one = m_objects[fireball];
  place[1] = kHeight;
  one.state.position = place;
  one.state.speed = {0, kSpeed, 0};
  SetPlace(fireball);
  one.finger = one.spawned;
  if (one.spawned != kNone) {
    m_objects[one.spawned].state.position = {place[0], kGround, place[2]};
    SetPlace(one.spawned);
  }
  State next = one.state;
  next.hiddenFor = Random(kShortest, kLongest);
  ChangeState(fireball, next);
}

// CActor::HandleCollisionToActor: each of the two hears about the other.
void LevelLinks::Collide(std::size_t object, std::size_t other, std::uint32_t types) {
  constexpr std::uint32_t kWorld = 2; // the kind of the ground
  if (other != kNone)
    Handle(other, TriggerBy(object, CauseKind::Collided));
  if (!m_objects[object].state.IsActive())
    return;
  LinkTrigger trigger;
  if (other != kNone)
    trigger = TriggerBy(other, CauseKind::Collided);
  else
    trigger.kinds = kWorld;
  trigger.kind = CauseKind::Collided;
  trigger.bits = types;
  Handle(object, trigger);
}

// It hits something and slides on, as BounceBack of CBasicPhysics lets it. The original takes the friction from the force that presses it to
// the ground; here that is its weight.
void LevelLinks::Roll(std::size_t object, Vector way, float radius, float seconds) {
  const LinkedLevel::Type& type = *m_level.objects[object].type;
  constexpr float kGravity = 9.8f;
  State& state = m_objects[object].state;
  if (type.isBall)
    TurnBall(object, state.speed, seconds);
  float hardest = 0; // how fast it went into what it hit
  std::uint32_t types = 0;
  std::size_t other = kNone;
  // CActor::Update and HandleCollisionToActor: it rides on what it comes down on in this step, if that is made to carry. While it
  // lies still, nothing changes.
  // UpdateBasicPhysics: what rode on something in the last step and does not rise is pressed down a little, so that it stays on it.
  constexpr float kPressed = 0.1f, kRises = 0.01f;
  if (std::erase_if(m_passengers, [&](const auto& pair) { return pair.second == object; }) > 0 && state.speed[1] <= kRises)
    way[1] -= kPressed;
  std::size_t carrier = kNone;
  for (int i = 0; i < 3 && Length(way) > 0; ++i) {
    const auto bump = state.isSolid ? m_output->FindBump(object, state.position, way, radius) : std::nullopt;
    state.position = state.position + way * (bump ? bump->part : 1);
    if (!bump)
      break;
    const Vector& normal = bump->normal;
    constexpr float kUp = 0.01f; // ShouldBeCarriedBy
    if (normal[1] >= kUp && bump->object != kNone && bump->object < m_objects.size() &&
        Carries(m_level.objects[bump->object].kinds.value_or(m_level.objects[bump->object].type->kinds)))
      carrier = bump->object;
    if (const float into = Dot(state.speed, normal); into < 0) {
      hardest = std::max(hardest, -into);
      types |= bump->types;
      other = bump->object != kNone ? bump->object : other;
      const Vector side = state.speed - normal * into;
      const float drop = m_level.objects[object].Friction() * kGravity * m_level.objects[object].Gravity() * std::max(normal[1], 0.0f) * seconds, length = Length(side);
      // A boulder on a path does not bounce off the floor that it first drops onto, but off all that it hits later. So the first
      // one in Timberdale rolls off its ledge and comes down on its ramp; with a bounce there, it flies over it.
      bool& hasDropped = m_objects[object].hasDropped;
      const bool isFirstDrop = m_objects[object].slidePath && !hasDropped && normal[1] > 0.5f;
      hasDropped = hasDropped || isFirstDrop;
      state.speed = (length > drop ? side * (1 - drop / length) : Vector{}) - normal * (into * (isFirstDrop ? 0 : m_level.objects[object].Elasticity()));
      if (isFirstDrop) // it rests on the floor for now, and must not stick in it
        state.position = state.position + normal * 0.002f;
    }
    way = way * (1 - bump->part);
    way = way - normal * std::min(Dot(way, normal), 0.0f);
  }
  constexpr float kMaxSpeed = 100; // CBasicPhysics::CorrectSpeed
  if (const float speed = Length(state.speed); speed > kMaxSpeed)
    state.speed = state.speed * (kMaxSpeed / speed);
  SetPlace(object);
  if (carrier != kNone)
    AddPassenger(carrier, object);
  constexpr float kLoud = 1; // a ball does not hop for ever, so it must not sound for ever
  if (other != kNone || (hardest > kLoud && (type.isBall || type.hitRadius > 0)))
    Collide(object, other, types);
}

// It went from there to where it is now, and may have hit something on the way. False: it has been removed.
bool LevelLinks::HitOnTheWay(std::size_t object, const Vector& before) {
  const LinkedLevel::Type& type = *m_level.objects[object].type;
  State& state = m_objects[object].state;
  Vector way = state.position - before;
  const auto bump = state.isSolid ? m_output->FindBump(object, before, way, type.hitRadius * state.scale[0]) : std::nullopt;
  if (bump && !type.goesOn) { // it slides on along the wall
    const Vector left = way * (1 - bump->part), contact = before + way * bump->part;
    const Vector along = left - bump->normal * std::min(Dot(left, bump->normal), 0.0f);
    const auto corner = m_output->FindBump(object, contact, along, type.hitRadius * state.scale[0]);
    state.position = contact + along * (corner ? corner->part : 1);
  }
  SetPlace(object);
  if (bump)
    Collide(object, bump->object, bump->types);
  return !state.isRemoved;
}

// Whether its links can give it a speed: what appears, what flies or slides, and a pickup that stands in the level and falls. The
// links of such a pickup throw it up at the start, as they do with one that appears: the health of the original hops on the spot
// like that (measured in the test level, tests/physics/health_rests).
bool LevelLinks::CanBeThrown(std::size_t object) const {
  const LinkedLevel::Object& from = m_level.objects[object];
  const bool isLoosePickup = (from.kinds.value_or(from.type->kinds) & LinkedLevel::kPickup) != 0 && !from.type->balls.empty() && m_objects[object].gravity != 0;
  return from.isSpare || from.type->flyRadius > 0 || m_objects[object].slidePath || isLoosePickup;
}

// It keeps all its speed when it hits something, unless it is one of those that roll.
void LevelLinks::Fly(std::size_t object, float seconds) {
  constexpr float kGravity = 9.8f;
  State& state = m_objects[object].state;
  state.speed[1] -= kGravity * m_objects[object].gravity * seconds;
  ApplyFloatingPhysics(object, seconds);
  const Vector way = state.speed * seconds;
  if (const Platform* platform = PlatformOf(object); platform && LandsPlatform(*platform, way))
    return;
  const LinkedLevel::Type& type = *m_level.objects[object].type;
  if (type.fallRadius > 0)
    return Roll(object, way, type.fallRadius * state.scale[0], seconds);
  if (type.hitRadius > 0 && !type.goesOn)
    return Roll(object, way, type.hitRadius * state.scale[0], seconds);
  if (type.flyRadius > 0 && !m_level.objects[object].isSpare)
    return Roll(object, way, type.flyRadius * state.scale[0], seconds);
  const auto& balls = m_level.objects[object].type->balls;
  const auto ball = std::find_if(balls.begin(), balls.end(), [](const LinkedLevel::Ball& one) { return (one.flags & LinkedLevel::kStopsAtLevel) != 0; });
  const auto bump = state.isSolid && ball != balls.end() ? m_output->FindBump(object, state.position, way, ball->radius * state.scale[0]) : std::nullopt;
  state.position = state.position + way * (bump ? bump->part : 1);
  if (bump && Dot(state.speed, bump->normal) < 0) {
    state.speed = state.speed - bump->normal * (2 * Dot(state.speed, bump->normal));
    // CActor::Move goes on with the rest of the step, away from what it hit; so a pickup that hops does not rest for a frame.
    const Vector rest = way * (1 - bump->part), back = rest - bump->normal * (2 * Dot(rest, bump->normal));
    const auto second = m_output->FindBump(object, state.position, back, ball->radius * state.scale[0]);
    state.position = state.position + back * (second ? second->part : 1);
  }
  constexpr float kMaxSpeed = 100; // CBasicPhysics::CorrectSpeed
  if (const float speed = Length(state.speed); speed > kMaxSpeed)
    state.speed = state.speed * (kMaxSpeed / speed);
  SetPlace(object);
  if (bump)
    Collide(object, bump->object, bump->types);
}

} // namespace vexxed
