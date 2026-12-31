// What an object does to those who touch it: flames, steam, spikes, presses and the depth under a level. Without graphics.
// The rules follow CDamageBehaviour in DamageBehaviour.cpp of Vexx Decompiled.
#pragma once

#include "files/compiled_text.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string_view>

namespace vexxed {

// How Vexx is hurt, or dies of it
enum class HarmKind { Usual, Squashed, Crushed, Frozen, Drowned, Quicksand, Lava, Fire, Fall, OtherFall, Shock };

// CPlayerObject::HandleDamage: in this one level a shock also gets through the moment after a hit, a link's protection and the stone.
inline bool ShockAlwaysHurtsIn(std::string_view levelFile) {
  constexpr std::string_view kName = "podling_garden";
  return std::search(levelFile.begin(), levelFile.end(), kName.begin(), kName.end(),
                     [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; }) != levelFile.end();
}

struct HarmSettings {
  std::uint32_t targets = 0; // the kinds of objects that it hurts, bits of LinkedLevel::Type::kinds
  float touch = 0, entry = 0; // below 0 it heals
  bool isPerSecond = false;   // `touch`
  float pause = 0;            // seconds until it hurts again
  HarmKind kind = HarmKind::Usual;

  void Apply(const TextPart& settings); // actor_variables, first of the type and then of the object
  static constexpr std::uint32_t kCreatures = 32;
  bool HurtsCreatures() const { return (targets & kCreatures) != 0 && touch > 0; }
  bool HurtsVexx() const { return (targets & 8) != 0 && (touch != 0 || entry != 0); }
};

} // namespace vexxed
