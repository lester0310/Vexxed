#include "glow_lights.hpp"

#include <algorithm>
#include <utility>

namespace vexxed {
namespace {

constexpr float kLeast = 0.01f; // less cannot be seen

constexpr float kRoom = 0.5f;

constexpr GlowLook Lamp(std::array<float, 3> color, std::array<float, 3> tint, float reach, float flicker = 0.05f, float room = kRoom, float shine = 0) {
  return {color, tint, 1, reach, 0, flicker, room, shine};
}
constexpr GlowLook Fire(float reach, float shine = 0) { return Lamp({255, 125, 35}, {0, 28, 60}, reach, 0.12f, 0.6f, shine); }
// Blue light on something orange is green. So these keep more red than what they look like.
constexpr GlowLook Blue(float reach) { return Lamp({120, 145, 255}, {18, 14, 0}, reach, 0.03f, 0.25f); }

using Entry = std::pair<std::string_view, GlowLook>;
constexpr Entry kEffects[] = {
    // Vexx's own
    {"jinx\\ekeffects\\gauntlethothands.eff", {{110, 155, 255}, {25, 20, 0}, 1, 3, 0.8f, 0.15f, 0.25f, 0.4f}}, // one on each hand
    {"jinx\\powerups\\energy_hit\\eh_v2.eff", Lamp({75, 130, 255}, {25, 22, 0}, 8, 0.1f, kRoom, 1.6f)},
    {"jinx\\powerups\\energy_hit\\eh_explosion.eff", {{130, 170, 255}, {20, 15, 0}, 1, 10, 0, 0, kRoom, 1.4f, 0.6f}},
    // Torches, candles and fires
    {"glows\\latern_glow.eff", Lamp({255, 190, 100}, {0, 18, 55}, 11, 0.05f, 0.6f)},
    {"erikk\\candle_ek.eff", Lamp({255, 180, 95}, {0, 14, 40}, 10, 0.12f)},
    {"world_one\\hall_of_heroes\\medium_motha_flame.eff", Fire(10)},
    {"world_one\\hall_of_heroes\\big_motha_flame.eff", Fire(14)},
    {"world_one\\level_one\\barrel_fire.eff", Fire(10, 0.8f)},
    {"world_five\\inside_volcano\\bigburnv.eff", Fire(14)},
    {"world_six\\endgamefinal\\burn_ek_flame.eff", Fire(8)},
    {"world_three\\smoke\\hurt_fire_vent.eff", Lamp({255, 80, 50}, {0, 35, 45}, 8, 0.12f)},
    // Other lamps
    {"world_six\\electricfx\\elec_lamp.eff", Lamp({150, 60, 255}, {25, 45, 0}, 12, 0.15f)},
    // Balls of fire that others throw
    {"fire\\fire_ball_core.eff", Fire(8, 0.8f)},
    {"spitters\\mainfireball.eff", Fire(9, 0.8f)},
    {"world_six\\endgamefinal\\yabu_fb_small.eff", Fire(7, 0.8f)},
    {"world_six\\endgamefinal\\y_throwbig_fb.eff", Fire(14, 1)},
};

// The hub: each of these has a dark twin, and the links show one of the two. The thing in the middle always shines.
constexpr Entry kObjects[] = {
    {"hubdoor_powered.atr", Blue(9)},
    {"glyphstrip_powered.atr", Blue(5)},
    {"sygil_ring_powered.atr", Blue(6)},
    {"sygil_n60.atr", Blue(7)},
    {"light_beam.atr", Lamp({150, 165, 255}, {16, 12, 0}, 13, 0.03f, 0.25f)},
};

const GlowLook* Find(std::span<const Entry> all, std::string_view file) {
  for (const auto& [name, look] : all)
    if (file.ends_with(name) && (file.size() == name.size() || file[file.size() - name.size() - 1] == '\\'))
      return &look;
  return nullptr;
}

float StrengthAt(const Glow& glow, const Vector& place) {
  using namespace vector_math;
  if (glow.look.reach <= 0)
    return glow.look.strength;
  const Vector way = glow.position - place;
  const float left = 1 - Dot(way, way) / (glow.look.reach * glow.look.reach);
  return left > 0 ? glow.look.strength * left * left : 0;
}

} // namespace

const GlowLook* FindEffectGlow(std::string_view file) { return Find(kEffects, file); }
const GlowLook* FindObjectGlow(std::string_view file) { return Find(kObjects, file); }

void GlowAges::Update(std::vector<Glow>& glows, float passed) {
  if (passed < 0 || passed > 1)
    m_ages.clear();
  for (Age& one : m_ages)
    one.isThere = false;
  std::erase_if(glows, [&](Glow& glow) {
    if (glow.look.lasts <= 0)
      return false;
    auto found = std::find_if(m_ages.begin(), m_ages.end(), [&](const Age& one) { return one.key == glow.key; });
    if (found == m_ages.end())
      found = m_ages.insert(m_ages.end(), {glow.key, 0, true});
    else
      found->age += passed;
    found->isThere = true;
    glow.look.strength *= 1 - std::min(found->age / glow.look.lasts, 1.0f);
    return glow.look.strength <= 0;
  });
  std::erase_if(m_ages, [](const Age& one) { return !one.isThere; });
}

CharacterGlow GlowOn::Update(std::span<const Glow> glows, const Vector& place, float passed) {
  constexpr float kChange = 0.2f; // seconds from nothing to full strength
  struct Wanted {
    const Glow* glow = nullptr;
    float strength = 0;
  };
  std::array<Wanted, CharacterGlow::kMost> wanted{}; // the strongest first
  for (const Glow& glow : glows) {
    Wanted next{&glow, StrengthAt(glow, place)};
    if (next.strength < kLeast)
      continue;
    for (Wanted& one : wanted)
      if (one.glow == nullptr || next.strength > one.strength)
        std::swap(one, next);
  }
  const float step = passed < 0 || passed > 1 ? 1000.0f : passed / kChange;
  for (Slot& slot : m_slots) {
    if (slot.strength <= 0)
      continue;
    const auto same = std::find_if(glows.begin(), glows.end(), [&](const Glow& glow) { return glow.key == slot.glow.key; });
    if (same != glows.end())
      slot.glow = *same; // it may move, also while it goes out
    const auto found = std::find_if(wanted.begin(), wanted.end(), [&](const Wanted& one) { return one.glow && one.glow->key == slot.glow.key; });
    const float goal = found != wanted.end() ? std::exchange(*found, {}).strength : 0;
    slot.strength = slot.glow.isSoft && goal > 0 ? goal : slot.strength + std::clamp(goal - slot.strength, -step, step);
  }
  for (const Wanted& one : wanted) {
    if (one.glow == nullptr)
      continue;
    const auto free = std::find_if(m_slots.begin(), m_slots.end(), [](const Slot& slot) { return slot.strength <= 0; });
    if (free == m_slots.end())
      break; // as soon as another one is out
    *free = {*one.glow, one.glow->isSoft ? one.strength : std::min(one.strength, step)};
  }
  CharacterGlow all;
  std::array<float, 3> taken{};
  float room = 0;
  for (const Slot& slot : m_slots) {
    if (slot.strength < kLeast)
      continue;
    const float strength = std::min(slot.strength, 1.0f);
    auto& light = all.lights[all.count++];
    light.position = slot.glow.position;
    light.fade = slot.glow.look.fade;
    room += slot.glow.look.room * strength;
    for (std::size_t i = 0; i < 3; ++i) {
      light.color[i] = static_cast<std::uint8_t>(slot.glow.look.color[i] * strength);
      taken[i] += slot.glow.look.tint[i] * strength;
    }
  }
  for (std::size_t i = 0; i < 3; ++i)
    all.tint[i] = static_cast<std::uint8_t>(255 - std::min(taken[i], 110.0f));
  all.levelLight = 1 - std::min(room, 0.6f);
  return all;
}

} // namespace vexxed
