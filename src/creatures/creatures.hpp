// All creatures of a level that the port knows: they live at the speed of the game, 60 steps a second, as long as Vexx is
// not too far away. It draws nothing.
//
//   1. Add each creature.
//   2. Each frame: Strike for each blow of Vexx, then Update, and do what its events say.
#pragma once

#include "collision/solid_world.hpp"
#include "creatures/creature.hpp"
#include "creatures/creature_settings.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace vexxed {

class Creatures {
public:
  struct Event : Creature::Event {
    std::size_t creature;
  };
  // Between the last two steps, so that it moves smoothly
  struct Shown {
    Vector position{};
    float yaw = 0;
    float height = 1;
    float pitch = 0; // radians, up
    float lean = 0;
  };

  explicit Creatures(std::uint32_t seed = 1) : m_random(seed) {}

  // Returns its number.
  std::size_t Add(CreatureSettings settings, const Vector& position, float yaw);
  // It becomes another one, for example at night.
  void Replace(std::size_t creature, CreatureSettings settings, const Vector& position, float yaw);
  void LetDieForever(std::size_t creature); // what a generator has made does not come back after its death
  std::size_t Count() const { return m_creatures.size(); }
  const Creature& Get(std::size_t creature) const { return m_creatures[creature].body; }
  Shown Show(std::size_t creature) const;
  void MoveTo(std::size_t creature, const Vector& position);
  // A link of the level moved it by this much. Far away it is put there, else walls stop it.
  void Carry(std::size_t creature, const Vector& way);
  void SetParts(std::size_t creature, std::vector<Vector> places) { m_creatures[creature].body.SetParts(std::move(places)); }
  void SetOpacity(std::size_t creature, float opacity) { m_creatures[creature].body.SetOpacity(opacity); }
  bool IsAnyHolding() const {
    return std::any_of(m_creatures.begin(), m_creatures.end(), [](const auto& one) { return one.body.IsHolding() && !one.body.IsGone(); });
  }
  bool IsAnyStopping() const {
    return std::any_of(m_creatures.begin(), m_creatures.end(), [](const auto& one) { return one.body.StopsPrey() && !one.body.IsGone(); });
  }
  bool IsAnyStoppingButtons() const {
    return std::any_of(m_creatures.begin(), m_creatures.end(), [](const auto& one) { return one.body.StopsButtons() && !one.body.IsGone(); });
  }
  bool HasAnyPunched() const {
    return std::any_of(m_creatures.begin(), m_creatures.end(), [](const auto& one) { return one.body.HasPunched() && !one.body.IsGone(); });
  }
  bool IsAnyGuarding() const {
    return std::any_of(m_creatures.begin(), m_creatures.end(), [](const auto& one) { return one.body.GuardsPrey() && !one.body.IsGone(); });
  }
  // A link says something to it. `prey`: Vexx, if he is there
  // `isAboutVexx`: false if the link names somebody else as the one that the message is about
  void Hear(std::size_t creature, std::string_view message, const Prey* prey, bool isAboutVexx = true) { m_creatures[creature].body.Hear(message, prey, isAboutVexx); }
  void SetRing(std::size_t creature, const Creature::Ring& ring) { m_creatures[creature].body.SetRing(ring); }
  void SetHomeRegion(std::size_t creature, Creature::HomeRegion region) { m_creatures[creature].body.SetHomeRegion(std::move(region)); }
  void SetRoute(std::size_t creature, Creature::Route route) { m_creatures[creature].body.SetRoute(std::move(route)); }
  void SetLifeTime(std::size_t creature, float seconds) { m_creatures[creature].body.SetLifeTime(seconds); }
  void CommandTo(std::size_t creature, const Vector& point);
  // Yabu: the places where he can appear, and the wraiths that he makes, which must be told that they are his
  void SetPillars(std::size_t creature, const std::array<Vector, Creature::kYabuPoints>& tops) { m_creatures[creature].body.SetPillars(tops); }
  void SetPoints(std::size_t creature, const std::array<Vector, Creature::kYabuPoints>& points) { m_creatures[creature].body.SetPoints(points); }
  void Serve(std::size_t creature, std::size_t yabu) { m_creatures[creature].body.Serve(m_creatures[yabu].body); }
  // Those that come out of a Goo Beast. Each dead one makes two, but only until there are more than so many extra ones: then only one.
  static constexpr int kMostExtra = 4;
  enum class Brood { None, First, Extra }; // None: it has always been there
  // The next one that `mother` has let out (Splits), and the one which has now appeared for it. They do not come back after their death.
  Brood TakeUnborn(std::size_t mother);
  void Raise(std::size_t creature, Brood brood);
  Brood BroodOf(std::size_t creature) const { return m_creatures[creature].brood; }
  void Lose(Brood brood) { m_extra -= brood == Brood::Extra ? 1 : 0; }

  void SetWays(const WayPoints* ways); // for all that have been added; they must stay where they are
  void SetTool(std::size_t creature, int tool) { m_creatures[creature].body.SetTool(tool); }
  void HasHit(std::size_t creature) { m_creatures[creature].body.HasHit(); }

  void Strike(const Blow& blow) { m_blows.push_back(blow); }
  // Harm that is no blow: his fire, or an event of the level
  void Burn(std::size_t creature, float damage);
  void Push(std::size_t creature, const Vector& speed);
  // Brain-dead cheat (m_AllCreaturesAreBrainDead): they do not think or walk, but still move on the spot, fall, take blows and hurt by touch.
  void SetBrainDead(bool on) { m_brainDead = on; }
  // `prey`: null if Vexx is not there; then nothing moves. `isActive`: whether this creature is there now
  const std::vector<Event>& Update(float seconds, const SolidWorld& world, const Prey* prey, const std::function<bool(std::size_t)>& isActive);

  static constexpr std::size_t kNone = static_cast<std::size_t>(-1);
  // The other end of the lightning that begins at this creature, or kNone
  std::size_t PartnerOf(std::size_t creature) const { return m_creatures[creature].leads ? m_creatures[creature].partner : kNone; }

private:
  struct One {
    std::unique_ptr<CreatureSettings> settings;
    Creature body;
    Shown last;
    std::size_t partner = kNone; // of a Blast Bug, and which of them leads
    bool leads = false;
    Brood brood = Brood::None;
    std::vector<Brood> unborn;
  };
  One Make(CreatureSettings settings, const Vector& position, float yaw);
  static Shown Now(const Creature& body) { return {body.position, body.yaw, body.height, body.pitch, body.lean}; }
  void Collect(std::size_t creature);
  void Split(std::size_t creature);
  void PairBugs(const SolidWorld& world, const Prey& prey, const std::vector<std::size_t>& near); // creature_bugs.cpp
  void LeadServants(const std::vector<std::size_t>& near); // creature_yabu.cpp

  std::vector<One> m_creatures;
  std::vector<Blow> m_blows;
  struct Burnt {
    std::size_t creature;
    float damage;
  };
  std::vector<Burnt> m_burns;
  int m_extra = 0; // Goo Beasts
  std::size_t m_struck = kNone; // by the last first slash
  std::vector<Event> m_events;
  std::vector<Creature::Event> m_new;
  Creature::Random m_random;
  float m_waiting = 0; // time that is less than a step
  bool m_brainDead = false;
};

} // namespace vexxed
