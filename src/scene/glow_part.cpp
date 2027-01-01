#include "scene/glow_part.hpp"

#include "scene/scene.hpp"
#include "video/shine.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

void GlowPart::Update(Scene& scene, float time) {
  // Also if it is off, so that it forgets what was
  const auto lava = scene.vexx ? m_lava.Update(scene.solids, scene.vexx->play.Get().position, time) : std::nullopt;
  const float passed = time - std::exchange(m_time, time);
  const bool wasOn = std::exchange(m_isOn, HasLavaGlow());
  if (!m_isOn) {
    if (wasOn) {
      for (PlacedCharacter& character : scene.levelCharacters)
        character.glow.reset();
      m_characters.clear();
      m_ages.Clear();
      SetShines({});
    }
    m_time = -1000;
    return;
  }
  m_glows.clear();
  Collect(scene, time);
  m_ages.Update(m_glows, passed);
  std::vector<Shine> shines;
  for (const auto& [key, position, look, isSoft] : m_glows)
    if (look.shine > 0) {
      Shine shine{position, look.reach, {}};
      for (std::size_t i = 0; i < 3; ++i)
        shine.color[i] = static_cast<std::uint8_t>(std::min(look.color[i] * look.strength * look.shine, 255.0f));
      shines.push_back(shine);
    }
  constexpr std::size_t kMostShines = 6; // each costs more drawing
  if (shines.size() > kMostShines && scene.vexx) {
    const Vector vexx = scene.vexx->play.Get().position;
    const auto away = [&](const Shine& shine) { return vector_math::Length(vector_math::operator-(shine.position, vexx)); };
    std::stable_sort(shines.begin(), shines.end(), [&](const Shine& a, const Shine& b) { return away(a) < away(b); });
    shines.resize(kMostShines);
  }
  SetShines(std::move(shines));
  Light(scene, passed);
  if (!scene.vexx)
    return;
  // The lava only shines on him, because it is looked for around him.
  if (lava)
    m_glows.push_back(*lava);
  m_characters.resize(scene.levelCharacters.size());
  const std::size_t number = scene.vexx->number;
  const CharacterGlow glow = m_characters[number].Update(m_glows, scene.vexx->play.Get().position, passed);
  scene.levelCharacters[number].glow = glow.count > 0 ? std::optional(glow) : std::nullopt;
}

void GlowPart::Collect(const Scene& scene, float time) {
  const auto add = [&](std::uint64_t key, const Vector& position, const GlowLook& look) {
    m_glows.push_back({key, position, look});
    const float phase = static_cast<float>(key % 97); // so that two torches do not flicker together
    m_glows.back().look.strength *= 1 + look.flicker * (0.6f * std::sin(time * 11 + phase) + 0.4f * std::sin(time * 23.7f + phase * 2));
  };
  if (scene.effects) {
    const auto& all = scene.effects->Library().Effects(); // more can come while the game runs
    for (std::size_t i = m_looks.size(); i < all.size(); ++i)
      m_looks.push_back(FindEffectGlow(all[i].file));
    std::as_const(*scene.effects).World().FindShown(m_shown);
    for (const auto& [handle, effect, position] : m_shown)
      if (const GlowLook* const look = m_looks[effect])
        add(handle, position, *look);
  }
  if (scene.reactions && scene.links) {
    if (!m_objects) {
      m_objects.emplace();
      for (std::size_t i = 0; i < scene.links->objects.size(); ++i)
        if (const GlowLook* const look = FindObjectGlow(scene.links->objects[i].type->file))
          m_objects->emplace_back(i, look);
    }
    for (const auto& [object, look] : *m_objects)
      if (const auto& state = scene.reactions->Links().Get(object); state.IsDrawn())
        add(std::uint64_t{1} << 63 | object, state.position, *look); // no Handle of an effect is so large
  }
}

void GlowPart::Light(Scene& scene, float passed) {
  m_characters.resize(scene.levelCharacters.size());
  for (std::size_t i = 0; i < scene.levelCharacters.size(); ++i) {
    PlacedCharacter& character = scene.levelCharacters[i];
    if (scene.vexx && i == scene.vexx->number)
      continue;
    character.glow.reset();
    // Characters that stand in several places share their light, so only a single one can have it.
    if (m_glows.empty() || character.places.size() != 1) {
      m_characters[i].Clear();
      continue;
    }
    const auto& low = character.character.low;
    const auto& high = character.character.high;
    const Vector middle = Transform(character.places[0], {(low[0] + high[0]) / 2, (low[1] + high[1]) / 2, (low[2] + high[2]) / 2});
    if (const CharacterGlow glow = m_characters[i].Update(m_glows, middle, passed); glow.count > 0)
      character.glow = glow;
  }
}

} // namespace vexxed
