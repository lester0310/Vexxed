// Reader for the "links" of the game's objects: what they react to, and what happens then.
//
// They are parts of the compiled texts (see compiled_text.hpp):
//   .atr  ACTOR, LINKS: for all objects of this type. ACTOR, LINK_LISTS, LINKS + animation file: with the
//         causes "Time" of this animation. Without a file name: a clock of the object that starts again after ANIM_TIME.
//   .ati  ACTOR: for this one object.
//   LINK  CAUSE + name, with its parameters, and EVENTS: EVENT + name for each, with parameters. The events
//         whose names start with "lc_" are conditions.
// A name with <A><B> stands for two: "Turned <on><off>" is "Turned on" and "Turned off". If a link has several causes,
// the first gets the first event, the second the second, and so on.
// HOTP has a part LINK too, but that is the name of a bone.
// The rules follow link.cpp, link_cause.cpp, link_event.cpp, link_conditional.cpp, predefined_link_causes.cpp,
// predefined_link_conditionals.cpp and link_event_parameters.cpp of Vexx Decompiled. See docs/notes/links.md.
#pragma once

#include "files/vector.hpp"
#include "compiled_text.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vexxed {

// The values are those of the original: links are tried in this order.
enum class CauseKind : std::uint8_t {
  Unknown, Collided, ControllerButton, TimeOfDay, TimeOfDayRange, ModeChange, Name, History, UpdateState,
  DisembarkedBy, EmbarkedBy, Entered, EnteredByPlayerWith, Exited, TimerExpired, AnimationEnded = 16, PathArrive,
  Counter, Controllers, Damaged, PathDepart, Died, Drop, Dropped, Focus, Held, KeySequence, Level, MemoryUnit,
  NotTaken, ParentModeChange, PerformanceEnded, Taken, TookActor, Platform, PlayerUse, Released, WasReset, Setup,
  Sound, Spawned, TestPath, Time, TurnedOn, TurnedOff, VideoStream,
  HitByVexx, HitByCreature, Countdown, Message, KilledByVexx,
};

enum class ConditionKind : std::uint8_t {
  Unknown, Calculator, Channel, Controller, Counter, Ground, History, InstanceValue, Language, Level, Mode, SpecialValue,
  TimeOfDay, SavedCount,
};

enum class EventKind : std::uint8_t {
  Unknown, MachineConnect, Set, Calculate, Camera, ChangeMode, ChangeChannel, ConnectChannel, DisconnectChannel, Controller,
  Counter, Remove, Damage, DisplayMessage, Hide, HotPoint, Fall, Finger, Focus, Fog, ForceImpulse, GotoFrame, Group, Hey,
  History, HistoryCopy, Hold, InstanceValue, Interrupt, KeySequence, Language, Level, Lightning, Material, MemoryUnit,
  MergeRegion, Mesh, MorphExpression, Move, Name, ParticleBounce, ParticlesRelease, Path, PlayAnimation, PlayPerformance,
  PlaySound, Portal, RadialBlur, WaterWarp, PrismBlur, MotionBlur, GaussianBlur, SuckHole, Release, Reset,
  Rumble, RumbleActivate, ScreenFlash, ScreenShake, SoundMode, Shadow, SoundProcess, SoundProperties, SpawnActor,
  SpawnParticle, SpringRegister, StartTimer, StopTimer, Text, TextureChange, Timer, TimeOfDay, TimeWarp, Turn,
  TurnInvisible, TurnOff, TurnOn, TurnOffCollision, TurnOnCollision, TurnVisible, Unhide, VideoStream, Velocity, Widget,
  WidgetText,
  VexxDamage, VexxImpulse, VexxMessage, VexxAirControlLock, SpecialCase, VexxNote, VexxTimer, VexxConstraint,
  VexxFeatures, Countdown, RespawnGame, Hud, XboxDashboard, SpawnOnReload, CheckSavedHearts, Command, VexxLevel,
  Checkpoint, // only of the port: Vexx begins again here after his death
};

// Who gets an event or is asked by a condition. "This" is the object with the link, "other" the one that caused it.
// A finger is another object that an object points to, set by the event "Finger".
enum class LinkTarget : std::uint8_t {
  Object, // the one with the number `id`, or this one if it is 0
  Other, Player, Camera, Deity, FingerOfThis, FingerOfObject, SpawnedByThis, SpawnedByObject, DrivingThis, DrivenByThis,
  DrivingObject, DrivenByObject, LevelFinger1, LevelFinger2, LevelFinger3, LevelFinger4, LevelFinger5, Focus,
  PreviousFocus,
  FingerChain, // the object with this number, its finger, the finger of that, ...
  Named,       // all with the name `targetName`
};

// Parameters that this reader does not know better.
class LinkParameters {
 public:
  struct Value {
    std::string name; // in small letters
    std::string text;
    double number = 0;
  };
  // `name` in small letters. Without the parameter: `other`, or an empty text.
  double Number(std::string_view name, double other = 0) const;
  int Integer(std::string_view name, int other = 0) const;
  std::uint32_t Bits(std::string_view name) const;
  Vector Color(std::string_view name) const; // red, green and blue from 0 to 1; red is in the lowest byte
  const std::string& Text(std::string_view name) const;
  bool Has(std::string_view name) const { return Find(name) != nullptr; }

  std::vector<Value> values;

 private:
  const Value* Find(std::string_view name) const;
};

struct LinkCause {
  enum class Rule : std::uint8_t { All, Any, None }; // how many of the conditions must hold

  CauseKind kind = CauseKind::Unknown;
  Rule rule = Rule::All;
  std::string name;  // as in the file, but one of several
  std::string mode;  // if not empty: only while the object does this
  float recharge = 0; // seconds until it can happen again; below 0 never
  float time = 0;     // for the kind Time
  LinkParameters parameters;
};

struct LinkCondition {
  ConditionKind kind = ConditionKind::Unknown;
  LinkTarget target = LinkTarget::Object;
  std::uint32_t id = 0;
  std::string name;
  LinkParameters parameters;
};

struct LinkEvent {
  EventKind kind = EventKind::Unknown;
  LinkTarget target = LinkTarget::Object;
  // Who does it, for the few events where that matters. Up to LevelFinger5; "object" is here the target, and Object is this one.
  LinkTarget source = LinkTarget::Object;
  std::uint32_t id = 0;
  std::string targetName;
  std::string name;  // as in the file, but one of several
  std::string mode;  // if not empty: only while the object does this
  float delay = 0;   // seconds
  float delayRange = 0; // the delay is up to this much longer or shorter, at random
  // Percent; 0 always. Above 0, at most one of these events of a link happens. Below 0, each decides on its own.
  float chance = 0;
  int repeats = 0;   // how often after the first time; below 0 without end
  int loop = 0;      // above 0 only in this round of the animation, below 0 only in the first -loop rounds
  int hotPoint = -1; // number of the place on the target, or below 0
  std::string hotPointName;
  LinkParameters parameters;
};

struct Link {
  LinkCause cause;
  std::vector<LinkCondition> conditions;
  std::vector<LinkEvent> events;
};

// What was left out, for checks.
struct LinkNotes {
  std::map<std::string, std::size_t> unknownCauses, unknownConditions, unknownEvents;
  std::size_t otherConsoleLinks = 0, otherConsoleEvents = 0;
  std::size_t withoutEvents = 0; // links without any event
  std::size_t unpaired = 0;      // causes or events without a partner
};

// The links of one object or type, sorted by the kinds of their causes; else in the order of the file.
class LinkSet {
 public:
  LinkSet() = default;
  explicit LinkSet(std::vector<Link> links);

  const std::vector<Link>& All() const { return m_links; }
  bool Empty() const { return m_links.empty(); }
  bool Has(CauseKind kind) const { return (m_kinds >> static_cast<unsigned>(kind) & 1) != 0; }
  // The first and the end of the links with this cause
  std::pair<std::size_t, std::size_t> Range(CauseKind kind) const;

 private:
  std::vector<Link> m_links;
  std::uint64_t m_kinds = 0;
};

struct TypeLinks {
  struct Timed {
    std::string animation; // name of the file; empty: the clock of the object
    float duration = 0;    // of that clock
    LinkSet links;
  };
  LinkSet links;
  std::vector<Timed> timed;

  // The links of an animation, or null. Large and small letters are the same, also / and \.
  const LinkSet* FindAnimation(std::string_view file) const;
  const Timed* Clock() const;
};

// Reads the LINK parts directly in `part`: an ACTOR of an .ati file, or a group LINKS. Only what the GameCube uses is kept;
// what is not known is kept with the kind Unknown.
LinkSet ReadLinks(const TextPart& part, LinkNotes* notes = nullptr);
// Reads all links of a type: `file` are the parts of an .atr file.
TypeLinks ReadTypeLinks(const std::vector<TextPart>& file, LinkNotes* notes = nullptr);

// Names are the same in large and small letters; in names of files, / and \ are the same too.
bool SameName(std::string_view a, std::string_view b);
bool SameFileName(std::string_view a, std::string_view b);

CauseKind FindCause(std::string_view name);
ConditionKind FindCondition(std::string_view name);
EventKind FindEvent(std::string_view name);
std::string_view NameOf(EventKind kind); // as the files of the game write it
// What does not change an object, but the camera, the picture, the display or Vexx
bool IsForScene(EventKind kind);

// The comparisons of the conditions.
bool TestFloat(int test, float value, float low, float high);
bool TestInteger(int test, int value, int low, int high);

} // namespace vexxed
