// What creatures hold in their hands, throw and spit: the weapons and shields of Shadow Minions, the balls of Flemblossoms.
// The links of a creature say when it gets something ("SpawnActor") and when it throws it ("Vel.").
//
//   1. Load reads all that the creatures of a level can get, before the first frame.
//   2. Each frame, after the creatures were moved: Update, and hurt Vexx if it says so.
#pragma once

#include "creatures/creature_settings.hpp"
#include "creatures/flying_things.hpp"
#include "files/links.hpp"
#include "files/matrix.hpp"
#include "game/level_effects.hpp"
#include "particles/lightning.hpp"
#include "video/model.hpp"
#include "video/particle_effects.hpp"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class LevelReactions;

class CreatureThings {
public:
  // Everything must stay where it is. `models`: those that are drawn; new ones are added at its end.
  CreatureThings(const LinkedLevel& level, std::vector<PlacedModel>& models, ParticleEffects& effects) : m_level(level), m_models(models), m_effects(effects) {}

  void Load(const std::vector<std::size_t>& objects, const ParticleEffects::Files& files); // those of the creatures
  bool IsEmpty() const { return m_kinds.empty(); }

  struct Owner {
    std::size_t object;
    Species species;
    Vector position;
    bool isShown;    // else what it holds is not drawn, either
    bool isStriking; // then its weapon hurts
  };
  void Spawn(const Owner& owner, const LinkEvent& event, const Matrix& place, const Vector& target);
  void Throw(const Owner& owner, const LinkEvent& event, const Vector& target);
  // Lightning from a hot point of `object` to one of `to`, or, without it, to the place `target`, as the event "LtngTrig" of its links says. For this frame.
  // `screams`: that of Yabu's scream
  void Strike(std::size_t object, const LevelReactions& reactions, std::optional<std::size_t> to, const Vector& target, float passed, bool screams = false);
  void Drop(std::size_t object); // all that it holds is gone

  struct Hit { // on Vexx
    std::size_t owner; // the object
    Vector source;     // where it came from
    float damage;
  };
  // `findOwner`: nothing if it is gone; then also what it held
  const std::vector<Hit>& Update(float passed, const LevelReactions& reactions, const SolidWorld& solids, const Prey* prey,
                                         const std::function<std::optional<Owner>(std::size_t object)>& findOwner);

private:
  static constexpr std::size_t kNone = static_cast<std::size_t>(-1);

  struct Kind {
    std::size_t model = kNone; // in m_models; or it is only an effect
    float scale = 1, radius = 0.3f, solid = 0.1f, gravity = 0;
    std::string grip; // its hot point that is held
    std::string hand; // that of the creature, if it has another name
    Vector gripPlace{};
    Vector blade{}; // the middle of the ball with `radius` that hurts
    float damage = 0; // 0: it is a shield
    std::vector<std::size_t> effects, endEffects;
  };
  struct Held {
    std::size_t owner, kind;
    Matrix place = kNoChange;
    std::optional<Matrix> turn = {}; // from the bone to it, if it has a `hand`
  };
  struct Flight { // what is drawn of a flying thing
    std::size_t number;
    std::vector<ParticleWorld::Handle> effects;
  };
  struct Glow { // effects around a ghost, while it is seen
    std::size_t owner;
    std::vector<ParticleWorld::Handle> effects;
  };
  struct Bolt {
    std::size_t owner;
    Lightning line;
    bool isUsed = true;
  };
  struct BoltKind {
    LightningSettings settings;
    std::string from, to; // the hot points
    std::size_t effect;
  };
  void LoadFor(const LinkedLevel::Type& type, const ParticleEffects::Files& files);
  void LoadBolt(const std::string& type, const LinkEvent& event, const ParticleEffects::Files& files);
  std::optional<Kind> Read(const std::string& name, const ParticleEffects::Files& files, std::string& error);
  void Fly(FlyingThing thing);

  const LinkedLevel& m_level;
  std::vector<PlacedModel>& m_models;
  ParticleEffects& m_effects;
  std::vector<Kind> m_kinds;
  std::map<std::string, std::size_t> m_numbers; // of the files, in m_kinds
  std::vector<Held> m_held;
  std::vector<Flight> m_flights;
  std::vector<Glow> m_glows;
  std::map<std::string, BoltKind> m_boltKinds; // by the file of the type
  std::vector<Bolt> m_bolts;
  FlyingThings m_flying;
  std::vector<Hit> m_hits;
};

} // namespace vexxed
