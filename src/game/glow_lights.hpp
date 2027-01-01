// Light from things that shine, such as torches and the burning claws. The original has nothing like it: it belongs to the graphics
// setting "Lava glow". What is here only chooses and mixes the lights, without graphics. See docs/notes/lights.md.
#pragma once

#include "files/vector.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace vexxed {

// What a light of this kind looks like. The numbers of the colours go to 255.
struct GlowLook {
  std::array<float, 3> color{};
  std::array<float, 3> tint{}; // what it takes from the colours of something in its full light, which may be as red as it can be already
  float strength = 1;
  float reach = 0;   // metres, and it becomes weaker up to there. 0: everywhere the same
  float fade = 0;    // how fast it becomes weaker on the character itself, with the square of the distance; for what he holds in his hand
  float flicker = 0; // a part of its strength
  float room = 0;    // the part of the level's light that gives way to it. Characters have nearly full light everywhere, so more could not be seen.
};

struct Glow {
  std::uint64_t key = 0; // the same in each frame, and no other glow has it
  Vector position{};
  GlowLook look;
  bool isSoft = false; // its strength never jumps, so nothing has to be done about that
};

// The light of a particle effect, by the name of its file; null if it gives none. The effects are chosen by hand, because waterfalls and
// dust are drawn as brightly as fire.
const GlowLook* FindEffectGlow(std::string_view file);

// The lights that fall on one character, which are not of the level
struct CharacterGlow {
  static constexpr std::size_t kMost = 3;
  struct Light {
    Vector position{}; // in the level
    std::array<std::uint8_t, 3> color{};
    float fade = 0;
  };
  std::array<Light, kMost> lights{};
  std::size_t count = 0;
  std::array<std::uint8_t, 3> tint{255, 255, 255}; // all of him takes on this colour
  float levelLight = 1; // the part of the level's light that is left
};

// Chooses the strongest for one character. They come and go softly, also when another one becomes the strongest.
class GlowOn {
public:
  // Once a frame. `place`: the middle of the character. `passed`: seconds; after a jump in time everything changes at once.
  CharacterGlow Update(std::span<const Glow> glows, const Vector& place, float passed);
  void Clear() { m_slots = {}; }

private:
  struct Slot {
    Glow glow;
    float strength = 0; // 0: it is free
  };
  std::array<Slot, CharacterGlow::kMost> m_slots{};
};

} // namespace vexxed
