// Lets the objects of a level react while the game runs: it tells the links what happens (Vexx comes into a region, touches
// something or stands on it, a timer is over, ...), and does what their events say with the state of the objects. What can be
// seen or heard goes to an Output. Without graphics and sound.
//
//   LevelLinks links(level);
//   links.Update(passed, vexx, day, output); // once a frame; the first time also all links with the cause Setup
//
// Objects with nothing to do cost no time. Events that are not known are ignored.
// The rules follow actor_grid_and_links.cpp, actor_hierarchy_behavior_suite.cpp, actor_world_motion.cpp, actor_carriers.cpp,
// region.cpp, counters.cpp, channel_change_behaviour.cpp and the files of the events (see link_runner.hpp) of Vexx Decompiled.
// docs/notes/links.md tells which causes and events work.
#pragma once

#include "files/matrix.hpp"
#include "files/vector.hpp"
#include "game/level_effects.hpp"
#include "game/link_runner.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vexxed {

class LevelLinks {
public:
  static constexpr std::size_t kNone = LinkedLevel::kNone;

  // All objects go by their number in LinkedLevel::objects.
  struct Touch {
    std::size_t object;
    std::uint32_t types; // of the surface: Hit::types
  };
  struct Visitor { // Vexx, as he is now
    std::size_t object = kNone;
    Vector middle{};
    Matrix place = kNoChange;
    std::size_t ground = kNone; // on what he stands
    std::vector<Touch> touches; // what his body touches, also the ground
  };

  // How an object is now
  struct State {
    Matrix place = kNoChange;
    Vector position{}, degrees{}, scale{1, 1, 1};
    Vector spin{}; // degrees a second
    float opacity = 1;
    float hiddenFor = 0; // seconds; below 0 until something shows it
    bool isRendered = true, showsEffects = true, isSolid = true, isRemoved = false;
    bool isOn = true;
    std::string_view mode; // what it does; empty: nothing special

    bool IsActive() const { return !isRemoved && hiddenFor == 0; }
    bool IsDrawn() const { return IsActive() && isRendered && opacity > 0; }
    bool ShowsEffects() const { return IsActive() && showsEffects; }
    bool IsSolid() const { return IsActive() && isSolid; }
  };

  // What the player sees and hears of it. All functions may be called several times in one Update.
  class Output {
  public:
    virtual ~Output() = default;
    // Whether it is drawn, solid or shows its effects may have changed, see Get.
    virtual void ShowChange(std::size_t) {}
    virtual void Move(std::size_t) {} // it has a new place
    virtual void Remove(std::size_t) {} // for ever, with its effects and sounds
    virtual void SetMode(std::size_t, const LinkedLevel::Mode&) {}
    virtual void StartEffect(const EffectStart&) {} // the target is always known
    // The event "Play sound" for this target
    virtual void PlaySound(std::size_t, const LinkEvent&) {}
    // The event "Screen flash" for this target
    virtual void StartFlash(std::size_t, const LinkEvent&) {}
    // Vexx goes to this level, at the object with the name `entrance`; if that is empty, to the start of the level.
    virtual void GoToLevel(const std::string& /*level*/, const std::string& /*entrance*/) {}
  };

  // Values of the saved game, by file and number. Those that are missing are 0.
  using SavedValues = std::map<std::pair<std::string, int>, int>;

  // `level` must stay as it is. `seed`: for all that is left to chance
  // `saved`: what happened in the levels before, so that a door that was opened there stays open
  explicit LevelLinks(const LinkedLevel& level, std::uint32_t seed = 1, SavedValues saved = {});

  // `vexx`: null if the level is only looked at. `day`: 0 is midnight, 0.5 noon
  void Update(float seconds, const Visitor* vexx, float day, Output& output);
  // The animation of an object went on, in seconds. For those in LinkedLevel::Type::links.timed; call it after Update.
  void Animate(std::size_t object, std::string_view file, float from, float to, Output& output);

  const State& Get(std::size_t object) const { return m_objects[object].state; }
  const SavedValues& Saved() const { return m_history; }
  std::size_t CountActive() const { return m_active.size(); } // objects that have something to do each frame

  // The objects that events can show, make solid or let do something else, although they are not or do not at first
  static std::vector<bool> FindShownLater(const LinkedLevel& level);
  static std::vector<bool> FindModeChanges(const LinkedLevel& level);
  // Whether touching the object can do anything
  static bool FeelsTouch(const LinkedLevel::Object& object);

private:
  class Host;
  friend class Host;

  struct Change { // of a channel, over some time: CChannelChangeBehaviour
    int channel, kind, curve;
    float value, low, high, duration, bounce;
    float start = 0, applied = 0, time = 0;
  };
  struct Object {
    explicit Object(LinkRunner links) : runner(std::move(links)) {}
    LinkRunner runner;
    State state;
    bool isWorking = false; // in m_active
    int loop = 1;           // which round of its animation it is
    float timer = 0;        // seconds; 0: it is off
    std::vector<int> counters;
    bool holdsCounters = false;
    int instanceValue = 0;
    std::vector<Change> changes;
  };
  struct Region {
    enum class Shape : std::uint8_t { Box, Sphere, Cylinder };
    std::size_t object;
    Shape shape;
    Matrix inverse = kNoChange;
    bool isWatched; // it has links for those who come and go
    bool isInside = false;
    std::vector<std::size_t> added, removed; // in m_regions: parts of it, and holes in it
  };

  void Handle(std::size_t object, const LinkTrigger& trigger);
  void Handle(std::size_t object, CauseKind kind);
  LinkTrigger TriggerByVexx(CauseKind kind) const;
  void HandleForAll(const LinkTrigger& trigger);
  void Begin();
  void UpdateDay();
  void UpdateRegions();
  void UpdateTouches();
  void UpdateObject(std::size_t object, float seconds);
  void Work(std::size_t object); // from now on it is updated each frame, until it has nothing more to do
  bool IsIdle(const Object& object) const;

  std::vector<std::size_t> FindTargets(LinkTarget target, std::uint32_t id, const std::string& name, std::size_t self,
                                       std::uint32_t other) const;
  void Happen(std::size_t self, const LinkEvent& event, std::uint32_t other);
  void Apply(std::size_t self, const LinkEvent& event, std::size_t target);
  std::optional<bool> Holds(std::size_t self, const LinkCondition& condition, std::uint32_t other) const;
  bool Accepts(const LinkCause& cause, const LinkTrigger& trigger) const;

  void StartEffects(std::size_t self, const LinkEvent& event, std::uint32_t other);
  void ChangeState(std::size_t object, const State& next); // tells the output what is different
  void SetPlace(std::size_t object);
  void Remove(std::size_t object);
  void Reset(std::size_t object);
  void SetTimer(std::size_t object, const LinkParameters& parameters);
  void ChangeCounter(std::size_t object, const LinkParameters& parameters);
  void SetCounter(std::size_t object, std::size_t counter, int value);
  void ChangeMode(std::size_t object, const LinkParameters& parameters);
  void ChangeHistory(const LinkParameters& parameters);
  void ChangeLevel(const LinkParameters& parameters);
  void ChangeChannel(std::size_t object, const LinkParameters& parameters);
  void MergeRegion(std::size_t source, std::size_t target, bool isHole);
  bool AdvanceChange(std::size_t object, Change& change, float seconds); // false: it is over
  float GetChannel(const State& state, int channel) const;
  void SetChannel(std::size_t object, int channel, float value);
  void AddToChannel(std::size_t object, int channel, float value, float low, float high);
  std::optional<float> ReadChannel(std::size_t object, int channel) const; // for conditions, which count them differently
  bool Contains(const Region& region, const Vector& point, int depth) const;
  int History(const std::string& file, int item) const;
  float Random(float low, float high);

  const LinkedLevel& m_level;
  std::vector<Object> m_objects;
  std::unordered_map<std::uint32_t, std::size_t> m_byId;
  std::vector<std::size_t> m_active;
  std::vector<Region> m_regions;
  std::vector<std::size_t> m_dayObjects, m_historyObjects;
  SavedValues m_history;
  std::array<float, 5> m_calculator{};
  std::minstd_rand m_random;
  int m_updates = 0;
  float m_day = 0.5f;
  int m_minute = -1; // of the day, at the last update
  std::size_t m_ground = kNone;
  Visitor m_vexx; // kNone if he is not there
  Output* m_output = nullptr; // only during a function
};

} // namespace vexxed
