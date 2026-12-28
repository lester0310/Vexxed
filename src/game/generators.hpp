// Generators: objects that nobody sees and that make others while they are on, mostly creatures. The Shriekers use them: when one sees
// Vexx it screams, and its links turn generators on for a second, out of which Puggles come. Without graphics.
// The rules follow Generator.cpp of Vexx Decompiled. See docs/notes/generators.md.
//
//   G_A1  the file of what it makes          G_P1  its chance in percent; 0: always
//   G_N1  so many may be there at once       G_M1  so many it makes in all; 0: no limit
//   G_T   seconds from one to the next       G_TV  up to so much more or less
//   G_X, G_Y, G_Z  how wide the place is where they appear; 0: as wide as the generator is large
//   G_D   not while the camera is nearer     G_F   1: only where the camera does not look, 2: only where it does
#pragma once

#include "files/compiled_text.hpp"
#include "files/vector.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace vexxed {

struct LinkedLevel;
class LevelLinks;

struct GeneratorSettings {
  static constexpr char kCode[] = "Generator"; // ACTOR_CODE
  static constexpr std::uint32_t kUnseen = 1, kSeen = 2; // of `looks`

  std::string file; // empty: it makes nothing
  float chance = 0;
  int mostAlive = 0, mostMade = 0;
  float every = 0, varies = 0;
  Vector range{};
  float cameraDistance = 0;
  std::uint32_t looks = 0;
  float reach = 50; // AU_D: it stands still while Vexx is farther away; below 0: never. Decision: the value of those that do not say it

  void Apply(const TextPart& settings); // actor_variables, first of the type and then of the object
  int CountSpares() const;              // so many must be kept for it
};

class Generators {
public:
  struct Camera {
    Vector position{};
    std::function<bool(const Vector& place, float radius)> sees; // a ball
  };
  // Makes one of this file there, and returns the number of the new object, or LinkedLevel::kNone
  using Make = std::function<std::size_t(std::size_t generator, const std::string& file, const Vector& place)>;

  explicit Generators(const LinkedLevel& level, std::uint32_t seed = 1);
  bool IsEmpty() const { return m_generators.empty(); }
  void Update(float seconds, const LevelLinks& links, const Vector& vexx, const Camera& camera, const Make& make);
  // CGenerator::ReplaceRecords: updates tracked alive objects when a generated creature transforms into another type.
  void ReplaceRecord(std::size_t oldObject, std::size_t newObject);

private:
  struct Generator {
    std::size_t object;
    const GeneratorSettings* settings;
    std::vector<std::size_t> spares; // that it can use, together with others for the same file
    float left;                      // seconds until it tries again
    int made = 0;
    std::vector<std::size_t> alive;
  };
  float Random(float least, float most);
  bool CanMake(Generator& generator, const LevelLinks& links, const Camera& camera);
  Vector FindPlace(const Generator& generator, const LevelLinks& links);

  std::vector<Generator> m_generators;
  std::minstd_rand m_random;
};

} // namespace vexxed
