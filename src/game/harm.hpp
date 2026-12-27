// What an object does to those who touch it: flames, steam, spikes, presses and the depth under a level. Without graphics.
// The rules follow CDamageBehaviour in DamageBehaviour.cpp of Vexx Decompiled.
#pragma once

#include "files/compiled_text.hpp"

#include <cstdint>

namespace vexxed {

// How Vexx is hurt, or dies of it
enum class HarmKind { Usual, Squashed, Crushed, Frozen, Drowned, Quicksand, Lava, Fire, Fall, OtherFall, Shock };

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
