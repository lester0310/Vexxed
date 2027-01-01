// All particle effects that a level uses, ready to be shown: their files are read once, and the formulas translated.
#pragma once

#include "files/matrix.hpp"
#include "files/links.hpp"
#include "files/particles.hpp"
#include "files/trails.hpp"
#include "particles/formula.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

// A move, turn and size as one matrix
Matrix ToMatrix(const ParticleOffset& offset);

class ParticleLibrary {
public:
  using ReadFile = std::function<std::optional<std::vector<std::uint8_t>>(const std::string& name, std::string& error)>;
  static constexpr std::size_t kNone = static_cast<std::size_t>(-1);

  struct Kind {
    Particle settings;
    std::optional<Formula> time, alpha;
    std::array<std::optional<Formula>, 3> position, turn, scale;
    std::optional<Matrix> first;
    std::size_t firstPicture = kNone; // in Pictures()
    std::size_t pictures = 0;
    std::size_t model = kNone; // in Models()
    std::size_t trail = kNone; // in Trails()
    LinkSet links;             // what it causes
    std::map<std::string, std::size_t> starts; // the effects that these links start, by the names in the events
  };
  struct Trail {
    TrailSettings settings;
    std::size_t firstPicture = kNone; // in Pictures(); kNone: only colors
  };
  struct Emitter {
    ParticleEmitter settings;
    std::optional<Matrix> offset;
    std::size_t effect = kNone; // what it emits; nothing if that could not be read
  };
  struct Effect {
    struct Item {
      std::size_t kind;
      std::size_t emitter = kNone;
      std::optional<Matrix> offset;
    };
    std::vector<Item> items; // the others belong to the first
    float radius = 0;
    std::string file; // its name, or that of its only particle
  };

  // `name` as in the files of the game: with .eff an effect, otherwise a single particle. Reads it only the first time.
  // Returns kNone, and a message in `error`, if it cannot be read.
  std::size_t Load(const std::string& name, const ReadFile& read, std::string& error);

  const std::vector<Effect>& Effects() const { return m_effects; }
  const std::vector<Kind>& Kinds() const { return m_kinds; }
  const std::vector<Emitter>& Emitters() const { return m_emitters; }
  const std::deque<Trail>& Trails() const { return m_trails; } // their places in the memory do not change
  // The files of the textures and models. Somebody else must read them.
  const std::vector<std::string>& Pictures() const { return m_pictures; }
  const std::vector<std::string>& Models() const { return m_models; }

private:
  std::size_t LoadKind(const std::string& name, const ReadFile& read, std::string& error);
  std::size_t LoadTrail(const std::string& name, const ReadFile& read);
  std::size_t AddPictures(const std::string& name, int count);
  std::size_t LoadEmitter(const std::string& name, const ReadFile& read, std::string& error);

  std::vector<Effect> m_effects;
  std::vector<Kind> m_kinds;
  std::vector<Emitter> m_emitters;
  std::deque<Trail> m_trails;
  std::optional<std::vector<TrailSettings>> m_allTrails; // of the file, once it is needed
  std::vector<std::string> m_pictures, m_models;
  std::map<std::string, std::size_t> m_effectNames, m_kindNames, m_emitterNames, m_pictureNames, m_modelNames, m_trailNames;
};

} // namespace vexxed
