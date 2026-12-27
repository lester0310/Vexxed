// Decides which links of an object happen, and when (see files/links.hpp). It knows nothing of graphics or sound: the
// game tells it the causes and gets the events.
//
// The rules follow Trigger in link.cpp, Start and Update in link_event.cpp, CRechargingLinkCauses in link_cause.cpp,
// HandleCause in actor_grid_and_links.cpp, actor_time_events.cpp and the causes in link_event_parameters.cpp and
// predefined_link_causes.cpp of Vexx Decompiled.
#pragma once

#include "files/links.hpp"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace vexxed {

// Something that happens to an object. Fill in what the comment of the cause says; for all others only `kind` and `other`.
struct LinkTrigger {
  CauseKind kind = CauseKind::Unknown;

  // The other object: `other` is any number that the game wants to get back with the events. The rest is for Collided,
  // Entered, Exited, EmbarkedBy, DisembarkedBy, Spawned, Drop, Dropped, EnteredByPlayerWith and (only `kinds`) Damaged.
  std::uint32_t other = 0;
  std::uint32_t kinds = 0;     // the bits of its setting TYPE; 0 also if there is no other object
  std::string_view type = {};       // its .atr file, written as in the .ati file
  std::string_view objectName = {};

  // Collided: the kinds of the material that was hit. UpdateState: 1 the game begins to move it,
  // 2 stops. Focus: 1 gets it, 2 loses it. Platform: 1 is down, 2 is up again. Level: see docs/notes/links.md.
  // HitByVexx, HitByCreature: 1 with damage or 2 without, and the bits 4 or 8 and 16 or 32 in the same way.
  std::uint32_t bits = 0;
  // Counter, History: number of the item. Damaged: the kind of damage. HitByVexx, HitByCreature: the attack, from 1. Message:
  // its number. PathArrive: the node, from 1. PathDepart: the node that comes next.
  // Sound: its place, from 1.
  int number = 0;
  int value = 0;     // Counter, History: the new value. PathArrive, PathDepart: how many nodes the path has. Sound: 0 it belongs to the object, 1 to the level, 2 to the game
  int previous = 0;  // Counter, History: the old value
  float health = 0;  // Damaged: after the damage

  // Name, Countdown, TestPath: the name. ModeChange, ParentModeChange: the new mode. PathArrive, PathDepart: name of the path.
  // History: name of the item, if the game goes by names and not by `number`.
  std::string_view name = {};
  std::string_view previousName = {}; // the old mode
  bool isInitial = false; // History: it has not been set, but the level begins
};

// What the runner asks and tells the game. The functions may be called at any time during a function of the runner.
class LinkHost {
 public:
  virtual ~LinkHost() = default;

  // An event happens now. `other` is that of the cause; 0 for Time, where the original takes the object itself. The runner may get new causes in here, but must not be destroyed.
  virtual void Happen(const LinkEvent& event, std::uint32_t other) = 0;
  // True or false, or nothing if the object that the condition asks does not exist. See TestFloat and TestInteger.
  virtual std::optional<bool> Holds(const LinkCondition& condition, std::uint32_t other) = 0;
  // The last word on a cause whose kind and known parameters fit: for buttons, the time of day, memory cards and so on.
  virtual bool Accepts(const LinkCause&, const LinkTrigger&) { return true; }

  virtual std::string_view Mode() const { return {}; } // what the object does, as in MODES
  virtual int AnimationLoop() const { return 1; }      // which round of the animation it is, from 1
  virtual float Random(float low, float high) = 0;
};

// Whether the other object is one that this cause asks for, by its kinds, its type and its name.
bool OtherFits(const LinkCause& cause, const LinkTrigger& trigger);
bool CollisionFits(const LinkCause& cause, const LinkTrigger& trigger); // also asks for the material

// The links of one object at work.
class LinkRunner {
 public:
  // Both may be null, and must live as long as the runner. The links of the object go before those of its type.
  explicit LinkRunner(const LinkSet* object, const TypeLinks* type) : m_object(object), m_type(type) {}

  // Whether anything can happen by this cause, to save the work for the others.
  bool Has(CauseKind kind) const;
  void Handle(const LinkTrigger& trigger, LinkHost& host);

  // Once per frame: events that wait, the clock of the object, causes that were blocked for a while.
  void Advance(float seconds, LinkHost& host);
  // Once per frame with an animation: it went on from `from` to `to`, in the unit of the file. If `to` is less, it
  // began again.
  void AdvanceAnimation(std::string_view file, float from, float to, LinkHost& host);

  // Forgets all events that wait, for an object that is removed.
  void Clear();
  void Recharge() { m_blocked.clear(); } // causes that must wait before they can happen again need not any more
  std::size_t Waiting() const { return m_waiting.size(); }
  // Whether Advance has nothing to do.
  bool IsIdle() const { return m_waiting.empty() && m_blocked.empty() && !(m_type && m_type->Clock()); }

 private:
  struct WaitingEvent {
    const LinkEvent* event;
    std::uint32_t other;
    int left; // how often it still happens; below 0 without end
    float time;
  };
  struct Blocked {
    const LinkCause* cause;
    float time; // below 0: for ever
  };

  bool IsOverruled(const LinkCause& cause) const;
  bool Fits(const LinkCause& cause, const LinkTrigger& trigger, LinkHost& host) const;
  bool ConditionsHold(const Link& link, std::uint32_t other, LinkHost& host) const;
  bool IsBlocked(const LinkCause& cause) const;
  void Try(const LinkSet& links, const LinkTrigger& trigger, LinkHost& host);
  void TryTimes(const LinkSet& links, float from, float to, LinkHost& host);
  void Start(const Link& link, std::uint32_t other, LinkHost& host);
  void AdvanceWaiting(float seconds, LinkHost& host);

  const LinkSet* m_object;
  const TypeLinks* m_type;
  std::vector<WaitingEvent> m_waiting;
  std::vector<Blocked> m_blocked;
  float m_clock = 0;
  unsigned m_cleared = 0; // how often
  int m_depth = 0; // of causes that events cause
};

} // namespace vexxed
