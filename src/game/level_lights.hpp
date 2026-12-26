// The lights of a level: how they are set, which of them reach an object, and what the graphics chip gets of them.
//
// Each is an object of a kind such as "Static Light Sun", with these settings:
//   LIGHTCOLOR  red is the lowest byte      LIGHTINTENSITY  its strength      DYNAMICONLY  it only lights characters
//   SUNTYPE  0 for a sun that is endlessly far away, in the direction of its position
// A point light reaches as far as half the size of its object. Links change colour and strength through the channels
// 39 to 43, and what counts for the whole level (LevelTuning) through 49 to 51 and 63 to 68. The rules follow Light.cpp and ps2_material_and_shadow_managers.cpp of Vexx Decompiled. See docs/notes/lights.md.
#pragma once

#include "files/compiled_text.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace vexxed {

struct LevelLight {
  // The files also have "Static Light Ambient", but on the GameCube nothing uses it. See LevelTuning.
  enum class Kind : std::uint8_t { Sun, Point, Directional };
  Kind kind = Kind::Point;
  bool isDynamic = false; // only these also light the level itself, which has its light stored in it
  bool hasPlace = false;  // only for a sun: its light comes from its position
  bool isForCharacters = false;
  float strength = 0.5f;
  std::array<float, 3> color{}; // from 0 to 1

  // Nothing if this kind of object (ACTOR_CODE) is no light
  static std::optional<LevelLight> OfKind(std::string_view code);
  void Apply(const TextPart& settings);

  // CMachinePartFormula::OutputChannelType
  static bool IsChannel(int channel) { return channel >= kStrength && channel <= kGray; }
  float Get(int channel) const;
  void Set(int channel, float value);

private:
  enum : int { kStrength = 39, kRed, kGreen, kBlue, kGray };
};

// How bright all of a level is. Most levels change it, many of them with the time of day.
struct LevelTuning {
  float brightness = 1.7f; // of the finished picture
  float leastLight = 0;    // of the light stored in the level, where its picture is black
  float world = 1, object = 0.5f; // the light that is everywhere, for these kinds
  float characterLights = 1.5f, objectLights = 1; // how strong the lights are for them
  std::array<float, 3> color{1, 1, 1};            // of the light that is everywhere

  // CMachinePartFormula::OutputChannelType
  static bool IsChannel(int channel) { return (channel >= kRed && channel <= kBlue) || (channel >= kBrightness && channel <= kObjectLights); }
  float Get(int channel) const;
  void Set(int channel, float value);

  // By how much the picture gets brighter when the original shows it
  float Factor() const;

private:
  enum : int { kRed = 49, kGreen, kBlue, kBrightness = 63, kLeastLight, kWorld, kObject, kCharacterLights, kObjectLights };
  float* Find(int channel); // null for other channels
};

// What is lit. The original has different rules for each.
enum class LitKind : std::uint8_t {
  None,      // it keeps its own colours
  World,     // the level, and objects that belong to it
  Object,    // other objects without a skeleton
  Character, // those with one
};

class LevelLights {
public:
  static constexpr std::size_t kMost = 4; // for one object

  // Numbers of the lights that reach something, the nearest first
  struct Chosen {
    std::array<std::uint8_t, kMost> numbers{};
    std::uint8_t count = 0;
    bool operator==(const Chosen&) const = default;
  };
  // At a distance d, a light has its colour / (constant + linear * d).
  struct ForChip {
    Vector position;
    std::array<std::uint8_t, 3> color;
    float constant, linear;
  };

  explicit LevelLights(const LevelTuning& tuning = {}) : m_tuning(tuning) {}
  // `size`: of the object of the light
  void Add(const LevelLight& light, const Vector& position, float size, bool isOn = true);

  // `point`: where the object stands. For World it does not matter.
  Chosen Choose(LitKind kind, const Vector& point) const;
  ForChip Get(LitKind kind, std::size_t number) const;
  std::array<std::uint8_t, 3> Ambient(LitKind kind) const; // the light that is everywhere
  // Where the light seems to come from that throws a shadow at this point: the middle of all lights, and the stronger ones
  // count more. Nothing if the level has no lights, not even some that are off.
  std::optional<Vector> ShadowSource(const Vector& point) const;
  const LevelTuning& Tuning() const { return m_tuning; }

private:
  struct Placed {
    LevelLight light;
    Vector position;
    float reach;
  };
  LevelTuning m_tuning;
  std::vector<Placed> m_lights;
  bool m_hasLights = false;
};

} // namespace vexxed
