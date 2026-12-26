#include "level_reactions.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <utility>

namespace vexxed {

using namespace vector_math;

void LevelReactions::Add(Group group) {
  for (const std::size_t object : group.objects)
    m_groupOf[object] = m_groups.size();
  Place(group);
  m_groups.push_back(std::move(group));
  m_mustPlace.push_back(false);
}

void LevelReactions::AddSolid(std::size_t object, std::size_t solid, bool isGhost) {
  m_solidOf[object] = m_solids.size();
  m_solids.push_back({object, solid, isGhost, LevelLinks::FeelsTouch(m_scene.level.objects[object])});
  m_scene.solids.SetSolid(solid, !isGhost && m_links.Get(object).IsSolid());
}

void LevelReactions::LoadEffects(const ParticleEffects::Files& files) {
  std::set<const LinkedLevel::Type*> known;
  const auto load = [&](const LinkSet& links) {
    for (const Link& link : links.All()) {
      for (const LinkEvent& event : link.events) {
        // The files do not depend on who starts the effect.
        LinkEvent toItself = event;
        toItself.target = LinkTarget::Object;
        toItself.id = 0;
        for (const EffectStart& start : MakeEffects(m_scene.level, 0, toItself)) {
          const auto [place, isNew] = m_effectNumbers.try_emplace(start.file, ParticleLibrary::kNone);
          std::string error;
          if (isNew && (place->second = m_scene.effects.Load(start.file, files, error)) == ParticleLibrary::kNone)
            std::fprintf(stderr, "WARNING: The effect %s is missing: %s\n", start.file.c_str(), error.c_str());
        }
      }
    }
  };
  for (const auto& object : m_scene.level.objects) {
    load(object.links);
    if (!known.insert(object.type.get()).second)
      continue;
    load(object.type->links.links);
    for (const auto& timed : object.type->links.timed)
      load(timed.links);
  }
}

void LevelReactions::Animate(std::size_t character, std::string_view file, float from, float to) {
  const auto group = std::find_if(m_groups.begin(), m_groups.end(), [&](const Group& one) { return one.isCharacter && one.index == character; });
  if (group == m_groups.end() || !m_scene.level.objects[group->objects[0]].type->links.FindAnimation(file))
    return;
  for (const std::size_t object : group->objects)
    m_links.Animate(object, file, from, to, *this);
}

// What the body of Vexx touches: he consists of three balls, and pushes against the ground and against what is in front of
// him. Only objects with links for this are asked.
void LevelReactions::FindTouches(const vexxed::Vexx& vexx, LevelLinks::Visitor& visitor) const {
  constexpr float kReach = 0.06f, kRadius = 0.3f, kBalls[] = {-0.32f, -0.02f, 0.26f}; // as in player/vexx_body.hpp
  constexpr float kNear = 1.5f;
  const Vector ways[] = {{0, -kReach, 0}, vexx.Forward() * kReach, {0, kReach, 0}, Direction(vexx.velocity, {}) * kReach};
  for (const Solid& solid : m_solids) {
    if (!solid.feelsTouch || !(solid.isGhost ? m_links.Get(solid.object).IsActive() : m_links.Get(solid.object).IsSolid()))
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
    for (const float height : kBalls)
      for (const Vector& way : ways)
        if (!hit)
          hit = touch(height, way);
    if (hit)
      visitor.touches.push_back({solid.object, hit->types});
  }
}

void LevelReactions::Update(float passed, const Vexx* vexx, float day) {
  m_visitor = {};
  if (vexx) {
    m_visitor.object = vexx->object;
    m_visitor.middle = vexx->body.position;
    m_visitor.place = vexx->place;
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
}

// Where the objects of the group are drawn
void LevelReactions::Place(const Group& group) {
  auto& places = group.isCharacter ? m_scene.characters[group.index].places : m_scene.models[group.index].places;
  places.clear();
  for (const std::size_t object : group.objects) {
    const LevelLinks::State& state = m_links.Get(object);
    if (!state.IsDrawn())
      continue;
    // The position of a character is in the middle of its body, but its model stands on height 0.
    Matrix down = kNoChange;
    down[1][3] = m_scene.level.objects[object].type->ground;
    places.push_back(group.isCharacter ? Multiply(state.place, down) : state.place);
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
  for (const Effect& effect : m_effects)
    if (effect.start.target == object)
      m_scene.effects.World().Show(effect.handle, state.ShowsEffects());
}

void LevelReactions::Move(std::size_t object) {
  if (m_groupOf[object] != kNone)
    m_hasChanges = m_mustPlace[m_groupOf[object]] = true;
  if (m_solidOf[object] != kNone)
    m_scene.solids.Move(m_solids[m_solidOf[object]].solid, m_links.Get(object).place);
  for (Effect& effect : m_effects)
    effect.isMoving = effect.isMoving || (effect.start.target == object && effect.start.MustMove());
}

void LevelReactions::Remove(std::size_t object) {
  EndEffects(object);
  ShowChange(object);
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

void LevelReactions::SetMode(std::size_t object, const LinkedLevel::Mode& mode) {
  for (const Effect& effect : m_effects)
    if (effect.start.target == object && effect.start.endsWithMode)
      m_scene.effects.World().End(effect.handle);
  const std::size_t group = m_groupOf[object];
  if (group != kNone && m_groups[group].isCharacter && !mode.animation.empty())
    m_scene.setMode(m_groups[group].index, mode);
}

bool LevelReactions::IsOnBone(const EffectStart& start) const {
  const LinkedLevel::Type& type = *m_scene.level.objects[start.target].type;
  const auto point = static_cast<std::size_t>(start.hotPoint);
  return start.hotPoint >= 0 && type.isCharacter && point < type.hotPoints.size() && type.hotPoints[point].bone >= 0;
}

Matrix LevelReactions::PlaceOf(const EffectStart& start) const {
  const LinkedLevel::Type& type = *m_scene.level.objects[start.target].type;
  Matrix object = m_links.Get(start.target).place;
  if (start.target == m_visitor.object) { // Play::Place is on the ground, and he is higher
    Matrix up = kNoChange;
    up[1][3] = -type.ground;
    object = Multiply(m_visitor.place, up);
  }
  if (start.hotPoint < 0)
    return PlaceEffect(start, object, nullptr);
  const std::size_t group = m_groupOf[start.target];
  const bool hasBones = group != kNone && m_groups[group].isCharacter && IsOnBone(start);
  const Character* const character = hasBones ? &m_scene.characters[m_groups[group].index].character : nullptr;
  static const std::vector<Matrix> kAtRest;
  const Matrix point = PlaceHotPoint(type, static_cast<std::size_t>(start.hotPoint), object, character,
                                     character ? m_scene.bones(m_groups[group].index) : kAtRest);
  return PlaceEffect(start, object, &point);
}

void LevelReactions::StartEffect(const EffectStart& start) {
  const auto number = m_effectNumbers.find(start.file);
  if (number == m_effectNumbers.end() || number->second == ParticleLibrary::kNone)
    return;
  const auto handle = m_scene.effects.Start(number->second, PlaceOf(start));
  if (start.atEnd == EffectStart::AtEnd::Nothing) // it never belongs to the object
    return;
  const bool isVexx = start.target == m_visitor.object;
  if (!isVexx && !m_links.Get(start.target).ShowsEffects())
    m_scene.effects.World().Show(handle, false);
  const LevelLinks::State& state = m_links.Get(start.target);
  const bool hasMoved = state.place != m_scene.level.objects[start.target].place;
  m_effects.push_back({start, handle, start.MustMove() && (isVexx || hasMoved || IsOnBone(start))});
}

} // namespace vexxed
