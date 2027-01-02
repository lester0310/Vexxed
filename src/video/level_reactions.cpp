#include "level_reactions.hpp"

#include "player/vexx_modes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <utility>

namespace vexxed {

using namespace vector_math;

namespace {
// Marks the numbers of particles among those of the objects, for their sounds
constexpr std::size_t kParticle = std::size_t{1} << 63;
} // namespace

void LevelReactions::Add(Group group) {
  for (const std::size_t object : group.objects)
    m_groupOf[object] = m_groups.size();
  Place(group);
  m_groups.push_back(std::move(group));
  m_mustPlace.push_back(false);
}

LevelReactions::LevelReactions(Scene scene) : m_scene(std::move(scene)), m_links(m_scene.level, 1, std::move(m_scene.saved)) {
  for (std::size_t i = 0; i < m_scene.level.objects.size(); ++i) {
    const auto& object = m_scene.level.objects[i];
    if (const float range = object.interest.value_or(object.type ? object.type->interest : 0); range > 0)
      m_interests.emplace_back(i, range);
  }
  m_scene.effects.World().SetSurroundings(this);
}

std::vector<Interest> LevelReactions::Interests() const {
  std::vector<Interest> interests;
  for (const auto& [object, range] : m_interests)
    if (const auto& state = m_links.Get(object); state.IsActive()) {
      const auto solid = m_solidOf[object];
      interests.push_back({state.position, range, solid != kNone ? std::optional(m_solids[solid].solid) : std::nullopt});
    }
  return interests;
}

void LevelReactions::AddSolid(std::size_t object, std::size_t solid, bool isGhost) {
  m_solidOf[object] = m_solids.size();
  m_solids.push_back({object, solid, isGhost, LevelLinks::FeelsTouch(m_scene.level.objects[object])});
  const LinkedLevel::Object& own = m_scene.level.objects[object];
  m_solids.back().feelsCreatures = LevelLinks::FeelsCreatures(own);
  for (const auto& material : m_scene.solids.Meshes()[m_scene.solids.Objects()[solid].mesh].materials)
    if (material.damage != 0)
      m_solids.back().hurts |= material.damagees;
    else if (material.carries[0] != 0 || material.carries[2] != 0)
      m_solids.back().carries = true;
  constexpr std::uint32_t kCreature = 32 | 64;
  if (own.type && !own.type->creature && (own.type->kinds & kCreature) == 0) {
    const LinkRunner links(&own.links, &own.type->links);
    const bool feelsDamage = links.Has(CauseKind::Damaged) || links.Has(CauseKind::Died);
    m_solids.back().health = feelsDamage ? own.health.value_or(own.type->health) : 0;
    m_solids.back().feelsStrikes = links.Has(CauseKind::HitByVexx) || m_solids.back().health > 0;
  }
  m_scene.solids.SetSolid(solid, !isGhost && m_links.Get(object).IsSolid());
  constexpr std::uint32_t kPushable = 4;
  if (const auto& one = m_scene.level.objects[object]; (one.flags.value_or(one.type->flags) & kPushable) != 0)
    m_scene.solids.SetPushable(solid);
}

void LevelReactions::PoseSolids(std::size_t character, std::vector<Matrix> bones) {
  const auto group = std::find_if(m_groups.begin(), m_groups.end(), [&](const Group& one) { return one.isCharacter && one.index == character; });
  if (group == m_groups.end())
    return;
  const auto hasBones = [&](std::size_t object) { return m_solidOf[object] != kNone && m_scene.solids.HasBones(m_solids[m_solidOf[object]].solid); };
  if (std::none_of(group->objects.begin(), group->objects.end(), hasBones))
    return;
  for (Matrix& bone : bones) // as in Place()
    bone[1][3] += m_scene.level.objects[group->objects[0]].type->ground;
  for (const std::size_t object : group->objects)
    if (hasBones(object))
      m_scene.solids.Pose(m_solids[m_solidOf[object]].solid, bones);
}

void LevelReactions::ForEachEvent(const std::function<void(const LinkEvent&)>& use) const {
  std::set<const LinkedLevel::Type*> known;
  const auto look = [&](const LinkSet& links) {
    for (const Link& link : links.All())
      std::for_each(link.events.begin(), link.events.end(), use);
  };
  const auto lookAt = [&](const LinkedLevel::Type& type) {
    if (!known.insert(&type).second)
      return;
    look(type.links.links);
    for (const auto& timed : type.links.timed)
      look(timed.links);
  };
  for (const auto& object : m_scene.level.objects) {
    look(object.links);
    lookAt(*object.type);
  }
  for (const auto& [name, type] : m_scene.level.laterTypes)
    lookAt(*type);
}

void LevelReactions::LoadEffects(const ParticleEffects::Files& files) {
  const auto load = [&](const std::string& file) {
    const auto [place, isNew] = m_effectNumbers.try_emplace(file, ParticleLibrary::kNone);
    std::string error;
    if (isNew && (place->second = m_scene.effects.Load(file, files, error)) == ParticleLibrary::kNone)
      std::fprintf(stderr, "WARNING: The effect %s is missing: %s\n", file.c_str(), error.c_str());
  };
  ForEachEvent([&](const LinkEvent& event) {
    // The files do not depend on who starts the effect.
    LinkEvent toItself = event;
    toItself.target = LinkTarget::Object;
    toItself.id = 0;
    for (const EffectStart& start : MakeEffects(m_scene.level, 0, toItself))
      load(start.file);
    if (event.kind == EventKind::Lightning && event.parameters.Integer("turnon") != 0)
      load(CleanFileName(event.parameters.Text("pfn")));
  });
}

// CLinkEventLightningStrike::Apply. Creatures make their own, see CreatureThings.
void LevelReactions::Lighten(std::size_t from, std::size_t to, const LinkEvent& event) {
  const LinkParameters& parameters = event.parameters;
  if (parameters.Integer("turnon") == 0)
    return void(std::erase_if(m_bolts, [&](const Bolt& bolt) { return bolt.from == to; }));
  const auto effect = m_effectNumbers.find(CleanFileName(parameters.Text("pfn")));
  if (m_scene.level.objects[from].type->creature || effect == m_effectNumbers.end() || effect->second == ParticleLibrary::kNone)
    return;
  LightningSettings settings;
  settings.wave = static_cast<float>(parameters.Number("sws"));
  settings.spread = static_cast<float>(parameters.Number("sv"));
  settings.length = static_cast<float>(parameters.Number("sl"));
  settings.lengthSpread = static_cast<float>(parameters.Number("slv"));
  settings.leastSteps = parameters.Integer("mbf");
  settings.lifetime = parameters.Integer("lt");
  settings.hasBranches = parameters.Integer("sb") != 0;
  settings.leastBranchLifetime = parameters.Integer("minsbl");
  settings.mostBranchLifetime = parameters.Integer("maxsbl");
  settings.leastBranchPieces = parameters.Integer("minsbns");
  settings.mostBranchPieces = parameters.Integer("maxsbns");
  const auto seed = static_cast<std::uint32_t>(from * 31 + m_bolts.size() + 1);
  m_bolts.push_back({from, to, parameters.Text("shpn"), parameters.Text("thpn"), effect->second, Lightning(settings, seed)});
}

void LevelReactions::DrawBolts(float passed) {
  const auto placeOf = [&](std::size_t object, const std::string& point) {
    const Matrix place = PlaceOfHotPoint(object, point);
    return Vector{place[0][3], place[1][3], place[2][3]};
  };
  std::erase_if(m_bolts, [&](const Bolt& bolt) { return bolt.line.IsOver() || m_links.Get(bolt.from).isRemoved || m_links.Get(bolt.to).isRemoved; });
  ParticleWorld& world = m_scene.effects.World();
  for (Bolt& bolt : m_bolts) {
    bolt.line.Update(placeOf(bolt.from, bolt.fromPoint), placeOf(bolt.to, bolt.toPoint), passed);
    world.DrawAlong(bolt.effect, bolt.line.Points());
    for (const auto& branch : bolt.line.Branches())
      world.DrawAlong(bolt.effect, branch.points);
  }
}

std::vector<int> LevelReactions::SoundNumbers() const {
  std::set<int> numbers;
  ForEachEvent([&](const LinkEvent& event) { numbers.insert(LevelSounds::NumberOf(event)); });
  for (const ParticleLibrary::Kind& kind : m_scene.effects.Library().Kinds())
    for (const Link& link : kind.links.All())
      for (const LinkEvent& event : link.events)
        numbers.insert(LevelSounds::NumberOf(event));
  numbers.erase(0);
  return {numbers.begin(), numbers.end()};
}

void LevelReactions::UpdateSounds(const Listener& usual) {
  if (!m_sounds)
    return;
  Listener listener = usual;
  if (const std::size_t object = m_links.HearsFrom(); object != LevelLinks::kNone && object != m_visitor.object)
    listener.position = m_links.Get(object).position;
  m_sounds->SetLanguage(m_links.Language()); // a menu can change it
  for (auto& [number, place] : m_soundingParticles)
    place = m_scene.effects.World().PlaceOf(number & ~kParticle).value_or(place);
  m_sounds->Update(listener, [&](std::size_t object, const std::string& hotPoint) {
    if ((object & kParticle) != 0)
      return m_soundingParticles[object];
    const auto& points = m_scene.level.objects[object].type->hotPoints;
    const auto found = std::find_if(points.begin(), points.end(), [&](const auto& point) { return SameName(point.name, hotPoint); });
    Matrix place = PlaceOf(object);
    if (!hotPoint.empty() && found != points.end())
      place = PlaceOfHotPoint(object, place, static_cast<int>(found - points.begin()));
    return Vector{place[0][3], place[1][3], place[2][3]};
  });
  for (const LevelSounds::Ended& ended : m_sounds->TakeEnded())
    if ((ended.object & kParticle) == 0 || ended.whose != 0)
      m_links.EndSound(ended.object, ended.slot, ended.whose, *this);
  std::erase_if(m_soundingParticles, [&](const auto& one) { return !m_sounds->Has(one.first); });
}

void LevelReactions::PlaySound(std::size_t object, const LinkEvent& event) {
  if (m_sounds)
    m_sounds->Handle(object, event);
}

// FindClosestBlockingCollisionFromSphere of CLevel, as CParticle::SetNewPhyPos calls it. Creatures do not count here: no particle
// asks for them but the ground blast of Vexx, which has its own code.
std::optional<ParticleWorld::Contact> LevelReactions::FindContact(const Vector& start, const Vector& way, float radius, std::size_t owner) {
  constexpr std::uint32_t kFelt = 0x8003;
  ParticleWorld::Contact contact;
  const auto describe = [&](std::size_t object) {
    const LinkedLevel::Object& one = m_scene.level.objects[object];
    contact.trigger.other = LevelLinks::OtherOf(object);
    constexpr std::uint32_t kLevel = 3; // CActor::Setup gives it to the level itself
    contact.trigger.kinds = object == 0 ? kLevel : one.kinds.value_or(one.type ? one.type->kinds : 0);
    if (one.type)
      contact.trigger.type = one.type->file;
    contact.trigger.objectName = one.name;
  };
  const std::size_t own = owner < m_solidOf.size() ? m_solidOf[owner] : kNone;
  bool isFound = false;
  if (const auto hit = m_scene.solids.FindHit(start, way, radius, own == kNone ? SolidWorld::kNone : m_solids[own].solid)) {
    const auto solid = std::find_if(m_solids.begin(), m_solids.end(), [&](const Solid& one) { return one.solid == hit->object; });
    if (solid != m_solids.end())
      describe(solid->object);
    contact.fraction = hit->fraction;
    contact.normal = hit->normal;
    contact.trigger.bits = hit->types;
    isFound = (contact.trigger.kinds & kFelt) != 0;
  }
  if (m_visitor.object < m_scene.level.objects.size() && owner != m_visitor.object) { // Vexx: the three balls of player/vexx_body.hpp
    for (const float height : {-0.32f, -0.02f, 0.26f}) {
      constexpr float kBody = 0.3f;
      const Vector from = start - (m_visitor.middle + Vector{0, height, 0});
      const float reach = kBody + radius, a = Dot(way, way), b = Dot(from, way), c = Dot(from, from) - reach * reach;
      const float root = b * b - a * c;
      if (a <= 0 || b >= 0 || root < 0) // it does not move towards him
        continue;
      const float fraction = std::max((-b - std::sqrt(root)) / a, 0.0f);
      if (fraction > (isFound ? contact.fraction : 1.0f))
        continue;
      isFound = true;
      describe(m_visitor.object);
      contact.fraction = fraction;
      contact.normal = Direction(from + way * fraction, {0, 1, 0});
      contact.trigger.bits = 0;
    }
  }
  return isFound ? std::optional(contact) : std::nullopt;
}

void LevelReactions::Cause(const LinkEvent& event, ParticleWorld::Handle particle, const Vector& place, std::size_t owner) {
  if (event.kind == EventKind::PlaySound && m_sounds) {
    const std::size_t number = particle | kParticle;
    m_soundingParticles[number] = place;
    m_sounds->Handle(number, event);
  } else if (event.kind == EventKind::ScreenFlash) {
    StartFlash(event, place);
  } else if (event.kind == EventKind::VexxDamage && m_scene.strike && owner < m_scene.level.objects.size() && owner != m_visitor.object) {
    Matrix there = kNoChange;
    for (std::size_t i = 0; i < 3; ++i)
      there[i][3] = place[i];
    m_scene.strike(owner, event, there);
  } else if (event.kind == EventKind::SpawnActor && m_scene.bear && owner < m_scene.level.objects.size()) { // only the Goo Beast
    m_scene.bear(owner, LinkedLevel::SpawnedFile(event), place);
  }
  // "Damage": only the balls of Flemblossoms have it, and creature_things.cpp does that.
}

void LevelReactions::StartFlash(std::size_t object, const LinkEvent& event) { StartFlash(event, m_links.Get(object).position); }

void LevelReactions::StartFlash(const LinkEvent& event, const Vector& place) {
  const auto number = [&](const char* name) { return static_cast<float>(event.parameters.Number(name)); };
  m_scene.flashes.Start({{number("red"), number("green"), number("blue")}, number("alpha"), number("fadeintime"), number("time"),
                         number("fadeouttime"), number("radius"), place});
}

// Vexx tells about his own attacks himself.
void LevelReactions::Strike(std::size_t object, const LinkEvent& event) {
  if (!m_scene.strike || object == m_visitor.object)
    return;
  const auto& points = m_scene.level.objects[object].type->hotPoints;
  auto point = static_cast<std::size_t>(std::max(event.parameters.Integer("hpx"), 0));
  const std::string& name = event.parameters.Text("hpn");
  const auto named = std::find_if(points.begin(), points.end(), [&](const auto& one) { return SameName(one.name, name); });
  if (!name.empty() && named != points.end())
    point = static_cast<std::size_t>(named - points.begin());
  const Matrix place = PlaceOf(object);
  m_scene.strike(object, event, point < points.size() ? PlaceOfHotPoint(object, place, static_cast<int>(point)) : place);
}

void LevelReactions::Animate(std::size_t character, std::string_view file, float from, float to) {
  const auto group = std::find_if(m_groups.begin(), m_groups.end(), [&](const Group& one) { return one.isCharacter && one.index == character; });
  if (group == m_groups.end() || !m_scene.level.objects[group->objects[0]].type->links.FindAnimation(file))
    return;
  for (const std::size_t object : group->objects)
    m_links.Animate(object, file, from, to, *this);
}

bool LevelReactions::Rests(std::size_t character) const {
  const auto group = std::find_if(m_groups.begin(), m_groups.end(), [&](const Group& one) { return one.isCharacter && one.index == character; });
  return group != m_groups.end() && std::none_of(group->objects.begin(), group->objects.end(), [&](std::size_t object) { return m_links.Get(object).isUpdated; });
}

// Objects that look the same share one animation. It goes as fast as that of the one that a link has changed the most.
float LevelReactions::AnimationSpeed(std::size_t character) const {
  float speed = 1;
  for (const Group& group : m_groups)
    if (group.isCharacter && group.index == character)
      for (const std::size_t object : group.objects)
        if (const float one = m_links.Get(object).animationSpeed; std::fabs(one - 1) > std::fabs(speed - 1))
          speed = one;
  return speed;
}

bool LevelReactions::StopsBlow(const Vector& start, const Vector& way, float radius) const {
  constexpr std::uint32_t kObstacleKinds = 1 | 2 | 0x100; // CPlayerAttack::ApplyPlayerAttack
  const auto hits = m_scene.solids.FindTouches(start, way, radius);
  return std::any_of(hits.begin(), hits.end(), [&](const Hit& hit) {
    if ((hit.kinds & CollisionMesh::Face::kNoWallGrab) != 0)
      return false;
    const auto solid = std::find_if(m_solids.begin(), m_solids.end(), [&](const Solid& one) { return one.solid == hit.object; });
    if (solid == m_solids.end())
      return true;
    // The level itself is the first object. The original gives it the kind 2 (CLevel sets it where it makes the actor of the world).
    constexpr std::uint32_t kLevelKinds = 2;
    const LinkedLevel::Object& object = m_scene.level.objects[solid->object];
    const std::uint32_t kinds = solid->object == 0 ? kLevelKinds : object.kinds.value_or(object.type ? object.type->kinds : 0);
    return solid->health <= 0 && (kinds & kObstacleKinds) != 0;
  });
}

void LevelReactions::Feel(const ObjectBlow& strike) {
  LinkTrigger trigger;
  trigger.kind = CauseKind::HitByVexx;
  trigger.other = strike.vexx;
  trigger.number = strike.attack;
  trigger.bits = strike.damage > 0 ? 1 : 2;
  const auto tellDamage = [&](std::size_t object, float health) {
    LinkTrigger damage = trigger;
    damage.kind = CauseKind::Damaged;
    damage.kinds = 9; // those of Vexx, from data\actors\jinx\jinx.atr
    damage.health = health;
    m_links.Tell(object, damage, *this);
    damage.kind = CauseKind::Died;
    if (health == 0)
      m_links.Tell(object, damage, *this);
  };
  m_links.StrikeBalls({strike.from, strike.to, strike.radius, strike.number, strike.back, strike.up, strike.forward, strike.isFromPoint}, trigger, *this);
  for (const auto& hit : m_targets.Strike(m_links, strike.from, strike.to, strike.radius, strike.number, strike.damage))
    tellDamage(hit.object, hit.health);
  for (Solid& solid : m_solids) {
    if (!solid.feelsStrikes || solid.struck == strike.number)
      continue;
    const auto& state = m_links.Get(solid.object);
    if (!(solid.isGhost ? state.IsActive() : state.IsSolid()))
      continue;
    // CPlayerAttack::ApplyPlayerAttack: a blow that rests, like the ground blast, hits all that its ball reaches.
    if (strike.from == strike.to ? !m_scene.solids.Overlaps(solid.solid, strike.to, strike.radius)
                                 : !m_scene.solids.TouchObject(solid.solid, strike.from, strike.to - strike.from, strike.radius))
      continue;
    solid.struck = strike.number;
    constexpr std::uint32_t kDamage = 1, kNoDamage = 2, kNoCreature = 8, kNotBlocked = 32;
    trigger.bits = (solid.health > 0 ? kDamage : kNoDamage) | kNoCreature | kNotBlocked; // also here, only what has health can be damaged
    m_links.Tell(solid.object, trigger, *this);
    if (solid.health <= 0 || strike.damage <= 0)
      continue;
    solid.health = std::max(solid.health - strike.damage, 0.0f);
    tellDamage(solid.object, solid.health);
  }
}

void LevelReactions::SetRiders(std::vector<LevelLinks::Rider> riders) {
  for (LevelLinks::Rider& rider : riders) {
    const auto solid = std::find_if(m_solids.begin(), m_solids.end(), [&](const Solid& one) { return one.solid == rider.ground; });
    rider.ground = solid == m_solids.end() ? kNone : solid->object;
  }
  std::erase_if(riders, [](const LevelLinks::Rider& rider) { return rider.ground == kNone; });
  m_links.SetRiders(std::move(riders));
}

// The original tells it again with each step in which one moves into the other. Here a creature must let go first, or the thing must stop
// being solid for a while, as blades do.
void LevelReactions::TouchByCreature(std::size_t creature, const Vector& middle, float radius, float passed) {
  constexpr std::uint32_t kCreature = 32;
  for (const Solid& solid : m_solids)
    if ((solid.hurts & kCreature) != 0 && m_links.Get(solid.object).IsSolid() && m_links.Get(creature).IsSolid())
      if (const auto hit = m_scene.solids.TouchObject(solid.solid, middle, {0, -0.05f, 0}, radius); hit && hit->material && hit->material->Hurts(kCreature))
        HurtCreature(creature, hit->material->damage * passed);
  for (std::size_t i = 0; i < m_solids.size(); ++i) {
    if (!m_solids[i].feelsCreatures || m_solids[i].object == creature)
      continue;
    const auto& state = m_links.Get(m_solids[i].object);
    const bool touches = (m_solids[i].isGhost ? state.IsActive() : state.IsSolid()) && m_links.Get(creature).IsSolid() &&
                         m_scene.solids.Overlaps(m_solids[i].solid, middle, radius);
    auto& known = m_solids[i].creatures;
    const auto found = std::find(known.begin(), known.end(), creature);
    if (!touches && found != known.end())
      known.erase(found);
    if (!touches || found != known.end())
      continue;
    known.push_back(creature);
    m_links.TellTouch(m_solids[i].object, creature, *this);
  }
}

// What the body of Vexx touches: he consists of three balls, and pushes against the ground and against what is in front of
// him. Only objects with links for this are asked.
void LevelReactions::FindTouches(const vexxed::Vexx& vexx, LevelLinks::Visitor& visitor) const {
  constexpr float kReach = 0.06f, kRadius = 0.3f, kBalls[] = {-0.32f, -0.02f, 0.26f}; // as in player/vexx_body.hpp
  constexpr float kNear = 1.5f;
  visitor.isOnGround = vexx.onGround;
  const Vector ways[] = {{0, -kReach, 0}, vexx.Forward() * kReach, {0, kReach, 0}, Direction(vexx.velocity, {}) * kReach};
  for (const Solid& solid : m_solids) {
    constexpr std::uint32_t kVexx = 8;
    const bool mayBurn = (solid.hurts & kVexx) != 0 && !solid.isGhost;
    if (!(solid.feelsTouch || solid.hasMoved || mayBurn || solid.carries) || !m_links.Get(solid.object).IsSolid()) // also ghosts are only there while their collision is on
      continue;
    const auto& box = m_scene.solids.Objects()[solid.solid];
    bool isNear = true;
    for (std::size_t i = 0; i < 3; ++i)
      isNear = isNear && vexx.position[i] > box.low[i] - kNear && vexx.position[i] < box.high[i] + kNear;
    if (!isNear)
      continue;
    const auto touch = [&](float height, const Vector& way) {
      return m_scene.solids.TouchObject(solid.solid, vexx.position + Vector{0, height, 0}, way, kRadius);
    };
    std::optional<Hit> hit = touch(kBalls[0], ways[0]);
    if (hit && vexx.onGround && !solid.isGhost && hit->normal[1] > 0.5f)
      visitor.ground = solid.object;
    const LinkedLevel::Object& own = m_scene.level.objects[solid.object];
    constexpr std::uint32_t kLevel = 2;
    if (visitor.ground == solid.object && LevelLinks::CarriesVexx(solid.object == 0 ? kLevel : own.kinds.value_or(own.type ? own.type->kinds : 0), hit->normal[1]))
      visitor.carrier = solid.object;
    const auto burn = [&](const std::optional<Hit>& by) {
      if (mayBurn && by && by->material && by->material->Hurts(kVexx))
        visitor.burning = {solid.object, by->material->damage, static_cast<HarmKind>(std::clamp(by->material->damageKind, 0, static_cast<int>(HarmKind::Shock)))};
    };
    burn(hit);
    if (hit && solid.carries && hit->material && Length(hit->material->carries) > 0)
      visitor.belt = {solid.object, {hit->material->carries[0], 0, hit->material->carries[2]}};
    for (const float height : kBalls)
      for (const Vector& way : ways)
        if (!hit || (mayBurn && !visitor.burning)) {
          const auto next = touch(height, way);
          burn(next);
          hit = hit ? hit : next;
        }
    if (hit && solid.feelsTouch)
      visitor.touches.push_back({solid.object, hit->types});
  }
}

void LevelReactions::Update(float passed, const Vexx* vexx, float day) {
  m_links.FollowPoints(*this); // the creatures have moved since the last time
  m_visitor = {};
  m_carried.reset();
  m_shoves.clear();
  m_held.reset();
  if (vexx) {
    m_held = vexx->body.HeldObject();
    m_visitor.object = vexx->object;
    m_visitor.middle = vexx->body.position;
    m_visitor.place = vexx->place;
    m_visitor.velocity = vexx->body.LinkSpeed();
    m_visitor.eye = Vector{vexx->eye[0][3], vexx->eye[1][3], vexx->eye[2][3]};
    m_visitor.eyeDegrees = DegreesOf(vexx->eye);
    m_visitor.health = vexx->body.health;
    m_visitor.canTake = vexx->body.health > 0;
    m_visitor.mode = vexx->body.SeatMode().empty() ? ModeName(vexx->body.action) : vexx->body.SeatMode();
    m_vexxCharacter = vexx->character;
    m_vexxBones = vexx->bones;
    m_visitor.passes = vexx->body.IsFlying();
    if (!m_visitor.passes)
      FindTouches(vexx->body, m_visitor);
  }
  m_links.Update(passed, vexx ? &m_visitor : nullptr, day, *this);
  for (std::size_t i = 0; m_hasChanges && i < m_groups.size(); ++i) {
    if (m_mustPlace[i])
      Place(m_groups[i]);
    m_mustPlace[i] = false;
  }
  m_hasChanges = false;

  ParticleWorld& world = m_scene.effects.World();
  std::erase_if(m_effects, [&](const Effect& effect) { return !world.Exists(effect.handle); });
  for (const Effect& effect : m_effects)
    if (effect.isMoving)
      world.Move(effect.handle, PlaceOf(effect.start));
  DrawBolts(passed);
  m_vexxCharacter = nullptr;
  m_vexxBones = nullptr;
}

// Where the objects of the group are drawn
void LevelReactions::Place(const Group& group) {
  auto& places = group.isCharacter ? m_scene.characters[group.index].places : m_scene.models[group.index].places;
  auto& opacities = group.isCharacter ? m_scene.characters[group.index].opacities : m_scene.models[group.index].opacities;
  places.clear();
  opacities.clear();
  for (const std::size_t object : group.objects) {
    const LevelLinks::State& state = m_links.Get(object);
    if (!state.IsDrawn())
      continue;
    // CActor::RenderMatrix: every model is drawn `ground` higher or lower than its object is. A character's position is in the middle
    // of its body, but its model stands on height 0. The page of Reia's diary hangs above its position, where its rays are.
    Matrix offset = kNoChange;
    offset[1][3] = m_scene.level.objects[object].type->ground;
    places.push_back(Multiply(state.place, offset));
    opacities.push_back(state.opacity);
  }
}

void LevelReactions::SetBurdenSolid(std::size_t carrier, bool isSolid) {
  for (const std::size_t object : m_links.CarriedBy(carrier))
    if (m_solidOf[object] != kNone) {
      const Solid& solid = m_solids[m_solidOf[object]];
      m_scene.solids.SetSolid(solid.solid, isSolid && !solid.isGhost && m_links.Get(object).IsSolid());
    }
}

void LevelReactions::ShowChange(std::size_t object) {
  const LevelLinks::State& state = m_links.Get(object);
  if (m_groupOf[object] != kNone)
    m_hasChanges = m_mustPlace[m_groupOf[object]] = true;
  if (m_solidOf[object] != kNone) {
    const Solid& solid = m_solids[m_solidOf[object]];
    m_scene.solids.SetSolid(solid.solid, !solid.isGhost && state.IsSolid());
  }
  m_scene.solids.SetPole(object, state.IsActive());
  for (const Effect& effect : m_effects)
    if (effect.start.target == object)
      m_scene.effects.World().Show(effect.handle, state.ShowsEffects());
}

// MoveWithoutStepping: what is heavier than all others takes him along. Seen from the object, he moves against it.
void LevelReactions::ShoveVexx(const Solid& solid, const Matrix& place) {
  constexpr float kRadius = 0.3f, kBalls[] = {-0.32f, -0.02f, 0.26f}; // as in player/vexx_body.hpp
  constexpr float kFarthest = 3, kGap = 0.01f; // more is no movement: it begins again somewhere else
  if (m_visitor.object == kNone || solid.isGhost || !m_links.Get(solid.object).IsSolid() || m_links.Get(m_visitor.object).heldFor != 0)
    return;
  const Matrix back = Multiply(m_scene.solids.Objects()[solid.solid].place, Invert(place).value_or(kNoChange));
  const Matrix ahead = Multiply(place, m_scene.solids.Objects()[solid.solid].inverse);
  std::optional<Hit> first;
  for (const float height : kBalls) {
    const Vector ball = m_visitor.middle + Vector{0, height, 0}, way = Transform(back, ball) - ball;
    if (Dot(way, way) > kFarthest * kFarthest)
      return;
    const auto hit = m_scene.solids.TouchObject(solid.solid, ball, way, kRadius);
    if (hit && (!first || hit->fraction < first->fraction))
      first = hit;
  }
  if (first)
    m_shoves.push_back({solid.object, (Transform(ahead, first->point) - first->point) * (1 - first->fraction) + first->normal * kGap,
                        TurnAlong(m_scene.level.objects[solid.object].Mass(), m_scene.solids.Objects()[solid.solid].place, ahead, first->fraction)});
}

std::optional<std::size_t> LevelReactions::CarrierSolid() const {
  if (m_held || m_visitor.carrier == kNone || m_solidOf[m_visitor.carrier] == kNone)
    return std::nullopt;
  return m_solids[m_solidOf[m_visitor.carrier]].solid;
}

void LevelReactions::Move(std::size_t object) {
  if (m_groupOf[object] != kNone)
    m_hasChanges = m_mustPlace[m_groupOf[object]] = true;
  if (m_solidOf[object] != kNone) {
    Solid& solid = m_solids[m_solidOf[object]];
    const Matrix& place = m_links.Get(object).place;
    if (object == m_visitor.carrier || solid.solid == m_held)
      m_carried = Multiply(Multiply(place, m_scene.solids.Objects()[solid.solid].inverse), m_carried.value_or(kNoChange));
    else
      ShoveVexx(solid, place);
    solid.hasMoved = true;
    m_scene.solids.Move(solid.solid, place);
  }
  m_scene.solids.MoveWater(object, m_links.Get(object).place);
  m_scene.solids.MovePole(object, m_links.Get(object).place);
  for (Effect& effect : m_effects)
    effect.isMoving = effect.isMoving || (effect.start.target == object && effect.start.MustMove());
}

void LevelReactions::Remove(std::size_t object) {
  EndEffects(object);
  if (m_sounds)
    m_sounds->Remove(object);
  ShowChange(object);
}

std::optional<LevelLinks::Output::Bump> LevelReactions::FindBump(std::size_t object, const Vector& from, const Vector& way, float radius) {
  const std::size_t own = m_solidOf[object];
  const auto hit = m_scene.solids.FindHit(from, way, radius, own != kNone ? m_solids[own].solid : SolidWorld::kNone);
  if (!hit)
    return std::nullopt;
  const auto solid = std::find_if(m_solids.begin(), m_solids.end(), [&](const Solid& one) { return one.solid == hit->object; });
  return Bump{hit->fraction, hit->normal, hit->types, solid == m_solids.end() ? kNone : solid->object};
}

std::optional<Vector> LevelReactions::FindHotPoint(std::size_t object, int hotPoint) {
  if (object != m_visitor.object)
    return std::nullopt;
  const Matrix place = PlaceOfHotPoint(object, PlaceOf(object), hotPoint);
  return Vector{place[0][3], place[1][3], place[2][3]};
}

std::optional<Matrix> LevelReactions::PlacePoint(std::size_t object, int hotPoint) {
  if (!IsOnBone(object, hotPoint))
    return std::nullopt;
  return PlaceOfHotPoint(object, PlaceOf(object), hotPoint);
}

// EndFollowingParticles. The effects that let their object go do not end with it, see EffectStart::AtEnd.
void LevelReactions::EndEffects(std::size_t object) {
  ParticleWorld& world = m_scene.effects.World();
  std::erase_if(m_effects, [&](const Effect& effect) {
    if (effect.start.target != object)
      return false;
    if (effect.start.atEnd == EffectStart::AtEnd::Remove)
      world.Remove(effect.handle);
    else if (effect.start.atEnd == EffectStart::AtEnd::LetEnd)
      world.End(effect.handle);
    return true;
  });
}

// SetMode in Actor.cpp. Such an effect is gone at once: some, like the spirits of a shattersphere, would never end by themselves.
void LevelReactions::SetMode(std::size_t object, const LinkedLevel::Mode& mode) {
  for (const Effect& effect : m_effects)
    if (effect.start.target == object && effect.start.endsWithMode)
      m_scene.effects.World().Remove(effect.handle);
  const std::size_t group = m_groupOf[object];
  if (group != kNone && m_groups[group].isCharacter && !mode.animation.empty())
    m_scene.setMode(m_groups[group].index, mode);
}

// SetMode in Actor.cpp for Vexx, who has no LevelLinks::Mode. The news of a change can come a frame late, so an effect
// that has begun since then stays.
void LevelReactions::ChangeVexxMode(std::string_view from, std::string_view to) {
  for (const Effect& effect : m_effects)
    if (effect.start.target == m_visitor.object && effect.start.endsWithMode && effect.vexxMode == from)
      m_scene.effects.World().Remove(effect.handle);
  m_links.ChangeVexxMode(from, to, *this);
}

bool LevelReactions::IsOnBone(std::size_t object, int hotPoint) const {
  const LinkedLevel::Type& type = *m_scene.level.objects[object].type;
  const auto point = static_cast<std::size_t>(hotPoint);
  return hotPoint >= 0 && type.isCharacter && point < type.hotPoints.size() && type.hotPoints[point].bone >= 0;
}

Matrix LevelReactions::PlaceOf(std::size_t object) const {
  if (object != m_visitor.object)
    return m_links.Get(object).place;
  Matrix up = kNoChange; // Play::Place is on the ground, and he is higher
  up[1][3] = -m_scene.level.objects[object].type->ground;
  return Multiply(m_visitor.place, up);
}

Matrix LevelReactions::PlaceOfHotPoint(std::size_t object, const Matrix& place, int hotPoint) const {
  if (object == m_visitor.object && m_vexxCharacter)
    return PlaceHotPoint(*m_scene.level.objects[object].type, static_cast<std::size_t>(hotPoint), place, m_vexxCharacter, *m_vexxBones);
  const std::size_t group = m_groupOf[object];
  const bool hasBones = group != kNone && m_groups[group].isCharacter && IsOnBone(object, hotPoint);
  const Character* const character = hasBones ? &m_scene.characters[m_groups[group].index].character : nullptr;
  static const std::vector<Matrix> kAtRest;
  return PlaceHotPoint(*m_scene.level.objects[object].type, static_cast<std::size_t>(hotPoint), place, character,
                       character ? m_scene.bones(m_groups[group].index) : kAtRest);
}

Matrix LevelReactions::PlaceOfHotPoint(std::size_t object, std::string_view name) const {
  const auto& points = m_scene.level.objects[object].type->hotPoints;
  const auto found = std::find_if(points.begin(), points.end(), [&](const auto& one) { return SameName(one.name, name); });
  return found == points.end() ? PlaceOf(object) : PlaceOfHotPoint(object, PlaceOf(object), static_cast<int>(found - points.begin()));
}

Matrix LevelReactions::PlaceOf(const EffectStart& start) const {
  if (start.isAtSource && start.source < m_scene.level.objects.size()) {
    const LevelLinks::State& source = m_links.Get(start.source);
    return PlaceObject(source.position, source.degrees, {source.scale[2], source.scale[2], source.scale[2]});
  }
  const Matrix object = PlaceOf(start.target);
  if (start.hotPoint < 0)
    return PlaceEffect(start, object, nullptr);
  const Matrix point = PlaceOfHotPoint(start.target, object, start.hotPoint);
  return PlaceEffect(start, object, &point);
}

Vector LevelReactions::VelocityOf(std::size_t object) {
  return object == m_visitor.object ? m_visitor.velocity : object < m_scene.level.objects.size() ? m_links.Get(object).speed : Vector{};
}

void LevelReactions::StartEffect(const EffectStart& start) {
  const auto number = m_effectNumbers.find(start.file);
  if (number == m_effectNumbers.end() || number->second == ParticleLibrary::kNone)
    return;
  // A mod's model takes the place of all that the object was made of.
  if (const std::size_t group = start.target < m_groupOf.size() ? m_groupOf[start.target] : kNone;
      group != kNone && !m_groups[group].isCharacter && m_scene.models[m_groups[group].index].replacesEffects)
    return;
  const auto handle = m_scene.effects.Start(number->second, PlaceOf(start), start.MustMove(), {}, start.target);
  if (start.takesSpeed)
    m_scene.effects.World().Push(handle, VelocityOf(start.target));
  if (start.atEnd == EffectStart::AtEnd::Nothing) // it never belongs to the object
    return;
  const bool isVexx = start.target == m_visitor.object;
  if (!isVexx && !m_links.Get(start.target).ShowsEffects())
    m_scene.effects.World().Show(handle, false);
  const LevelLinks::State& state = m_links.Get(start.target);
  const bool hasMoved = state.place != m_scene.level.objects[start.target].place;
  const std::string_view mode = isVexx && m_scene.vexxMode ? m_scene.vexxMode() : std::string_view();
  m_effects.push_back({start, handle, start.MustMove() && (isVexx || hasMoved || IsOnBone(start.target, start.hotPoint)), mode});
}

std::optional<std::size_t> LevelReactions::CharacterOf(std::size_t object) const {
  if (object >= m_groupOf.size())
    return std::nullopt;
  const std::size_t group = m_groupOf[object];
  return group != kNone && m_groups[group].isCharacter ? std::optional(m_groups[group].index) : std::nullopt;
}

// CActor::HandleRootTranslate for non-creature animated characters
void LevelReactions::ApplyRootMotion(std::size_t character, const Vector& localDelta) {
  if (Length(localDelta) <= 1e-5f)
    return;
  const auto group = std::find_if(m_groups.begin(), m_groups.end(), [&](const Group& one) { return one.isCharacter && one.index == character; });
  if (group == m_groups.end() || group->objects.size() != 1)
    return;
  const std::size_t object = group->objects[0];
  const LevelLinks::State& state = m_links.Get(object);
  if (!state.IsActive())
    return;
  const Vector worldDelta = Rotate(state.place, localDelta);
  m_links.StepObject(object, worldDelta, 0, *this);
}

} // namespace vexxed
