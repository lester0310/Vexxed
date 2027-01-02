#include "level_links.hpp"

#include "collision/solid_world.hpp"
#include "collision/water.hpp"
#include "creatures/creature.hpp"
#include "files/tree_archive.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

using namespace vector_math;
using namespace output_channel;

constexpr float kPi = 3.14159265f;
constexpr std::uint32_t kRendered = 64, kCollision = 128, kNeverUpdates = 16384, kCarriable = 0x100000; // settings, as in A_SON and A_SOFF
constexpr std::uint32_t kCarries = 256;                   // of TYPE: others can stand on it and move with it
constexpr int kDayMinutes = 24 * 60;
constexpr int kInHealth = 60; // one of the channels of ReadChannel
constexpr int kChooseOwn = 13; // FNC of the event "Hist": the value becomes the own one of the target

Vector ColumnOf(const Matrix& m, std::size_t i) { return Direction({m[0][i], m[1][i], m[2][i]}, {}); }

// How far a movement is after a part of its time, as a part of the whole way: CChannelChangeBehaviour::Update
float Curve(int curve, float time, float duration, float bounce) {
  const float part = time / duration;
  switch (curve) {
    case 1:
      return (1 - std::cos(part * kPi)) / 2;
    case 2:
      return part * part;
    case 3:
      return 1 - (part - 1) * (part - 1);
    case 4: { // arrives after a tenth of the time, then swings around the end
      const float fall = duration * 0.1f;
      if (time <= fall)
        return time <= 0 ? 0 : 1 - std::cos(time * (kPi / 2) / fall);
      const float rest = duration - fall, speed = 5 * kPi / rest;
      return 1 + std::sin(speed * (time - fall)) / speed * (bounce <= 0 ? 5 : bounce * 5) * (duration - time) / rest;
    }
    default:
      return part;
  }
}

// Minutes since midnight: 21, or T21:30
int ReadTime(const LinkParameters& parameters, std::string_view name) {
  const std::string& text = parameters.Text(name);
  if (text.size() < 2 || (text[0] != 'T' && text[0] != 't'))
    return static_cast<int>(parameters.Number(name) * 60);
  int hours = 0, minutes = 0;
  const char* const end = text.data() + text.size();
  const auto [next, error] = std::from_chars(text.data() + 1, end, hours);
  if (error == std::errc() && next < end)
    std::from_chars(next + 1, end, minutes);
  return hours * 60 + minutes;
}

bool IsBetween(int now, int first, int second) { // also over midnight
  return first <= second ? now >= first && now <= second : now >= first || now <= second;
}

// CTimeOfDayLinkConditional
bool TestDay(const LinkParameters& parameters, int now) {
  const int first = ReadTime(parameters, "t1"), second = ReadTime(parameters, "t2");
  switch (parameters.Integer("c")) {
    case 0:
      return IsBetween(now, first, second);
    case 1:
      return !IsBetween(now, first, second);
    case 2:
      return now < first;
    case 3:
      return now < first || IsBetween(now, first, second);
    case 4:
      return now > second;
    case 5:
      return now > second || IsBetween(now, first, second);
    default:
      return false;
  }
}

// CTimeOfDayRangeLinkCause for ranges of every day or every hour; those of one certain day are not supported. "C": without it 4, the time comes into the range; 0 stands for 20.
bool DayRangeFits(const LinkParameters& parameters, int before, int now) {
  const bool everyHour = parameters.Integer("h") < 0;
  if (parameters.Integer("d") >= 0)
    return false;
  const int round = everyHour ? 60 : kDayMinutes;
  const int start = parameters.Integer("m") + (everyHour ? 0 : 60 * parameters.Integer("h"));
  const int end = (start + parameters.Integer("mc") + (everyHour ? 0 : 60 * parameters.Integer("hc"))) % round;
  const auto isInside = [&](int minute) {
    minute %= round;
    return end < start ? minute < end || minute >= start : minute >= start && minute < end;
  };
  const bool is = isInside(now), was = before >= 0 && isInside(before);
  const std::uint32_t change = before < 0 ? (is ? 65 : 130) : is == was ? 0 : is ? 5 : 10;
  return ((!parameters.Has("c") ? 4 : parameters.Bits("c") == 0 ? 20 : parameters.Bits("c")) & change) != 0;
}

// What a character does at first; the same rule as for the animation that Level gives to it. INFERRED for the links.
std::string_view FirstMode(const LinkedLevel::Type& type) {
  const LinkedLevel::Mode* best = nullptr;
  int bestRank = 0;
  for (const auto& mode : type.modes) {
    const int rank = mode.animation.empty() ? 0 : SameName(mode.name, "idle") ? 3 : SameName(mode.name, "patrol") ? 2 : 1;
    if (rank > bestRank) {
      best = &mode;
      bestRank = rank;
    }
  }
  return best && type.isCharacter ? std::string_view(best->name) : std::string_view();
}

// A Shadow Minion always has one, for its weapon: CShadowMinion::Begin.
std::size_t CountersOf(const LinkedLevel::Object& object) {
  const int count = object.counters.value_or(object.type->counters);
  return static_cast<std::size_t>(SameName(object.type->code, "Creature: ShadowMinion") ? std::max(count, 1) : count);
}

template <class Use> void ForEachEvent(const LinkedLevel& level, const Use& use) {
  for (std::size_t self = 0; self < level.objects.size(); ++self) {
    const auto look = [&](const LinkSet& links) {
      for (const Link& link : links.All())
        for (const LinkEvent& event : link.events)
          use(self, event);
    };
    look(level.objects[self].links);
    look(level.objects[self].type->links.links);
    for (const auto& timed : level.objects[self].type->links.timed)
      look(timed.links);
  }
}

template <class Fits> std::vector<bool> FindEventTargets(const LinkedLevel& level, const Fits& fits) {
  std::vector<bool> found(level.objects.size());
  ForEachEvent(level, [&](std::size_t self, const LinkEvent& event) {
    if (!fits(event))
      return;
    for (const std::size_t target : level.FindTargets(event.target, event.id, event.targetName, self))
      if (target < found.size())
        found[target] = true;
  });
  return found;
}

} // namespace

// What a runner of one object asks and tells. It exists only while the runner works.
class LevelLinks::Host : public LinkHost {
public:
  Host(LevelLinks& links, std::size_t self) : m_links(links), m_self(self) {}

  void Happen(const LinkEvent& event, std::uint32_t other) override { m_links.Happen(m_self, event, other); }
  std::optional<bool> Holds(const LinkCondition& condition, std::uint32_t other) override {
    return m_links.Holds(m_self, condition, other);
  }
  bool Accepts(const LinkCause& cause, const LinkTrigger& trigger) override { return m_links.Accepts(m_self, cause, trigger); }
  std::string_view Mode() const override { return m_links.m_objects[m_self].state.mode; }
  int AnimationLoop() const override { return m_links.m_objects[m_self].loop; }
  float Random(float low, float high) override { return m_links.Random(low, high); }

private:
  LevelLinks& m_links;
  std::size_t m_self;
};

LevelLinks::LevelLinks(const LinkedLevel& level, std::uint32_t seed, SavedValues saved) : m_level(level), m_history(std::move(saved)), m_random(seed) {
  m_objects.reserve(level.objects.size());
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const LinkedLevel::Object& from = level.objects[i];
    const LinkedLevel::Type& type = *from.type;
    Object& object = m_objects.emplace_back(LinkRunner(&from.links, &type.links));
    State& state = object.state;
    state.place = from.place;
    state.position = from.position;
    state.degrees = from.degrees;
    state.spin = from.spin;
    object.faces = from.facing.IsOn();
    state.scale = type.widget ? Vector{1, 1, 1} : from.scale; // CWidget::Begin: that of a widget is its size on the screen
    state.opacity = from.opacity;
    state.hiddenFor = from.hiddenFor; state.heldFor = from.heldFor;
    state.isRendered = from.isRendered;
    state.renderFlags = from.renderFlags.value_or(type.renderFlags);
    state.health = from.health.value_or(type.health); state.maxHealth = from.maxHealth.value_or(type.maxHealth); state.minDamage = from.minDamage.value_or(type.minDamage);
    // Vexx switches his collisions on when he begins, whatever his level says (CActor::SetCollision). Links can switch them off later.
    state.isSolid = from.isSolid || SameName(type.code, "Player");
    state.isUpdated = from.isUpdated;
    state.showsEffects = from.showsEffects || from.hiddenFor != 0; // hidden ones show theirs together with the object
    state.mode = FirstMode(type);
    state.isOn = from.isOn && !type.camera && from.sensor.kind == SensorSettings::Kind::None; // cameras and sensors always wait until a link turns them on
    if (from.sensor.kind != SensorSettings::Kind::None)
      m_sensors.push_back({i, &from.sensor});
    if (from.light)
      m_lights.emplace_back(i, *from.light);
    object.counters.assign(CountersOf(from), 0);
    object.own = from.own;
    m_deity = SameName(type.code, "Deity") ? i : m_deity; // CDeity::HandleBeingAddedToLevel: the last one counts
    if (from.isSpare) {
      state.isRemoved = true;
      object.gravity = type.creature || SameName(type.code, LinkedLevel::kRing) ? 0 : from.Gravity(); // creatures and rings fall on their own
      m_spares.push_back(i);
    }
    if (type.isBall) {
      object.gravity = from.Gravity();
      m_balls.push_back({i});
    }
    if (!from.isSpare && !type.isBall && type.FallsFromTheStart()) // CActor::UpdateBasicPhysics
      object.gravity = from.Gravity();
    if (from.platform.DoesSomething())
      m_platforms.push_back({i, &from.platform, Sinker(from.platform)});
    if (from.tilt.Turns())
      m_tilting.push_back({i, Tilter(from.tilt)});
    if (from.rope)
      m_ropes.push_back({i, RopeBridge(*from.rope)});
    // Some are only for the eye, such as the shards that fly out of a heart in the first level: their own TYPE is not that of a pickup.
    if (!type.balls.empty() && ((type.kinds & LinkedLevel::kPickup) == 0 || (from.kinds.value_or(type.kinds) & LinkedLevel::kPickup) != 0))
      m_pickups.push_back(i);
    if (!type.touchBalls.empty() && FeelsTouch(from) && (type.model.empty() || from.isSpare))
      m_touchBalls.push_back(i);
    if (from.id != 0)
      m_byId[from.id] = i; // the last one wins, as in LinkedLevel::FindById

    const auto has = [&](CauseKind kind) { return object.runner.Has(kind); };
    if (has(CauseKind::Sound))
      m_soundObjects.push_back(i);
    if (has(CauseKind::TimeOfDayRange) || has(CauseKind::TimeOfDay))
      m_dayObjects.push_back(i);
    if (has(CauseKind::History))
      m_historyObjects.push_back(i);
    if (has(CauseKind::ControllerButton))
      m_buttonObjects.push_back(i);
    if (from.isUsable)
      m_usables.push_back(i);
    constexpr std::uint32_t kCanBeCarried = 1;
    if ((from.flags.value_or(type.flags) & kCanBeCarried) != 0)
      m_carriables.push_back(i);
    object.lock = from.lock;
    const auto shape = type.code == "BoxRegion" || type.code == "SplitRegion" ? Region::Shape::Box :
                       type.code == "SphereRegion" ? Region::Shape::Sphere :
                       type.code == "ComplexRegion" ? Region::Shape::Mesh : Region::Shape::Cylinder;
    if (shape != Region::Shape::Cylinder || type.code == "CylinderRegion")
      m_regions.push_back({i, shape, Invert(from.place).value_or(Matrix{}), has(CauseKind::Entered) || has(CauseKind::Exited) || from.harm.HurtsVexx(), false, false, {}, {}});
    const bool isRegion = !m_regions.empty() && m_regions.back().object == i;
    if ((from.harm.HurtsVexx() && !(from.isSpare && !type.balls.empty())) || (isRegion && from.harm.HurtsCreatures())) // TakePickups looks after Yabu's fire
      m_harms.push_back({i, &from.harm, isRegion ? m_regions.size() - 1 : kNone});
    if (from.bounce.PushesVexx())
      m_bounces.push_back({i, &from.bounce});
  }
  for (std::size_t r = 0; r < m_regions.size(); ++r) {
    constexpr std::uint32_t kVexx = 1 | 8;
    const LinkedLevel::Object& object = m_level.objects[m_regions[r].object];
    const bool slows = object.region.density <= 0 && object.region.drag > 0; // CRegion::ApplyTo: its drag alone is enough
    if ((!object.region.Pushes() && !slows) || (object.region.appliesTo & kVexx) == 0)
      continue;
    const LevelPath* path = object.region.path.effect != RegionSettings::Effect::None ? m_level.FindPath(object.pathId) : nullptr;
    m_pushers.push_back({r, path ? std::optional(path->WithLengthOne()) : std::nullopt});
  }
  FindVisits();
}

// Which regions wait for which objects. Most links ask for Vexx or the camera; the others name an object, its type or its kinds.
void LevelLinks::FindVisits() {
  constexpr std::uint32_t kVexxOrCamera = 0x1008;
  std::map<std::string, std::set<std::string>> given; // by file: the names that events give to what they make
  ForEachEvent(m_level, [&](std::size_t, const LinkEvent& event) {
    if (event.kind == EventKind::SpawnActor && !event.parameters.Text("name").empty())
      given[LinkedLevel::SpawnedFile(event)].insert(event.parameters.Text("name"));
  });
  for (std::size_t r = 0; r < m_regions.size(); ++r) {
    std::vector<const LinkCause*> causes;
    for (const Link& link : m_level.objects[m_regions[r].object].links.All()) {
      const LinkCause& cause = link.cause;
      const std::uint32_t kinds = cause.parameters.Bits("types") & ~kVexxOrCamera;
      if ((cause.kind == CauseKind::Entered || cause.kind == CauseKind::Exited) &&
          (kinds != 0 || !cause.parameters.Text("s").empty() || !cause.parameters.Text("n").empty()))
        causes.push_back(&cause);
    }
    if (causes.empty())
      continue;
    for (std::size_t i = 0; i < m_objects.size(); ++i) {
      if (!m_level.objects[i].entersRegions)
        continue;
      LinkTrigger trigger = TriggerBy(i, CauseKind::Entered); // UpdateVisits leaves out Vexx
      const auto fits = [&] { return std::any_of(causes.begin(), causes.end(), [&](const LinkCause* cause) { return OtherFits(*cause, trigger); }); };
      const auto names = m_level.objects[i].isSpare ? given.find(m_level.objects[i].type->file) : given.end();
      if (fits() || (names != given.end() && std::any_of(names->second.begin(), names->second.end(), [&](const std::string& name) {
                       trigger.objectName = name;
                       return fits();
                     })))
        m_visits.push_back({r, i});
    }
  }
}

std::vector<bool> LevelLinks::FindShownLater(const LinkedLevel& level) {
  auto found = FindEventTargets(level, [](const LinkEvent& event) {
    return event.kind == EventKind::Unhide || event.kind == EventKind::TurnVisible || event.kind == EventKind::TurnOnCollision ||
           event.kind == EventKind::Reset || (event.kind == EventKind::Set && (event.parameters.Bits("on") & (kRendered | kCollision)) != 0) ||
           ((event.kind == EventKind::ChangeChannel || event.kind == EventKind::ConnectChannel) && event.parameters.Integer("tach") + 1 == kOpacity);
  });
  for (std::size_t i = 0; i < found.size(); ++i)
    found[i] = found[i] || level.objects[i].hiddenFor > 0 || SameName(level.objects[i].type->code, "Bosses: NormalYabu2"); // he comes on his own
  return found;
}

std::vector<bool> LevelLinks::FindModeChanges(const LinkedLevel& level) {
  auto found = FindEventTargets(level, [](const LinkEvent& event) { return event.kind == EventKind::ChangeMode; });
  // What an object has made can be the target too, such as the Vexx of the scene in the hub.
  std::set<std::size_t> makers;
  ForEachEvent(level, [&](std::size_t object, const LinkEvent& event) {
    if (event.kind == EventKind::ChangeMode && (event.target == LinkTarget::SpawnedByThis || event.target == LinkTarget::SpawnedByObject))
      makers.insert(object);
  });
  std::set<std::string> files;
  ForEachEvent(level, [&](std::size_t object, const LinkEvent& event) {
    if (event.kind == EventKind::SpawnActor && makers.contains(object))
      files.insert(LinkedLevel::SpawnedFile(event));
  });
  for (std::size_t i = 0; i < found.size(); ++i)
    found[i] = found[i] || (level.objects[i].isSpare && files.contains(level.objects[i].type->file));
  return found;
}

std::set<std::string> LevelLinks::FindTextFiles(const LinkedLevel& level) {
  std::set<std::string> files;
  ForEachEvent(level, [&](std::size_t, const LinkEvent& event) {
    if (event.kind == EventKind::VexxMessage)
      if (const std::string file = SavedName(event.parameters.Text("w_tmf")); !file.empty())
        files.insert(file);
  });
  return files;
}

// CActor::HandleCollisionToActor and CPlayerObject::ShouldBeCarriedBy: only what is made to carry (kind 256, and not the level's kind 2)
// takes him along, and only where his feet stand on it: the touch is in the lowest 0.4 of the ball of his feet.
bool LevelLinks::CarriesVexx(std::uint32_t kinds, float up) {
  constexpr float kFlat = 0.6f;
  return Carries(kinds) && up > kFlat;
}

bool LevelLinks::Carries(std::uint32_t kinds) {
  constexpr std::uint32_t kLevel = 2;
  return (kinds & kCarries) != 0 && (kinds & kLevel) == 0;
}

bool LevelLinks::FeelsTouch(const LinkedLevel::Object& object) {
  if (object.platform.DoesSomething() || object.tilt.Turns() || object.harm.HurtsVexx() || object.bounce.PushesVexx())
    return true;
  for (const LinkSet* links : {&object.links, &object.type->links.links})
    if (links->Has(CauseKind::Collided) || links->Has(CauseKind::EmbarkedBy) || links->Has(CauseKind::DisembarkedBy))
      return true;
  return false;
}

bool LevelLinks::FeelsCreatures(const LinkedLevel::Object& object) {
  constexpr std::uint32_t kCreatures = 32;
  const auto feels = [](const LinkSet& links) {
    return std::any_of(links.All().begin(), links.All().end(), [](const Link& link) {
      return link.cause.kind == CauseKind::Collided && (link.cause.parameters.Bits("types") & kCreatures) != 0;
    });
  };
  return feels(object.links) || feels(object.type->links.links);
}

void LevelLinks::TellTouch(std::size_t object, std::size_t creature, Output& output) {
  Tell(object, TriggerBy(creature, CauseKind::Collided), output);
}

float LevelLinks::Random(float low, float high) {
  const float part = static_cast<float>(m_random() - std::minstd_rand::min()) /
                     static_cast<float>(std::minstd_rand::max() - std::minstd_rand::min());
  return low + (high - low) * part;
}

// -- Causes ----------------------------------------------------------------------------------------------------------------

void LevelLinks::Handle(std::size_t object, const LinkTrigger& trigger) {
  Object& target = m_objects[object];
  if (target.state.isRemoved || !target.runner.Has(trigger.kind))
    return;
  Host host(*this, object);
  target.runner.Handle(trigger, host);
  Work(object);
}

void LevelLinks::Handle(std::size_t object, CauseKind kind) {
  LinkTrigger trigger;
  trigger.kind = kind;
  Handle(object, trigger);
}

void LevelLinks::HandleForAll(const LinkTrigger& trigger) {
  for (std::size_t i = 0; i < m_objects.size(); ++i)
    Handle(i, trigger);
}

LinkTrigger LevelLinks::TriggerBy(std::size_t object, CauseKind kind) const {
  const LinkedLevel::Object& other = m_level.objects[object];
  LinkTrigger trigger;
  trigger.kind = kind;
  trigger.kinds = object == 0 ? 3 : other.kinds.value_or(other.type->kinds); // CActor::Setup gives 3 to the level itself
  trigger.other = OtherOf(object);
  trigger.type = other.type->file;
  trigger.objectName = m_objects[object].givenName.empty() ? other.name : m_objects[object].givenName;
  return trigger;
}

LinkTrigger LevelLinks::TriggerByVexx(CauseKind kind) const {
  constexpr std::uint32_t kVexx = 9; // his kinds, from data\actors\jinx\jinx.atr
  LinkTrigger trigger;
  trigger.kind = kind;
  trigger.kinds = kVexx;
  if (m_vexx.object != kNone) {
    trigger.other = OtherOf(m_vexx.object);
    trigger.type = m_level.objects[m_vexx.object].type->file;
    trigger.objectName = m_level.objects[m_vexx.object].name;
  }
  return trigger;
}

void LevelLinks::Begin() {
  if (m_vexx.object != kNone) {
    m_objects[m_vexx.object].listens = true;
    // The last level begins without him, because a double plays his part in the first scene.
    if (State& state = m_objects[m_vexx.object].state; std::exchange(state.hiddenFor, 0.0f) != 0) {
      state.isRendered = state.showsEffects = false;
      m_isVexxHidden = true;
    }
  }
  for (std::size_t i = 0; i < m_objects.size(); ++i)
    if (const LevelPath* path = m_level.FindPath(m_level.objects[i].pathId); path && m_level.objects[i].region.path.effect == RegionSettings::Effect::None && !SameName(m_level.objects[i].type->code, "CameraPath") && // see CameraShots
                                                                           !m_level.RouteOf(i))
      StartPath(i, *path);
  for (std::size_t i = 0; i < m_objects.size(); ++i)
    if (const LevelPath* path = m_level.FindPath(m_level.objects[i].slide.pathId); path && !SameName(m_level.objects[i].type->code, "CameraPath")) {
      m_objects[i].slidePath = path->ByDistance();
      Work(i);
    }
  const auto tell = [&](const LinkTrigger& trigger) {
    for (std::size_t i = 0; i < m_objects.size(); ++i)
      if (!m_level.objects[i].isSpare) // they hear it when they appear, which may be right now
        Handle(i, trigger);
  };
  LinkTrigger setup;
  setup.kind = CauseKind::Setup;
  tell(setup);
  TellSaved();
  // The original stops objects that are far away, and starts them again. Here they all always move, so they start only once.
  LinkTrigger started;
  started.kind = CauseKind::UpdateState;
  started.bits = 1;
  tell(started);
  BringBack();
  for (std::size_t i = 0; i < m_objects.size(); ++i)
    Work(i); // also those with a clock, and those that are hidden only for some time
}

// CLevel::TriggerAllHistoryEvents: when a level begins, it hears all saved values. Here only those that somebody listens to
void LevelLinks::TellSaved() {
  std::set<SavedValues::key_type> values;
  for (const std::size_t i : m_historyObjects) {
    const LinkedLevel::Object& object = m_level.objects[i];
    for (const LinkSet* links : {&object.links, &object.type->links.links}) {
      const auto [first, end] = links->Range(CauseKind::History);
      for (std::size_t link = first; link < end; ++link) {
        const LinkParameters& cause = links->All()[link].cause.parameters;
        values.insert(ValueOf(i, cause.Text("hstf"), cause.Integer("itm")));
      }
    }
  }
  for (const auto& [file, item] : values) {
    LinkTrigger trigger;
    trigger.kind = CauseKind::History;
    trigger.name = file;
    trigger.number = item;
    trigger.value = trigger.previous = History(file, item);
    trigger.isInitial = true;
    for (const std::size_t object : m_historyObjects)
      if (!m_level.objects[object].isSpare)
        Handle(object, trigger);
  }
}

void LevelLinks::Update(float seconds, const Visitor* vexx, float day, Output& output) {
  const OutputInUse inUse(*this, output);
  m_vexx = vexx ? *vexx : Visitor();
  m_day = day;
  m_isTouchedByVexx = false;
  if (m_updates == 0)
    Begin();
  if (m_updates == 1 || m_updates == 2) {
    // CJinxedLevel::Update: the player is there, and a moment later the camera. Also for a camera without Vexx, because this
    // starts many effects, such as fire.
    LinkTrigger entered;
    entered.kind = CauseKind::Level;
    entered.bits = m_updates == 1 ? 512 : 1024;
    HandleForAll(entered);
  }
  if (m_updates == 1 && std::exchange(m_comesOutOfRift, false)) { // TriggerCausesDueToActorCrossing: Vexx, the camera, and both
    LinkTrigger crossed;
    crossed.kind = CauseKind::Level;
    crossed.bits = 1 | 2 | 4;
    HandleForAll(crossed);
  }
  m_updates = std::min(m_updates + 1, 3);
  UpdateDay();
  UpdateButtons();
  if (vexx) {
    if (m_vexx.object != kNone && m_order.IsEmpty())
      ReadVexx();
    FollowCamera();
    AddTouchedBalls();
    UpdateSensors();
    UpdateRegions();
    UpdateVisits();
    UpdateTouches();
    UpdateBounces(seconds);
    m_fallSpeed = m_vexx.velocity[1];
    UpdatePlatforms(seconds);
    UpdateTilting(seconds);
    UpdateRopes(seconds);
    UpdateHarms(seconds);
    TakePickups();
    PushBalls();
  }
  // Those that are added meanwhile stand at the end, and begin with the next frame.
  for (std::size_t i = 0, count = m_active.size(); i < count; ++i)
    UpdateObject(m_active[i], seconds);
  for (std::size_t i = 0; i < m_objects.size(); ++i)
    if (std::exchange(m_objects[i].fixed.isNew, false)) // CActor::DriveMachineParts
      SetPlace(i);
  UpdateRods();
  std::erase_if(m_active, [&](std::size_t i) {
    m_objects[i].isWorking = !IsIdle(m_objects[i]);
    return !m_objects[i].isWorking;
  });
  if (vexx && m_vexx.object != kNone) {
    m_order.isHeld = m_objects[m_vexx.object].state.heldFor != 0;
    m_order.passes = !m_objects[m_vexx.object].state.isSolid, m_order.floats = !m_vexxFalls;
    if (const Object& self = m_objects[m_vexx.object]; self.fixed.to != kNone) {
      if (!m_objects[self.fixed.to].state.isRemoved) {
        FollowOther(m_vexx.object);
        m_order.position = self.state.position;
        m_order.degrees = self.state.degrees[1];
        m_order.isSeated = true;
      } else {
        Detach(m_vexx.object);
      }
    }
    if (!m_order.IsEmpty())
      m_output->OrderVexx(m_order);
    m_order = {};
  }
}

void LevelLinks::SetOpacity(std::size_t object, float opacity, Output& output) {
  if (std::exchange(m_objects[object].state.opacity, opacity) != opacity)
    output.ShowChange(object);
}

void LevelLinks::MoveCreature(std::size_t object, const Vector& position, const Vector& degrees, float height, bool isHiding, Output& output) {
  const OutputInUse inUse(*this, output);
  State& state = m_objects[object].state;
  state.position = position;
  state.degrees = degrees;
  // It becomes wider as it becomes lower. Links can change its size, too.
  const float before = std::exchange(m_objects[object].squashed, height);
  const float wider = (2 - height) / (2 - before);
  state.scale[0] *= wider;
  state.scale[1] *= height / before;
  state.scale[2] *= wider;
  if (std::exchange(state.isHiding, isHiding) != isHiding)
    output.ShowChange(object);
  SetPlace(object);
}

void LevelLinks::Conceal(std::size_t object, bool isHidden, Output& output) {
  const OutputInUse inUse(*this, output);
  State next = m_objects[object].state;
  next.hiddenFor = isHidden ? -1.0f : 0.0f;
  ChangeState(object, next);
}

void LevelLinks::Renew(std::size_t object, Output& output) {
  const OutputInUse inUse(*this, output);
  Object& one = m_objects[object];
  const LinkedLevel::Object& from = m_level.objects[object];
  one.runner = LinkRunner(&from.links, &from.type->links);
  one.changes.clear();
  one.motions.clear();
  one.timer = 0;
  one.loop = 1;
  one.squashed = 1;
  one.counters.assign(CountersOf(from), 0);
  one.state.position = from.position;
  one.state.degrees = from.degrees;
  one.state.scale = from.scale;
  one.state.opacity = from.opacity;
  one.state.mode = FirstMode(*from.type);
  one.state.isRemoved = one.state.isHiding = false;
  one.state.isRendered = from.isRendered;
  one.state.isSolid = from.isSolid;
  SetPlace(object);
  m_output->ShowChange(object);
  Handle(object, CauseKind::Setup);
  Work(object);
}

int LevelLinks::Counter(std::size_t object, int number) const {
  const auto& counters = m_objects[object].counters;
  const auto index = static_cast<std::size_t>(number - 1);
  return number > 0 && index < counters.size() ? counters[index] : 0;
}

void LevelLinks::SetCreatureMode(std::size_t object, std::string_view mode, Output& output) {
  const auto& modes = m_level.objects[object].type->modes;
  const auto found = std::find_if(modes.begin(), modes.end(), [&](const auto& one) { return SameName(one.name, mode); });
  if (found == modes.end())
    return;
  const OutputInUse inUse(*this, output);
  LinkTrigger trigger;
  trigger.kind = CauseKind::ModeChange;
  trigger.previousName = std::exchange(m_objects[object].state.mode, found->name);
  trigger.name = found->name;
  m_objects[object].loop = 1;
  m_output->SetMode(object, *found);
  Handle(object, trigger);
}

// TriggerCausesDueToActorCrossing, HandleChangeInTopMostGameLevel
void LevelLinks::Leave(std::uint32_t bits, Output& output) {
  LinkTrigger left;
  left.kind = CauseKind::Level;
  left.bits = bits;
  TellAll(left, output);
}

void LevelLinks::Tell(std::size_t object, const LinkTrigger& trigger, Output& output) {
  const OutputInUse inUse(*this, output);
  Handle(object, trigger);
}

void LevelLinks::RemoveCreature(std::size_t object, Output& output) {
  const OutputInUse inUse(*this, output);
  if (!m_objects[object].state.isRemoved)
    Remove(object);
}

void LevelLinks::Animate(std::size_t object, std::string_view file, float from, float to, Output& output) {
  Object& one = m_objects[object];
  if (!one.state.IsActive())
    return;
  const OutputInUse inUse(*this, output);
  one.loop += to < from ? 1 : 0;
  Host host(*this, object);
  one.runner.AdvanceAnimation(file, from, to, host);
  Work(object);
}

// CSounds::Update: a sound came to its end. What belongs to the level or the game, all hear.
void LevelLinks::EndSound(std::size_t object, int slot, int whose, Output& output) {
  const OutputInUse inUse(*this, output);
  LinkTrigger trigger;
  trigger.kind = CauseKind::Sound;
  trigger.number = slot;
  trigger.value = whose;
  if (whose == 0)
    return Handle(object, trigger);
  for (const std::size_t one : m_soundObjects)
    Handle(one, trigger);
}

void LevelLinks::SetRegionMesh(std::size_t object, std::shared_ptr<const CollisionMesh> mesh) {
  for (Region& region : m_regions)
    if (region.object == object && region.shape == Region::Shape::Mesh)
      region.mesh = mesh;
}

// CRegion::ContainsPoint. The shapes are 1 wide in their own space.
bool LevelLinks::Contains(const Region& region, const Vector& point, int depth) const {
  constexpr int kDeepest = 8;
  const State& state = m_objects[region.object].state;
  if (!state.isOn || !state.IsActive() || depth > kDeepest)
    return false;
  const auto contains = [&](std::size_t other) { return Contains(m_regions[other], point, depth + 1); };
  if (std::any_of(region.removed.begin(), region.removed.end(), contains))
    return false;
  if (std::any_of(region.added.begin(), region.added.end(), contains))
    return true;
  const Vector local = Transform(region.inverse, point);
  const auto isWithin = [&](std::size_t i) { return std::fabs(local[i]) <= 0.5f; };
  switch (region.shape) {
    case Region::Shape::Box:
      return isWithin(0) && isWithin(1) && isWithin(2);
    case Region::Shape::Sphere:
      return Dot(local, local) <= 0.25f;
    case Region::Shape::Cylinder:
      return isWithin(1) && local[0] * local[0] + local[2] * local[2] <= 0.25f;
    case Region::Shape::Mesh:
      return region.mesh && IsInMesh(*region.mesh, local);
  }
  return false;
}

RegionPush LevelLinks::PushAt(const Vector& point) const {
  RegionPush push;
  for (const Pusher& pusher : m_pushers)
    if (const Region& region = m_regions[pusher.region]; !region.isPart && Contains(region, point, 0))
      AddPush(push, m_level.objects[region.object].region, m_objects[region.object].state.place, pusher.path ? &*pusher.path : nullptr, point);
  return push;
}

// CheckRegions: those that he left come first. A region that is hidden or removed says nothing any more.
void LevelLinks::UpdateRegions() {
  if (m_vexx.eye) {
    LinkTrigger trigger;
    trigger.kinds = 0x1000; // CCamera
    for (std::size_t i = 0; i < m_regions.size(); ++i) {
      Region& region = m_regions[i];
      if (!region.isWatched || Contains(region, *m_vexx.eye, 0) == region.hasCamera)
        continue;
      region.hasCamera = !region.hasCamera;
      trigger.kind = region.hasCamera ? CauseKind::Entered : CauseKind::Exited;
      if (region.hasCamera || m_objects[region.object].state.IsActive())
        Handle(region.object, trigger);
    }
  }
  if (m_vexx.passes)
    return;
  std::vector<std::size_t> entered;
  for (std::size_t i = 0; i < m_regions.size(); ++i) {
    Region& region = m_regions[i];
    if (!region.isWatched || Contains(region, m_vexx.middle, 0) == region.isInside)
      continue;
    region.isInside = !region.isInside;
    if (region.isInside)
      entered.push_back(region.object);
    else if (m_objects[region.object].state.IsActive())
      Handle(region.object, TriggerByVexx(CauseKind::Exited));
  }
  for (const std::size_t object : entered) {
    Handle(object, TriggerByVexx(CauseKind::Entered));
  }
}

// CActor::CheckRegions for all others: it tests the place of the object itself, not its middle.
void LevelLinks::UpdateVisits() {
  for (std::size_t i = 0; i < m_visits.size(); ++i) {
    Visit& visit = m_visits[i];
    if (visit.object == m_vexx.object || !m_objects[visit.object].state.IsActive())
      continue;
    const Region& region = m_regions[visit.region];
    if (Contains(region, m_objects[visit.object].state.position, 0) == visit.isInside)
      continue;
    visit.isInside = !visit.isInside;
    if (visit.isInside || m_objects[region.object].state.IsActive())
      Handle(region.object, TriggerBy(visit.object, visit.isInside ? CauseKind::Entered : CauseKind::Exited));
  }
}

// HandleCollisionToActor and HandleCarrierChange
void LevelLinks::UpdateSensors() {
  if (m_vexx.object == kNone)
    return;
  for (Sensor& sensor : m_sensors) {
    const State& state = m_objects[sensor.object].state;
    if (!state.isOn || !state.IsActive() || !state.isUpdated)
      continue;
    if (sensor.settings->kind == SensorSettings::Kind::Near) {
      sensor.value = MeasureNearness(*sensor.settings, state.position, state.scale[0], m_vexx.middle);
      continue;
    }
    sensor.value = MeasureAlong(state.place, m_vexx.middle);
    if (sensor.listener != kNone)
      m_objects[sensor.listener].state.told = sensor.value;
  }
}

LevelLinks::Sensor* LevelLinks::SensorOf(std::size_t object) {
  const auto found = std::find_if(m_sensors.begin(), m_sensors.end(), [&](const Sensor& sensor) { return sensor.object == object; });
  return found == m_sensors.end() ? nullptr : &*found;
}

void LevelLinks::UpdateTouches() {
  // Links can switch off his own touches, like those of the cannon, on which he sits.
  const bool isTouching = m_vexx.object == kNone || m_objects[m_vexx.object].state.isSolid;
  for (const Touch& touch : m_vexx.touches) {
    if (!isTouching || !m_objects[touch.object].state.IsSolid())
      continue;
    LinkTrigger trigger = TriggerByVexx(CauseKind::Collided);
    trigger.bits = touch.types;
    Handle(touch.object, trigger);
  }
  const auto carries = [&](std::size_t object) {
    return object != kNone && (m_level.objects[object].kinds.value_or(m_level.objects[object].type->kinds) & kCarries) != 0 && m_objects[object].state.IsActive();
  };
  if (m_vexx.ground == m_ground)
    return;
  const std::size_t before = std::exchange(m_ground, m_vexx.ground);
  if (before != kNone)
    LeavePlatform(before);
  if (m_ground != kNone)
    EnterPlatform(m_ground);
  if (Tilting* one = TiltingOf(m_ground))
    LandOnTilting(*one);
  if (carries(before))
    Handle(before, TriggerByVexx(CauseKind::DisembarkedBy));
  if (carries(m_ground))
    Handle(m_ground, TriggerByVexx(CauseKind::EmbarkedBy));
}

// Hold__6CActorFf and Release__6CActorFv. The time may be over already when 0 comes.
void LevelLinks::Hold(std::size_t object, float seconds) {
  const float before = std::exchange(m_objects[object].state.heldFor, seconds);
  if (seconds == 0 && before != 0)
    Handle(object, CauseKind::Released);
  else if (seconds != 0 && before == 0)
    Handle(object, CauseKind::Held);
  Work(object);
}

void LevelLinks::Work(std::size_t object) {
  Object& one = m_objects[object];
  if (one.isWorking || IsIdle(one))
    return;
  one.isWorking = true;
  m_active.push_back(object);
}

bool LevelLinks::IsIdle(const Object& object) const {
  const State& state = object.state;
  if (state.isRemoved || state.hiddenFor < 0) // hidden objects wait until somebody shows them
    return true;
  const bool isHeld = state.heldFor < 0;
  return state.hiddenFor == 0 && state.heldFor <= 0 && object.timer <= 0 && object.changes.empty() && object.runner.IsIdle() &&
         object.drives.empty() && (isHeld || object.motions.empty()) &&
         !object.faces && state.speed == Vector{} && object.gravity == 0 && !object.slidePath && (!state.isOn || isHeld || state.spin == Vector{}) && (isHeld || !object.follower.IsMoving());
}

void LevelLinks::UpdateObject(std::size_t object, float seconds) {
  Object& one = m_objects[object];
  if (one.state.hiddenFor > 0) {
    State next = one.state;
    next.hiddenFor = std::max(next.hiddenFor - seconds, 0.0f);
    ChangeState(object, next);
  }
  if (!one.state.IsActive() || !one.state.isUpdated)
    return;
  if (one.state.heldFor > 0 && (one.state.heldFor -= seconds) <= 0)
    Hold(object, 0);
  // CWindShip::Update: the airship of the sixth world flies faster while Vexx, who sits at its cannon, holds this button.
  constexpr float kFaster = 3;
  if (one.listens && (m_buttons.held & kFasterButton) != 0 && SameName(m_level.objects[object].type->code, "WindShip"))
    seconds *= kFaster;
  const Vector before = one.state.position;
  AdvancePath(object, seconds);
  if (!one.state.IsActive()) // because of what happens at a point of the path
    return;
  if (one.state.isOn && one.state.heldFor == 0 && one.state.spin != Vector{}) {
    Spin(object, one.state.spin * seconds);
    SetPlace(object);
  }
  if (one.slidePath) {
    if (one.state.isOn && one.state.heldFor == 0 && seconds > 0)
      m_level.objects[object].slide.isWire ? SlideOnWire(object, seconds) : SlideAlongPath(object, seconds);
  } else if ((one.state.speed != Vector{} || one.gravity != 0) && one.state.heldFor == 0)
    Fly(object, seconds);
  if (!one.state.IsActive())
    return;
  // Setting a channel causes nothing, so the list stays as it is.
  const Vector unchanged = one.state.position;
  std::erase_if(one.changes, [&](Change& change) { return !AdvanceChange(object, change, seconds); });
  // SetMovementTowards: what a link moves this way does not go through walls, such as fish.
  if (m_level.objects[object].type->hitRadius > 0 && one.state.position != unchanged && !HitOnTheWay(object, unchanged))
    return;
  if (one.state.heldFor == 0) {
    // There is one of each at most. What it hits can remove the object or begin another motion, so the list may change meanwhile.
    for (const bool isTurn : {false, true}) {
      const auto found = std::find_if(one.motions.begin(), one.motions.end(), [&](const Motion& motion) { return motion.isTurn == isTurn; });
      if (found != one.motions.end() && !AdvanceMotion(object, *found, seconds))
        std::erase_if(one.motions, [&](const Motion& motion) { return motion.isTurn == isTurn && motion.time > 0; }); // not one that has just begun
    }
  }
  if (one.faces && one.state.isOn && one.state.heldFor == 0)
    Face(object, one.state.position - before, seconds);
  if (m_level.objects[object].type->creature && !one.drives.empty() && seconds > 0) {
    // Creatures take 60 steps a second, and the picture can be faster: then it stands still in some frames.
    constexpr float kSettles = 0.1f; // seconds
    const float now = Length(one.state.position - one.walked.value_or(one.state.position)) / seconds;
    one.walkSpeed += (now - one.walkSpeed) * std::min(seconds / kSettles, 1.0f);
    one.walked = one.state.position;
  }
  AdvanceDrives(object, seconds);
  Host host(*this, object);
  m_advancing = object;
  one.runner.Advance(seconds, host);
  m_advancing = kNone;
  if (one.state.isRemoved)
    one.runner.Clear();
  if (one.timer > 0 && !one.state.isRemoved && (one.timer -= seconds) <= 0) {
    one.timer = 0;
    Handle(object, CauseKind::TimerExpired);
  }
}

// CLinkEventToDamage::Apply. Without a radius it hurts everything of the given kinds in the whole level, wherever it is.
void LevelLinks::Damage(std::size_t self, const LinkEvent& event, std::uint32_t other) {
  enum { kAllButSource = 0, kOnlySource = 1, kAll = 2, kWhatIsHit = 3, kHitAndAll = 5, kSource = 6, kTarget = 7 }; // `Who`
  constexpr std::uint32_t kVexx = 8;
  const LinkParameters& values = event.parameters;
  const auto amount = static_cast<float>(values.Number("damage"));
  const auto kind = static_cast<HarmKind>(std::clamp(values.Integer("kind"), 0, static_cast<int>(HarmKind::Shock)));
  const auto hurt = [&](std::size_t object) {
    if (object == m_vexx.object)
      m_output->HurtVexx(self, amount, kind);
    else if (m_level.objects[object].type->creature && !m_objects[object].state.isRemoved)
      m_output->HurtCreature(object, amount);
  };
  const int who = values.Integer("who");
  if (who == kTarget || event.target == LinkTarget::Player) {
    for (const std::size_t target : event.target == LinkTarget::Player ? std::vector{m_vexx.object} : m_level.FindTargets(event.target, event.id, event.targetName, self))
      hurt(target);
    return;
  }
  const std::size_t touching = who >= kWhatIsHit && who <= kHitAndAll && other != 0 ? other - 1 : kNone;
  if (touching != kNone)
    hurt(touching);
  if (who != kAllButSource && who != kAll) // 4 and 5 hurt all others, too, but only blades have them, with a radius of 0.2 m
    return;
  const std::uint32_t kinds = values.Bits("types");
  const auto radius = static_cast<float>(values.Number("radius"));
  for (std::size_t i = 0; i < m_objects.size(); ++i) {
    const bool isVexx = i == m_vexx.object;
    const LinkedLevel::Object& one = m_level.objects[i];
    const std::uint32_t own = isVexx ? kVexx : one.kinds.value_or(one.type->kinds);
    if (kinds != 0 && (own & kinds) == 0)
      continue;
    if (radius > 0 && Length((isVexx ? m_vexx.middle : m_objects[i].state.position) - m_objects[self].state.position) > radius)
      continue;
    hurt(i);
  }
}

float LevelLinks::SpeedOf(std::size_t object) const {
  const Object& one = m_objects[object];
  return object == m_vexx.object ? Length(m_vexx.velocity) : one.walked ? one.walkSpeed : Length(one.state.speed);
}

void LevelLinks::Face(std::size_t object, const Vector& movement, float seconds) {
  Object& one = m_objects[object];
  const FacingSettings& facing = m_level.objects[object].facing;
  const Vector& degrees = one.state.degrees;
  const Vector old = degrees;
  Spin(object, {0, facing.Yaw(movement, degrees[1], seconds), 0});
  Spin(object, {facing.Pitch(movement, degrees[0], seconds), 0, 0});
  Spin(object, {0, 0, facing.Roll(std::remainder(degrees[1] - one.faced.value_or(old[1]), 360.0f), degrees[2], seconds)});
  one.faced = degrees[1];
  if (degrees != old)
    SetPlace(object);
}

// CActor::Turn: something solid, or with the setting RelRot, turns around its own axes. For all others, the angles in the level grow. This is
// the same for what stands upright and turns around Y, and for turns around Z.
void LevelLinks::Spin(std::size_t object, const Vector& turn) {
  State& state = m_objects[object].state;
  const bool isSame = turn[0] == 0 && (turn[1] == 0 || (state.degrees[0] == 0 && state.degrees[2] == 0));
  if (isSame || (!state.isSolid && !m_level.objects[object].spinsOnOwnAxes))
    state.degrees = state.degrees + turn;
  else
    state.degrees = DegreesOf(Multiply(PlaceObject({}, state.degrees, {1, 1, 1}), PlaceObject({}, turn, {1, 1, 1})));
}

bool LevelLinks::Accepts(std::size_t object, const LinkCause& cause, const LinkTrigger& trigger) const {
  if (cause.kind == CauseKind::TimeOfDayRange)
    return DayRangeFits(cause.parameters, trigger.previous, trigger.value);
  if (cause.kind == CauseKind::TimeOfDay) { // below 0: always
    const int hour = cause.parameters.Integer("h"), minute = cause.parameters.Integer("m");
    return cause.parameters.Integer("d") < 0 && (hour < 0 || hour == trigger.value / 60) && (minute < 0 || minute == trigger.value % 60);
  }
  if (cause.kind == CauseKind::History) {
    const auto [file, item] = ValueOf(object, cause.parameters.Text("hstf"), cause.parameters.Integer("itm"));
    return item == trigger.number && file == trigger.name;
  }
  if (cause.kind == CauseKind::ControllerButton || cause.kind == CauseKind::VideoStream)
    return cause.kind == CauseKind::ControllerButton ? FitsButtons(cause.parameters) : FitsVideoStream(cause.parameters, trigger.name);
  return true;
}

// -- Conditions ------------------------------------------------------------------------------------------------------------

int LevelLinks::History(const std::string& file, int item) const {
  const auto found = m_history.find({SavedName(file), item});
  return found == m_history.end() ? 0 : found->second; // as in a new game
}

std::optional<float> LevelLinks::ReadChannel(std::size_t object, int channel) const {
  // CMachinePartFormula::InputChannelType
  constexpr int kInX = 2, kInLocalX = 5, kInAngleX = 8, kInSpinX = 11, kInSpeedX = 22, kInTurningX = 28, kInScale = 14, kInScaleX = 17, kInAnimationSpeed = 18, kInOpacity = 19, kInHasPassenger = 20,
                kInStick = 31, kInFractionOfDay = 36, kInFogThickness = 39, kOutFogThickness = 32,
                kInStrength = 45, kInSpeed = 53, kInLocalSpeedX = 25, kInFractionOfHour = 37, kInFractionOfMinute = 38, kInBlue = 48, kOutStrength = 39,
                kInTuningRed = 57, kInTuning = 71, kOutTuningRed = 49, kInSignedAngleX = 54, kInWorldX = 62;
  const State& state = m_objects[object].state;
  const auto at = [&](int first) { return static_cast<std::size_t>(channel - first); };
  if (channel == 0 || channel == 1)
    return static_cast<float>(channel);
  if (object == m_vexx.object && channel == kInHealth)
    return m_vexx.health;
  if (object == m_vexx.object && channel >= kInSpeedX && channel < kInSpeedX + 3) // leaves fly away from him when he runs through them
    return m_vexx.velocity[at(kInSpeedX)];
  if (object == m_vexx.object && (channel == kInAngleX + 1 || channel == kInSignedAngleX + 1)) // where he looks, from -180 to 180
    return std::atan2(m_vexx.place[0][2], m_vexx.place[2][2]) * 180 / kPi;
  if (object == m_vexx.object && channel >= kInX && channel < kInX + 3)
    return m_vexx.middle[at(kInX)] - m_level.objects[object].position[at(kInX)];
  if (object == m_vexx.object && channel >= kInLocalX && channel < kInLocalX + 3)
    return Dot(m_vexx.middle - m_level.objects[object].position, ColumnOf(m_vexx.place, at(kInLocalX)));
  if (object == m_vexx.object && channel >= kInWorldX && channel < kInWorldX + 3)
    return m_vexx.middle[at(kInWorldX)];
  if (channel >= kInX && channel < kInX + 3)
    return state.position[at(kInX)] - m_level.objects[object].position[at(kInX)];
  if (channel >= kInLocalX && channel < kInLocalX + 3) // how far it has moved along its own axis
    return Dot(state.position - m_level.objects[object].position, ColumnOf(state.place, at(kInLocalX)));
  if (channel >= kInAngleX && channel < kInAngleX + 3)
    return std::remainder(state.degrees[at(kInAngleX)], 360.0f);
  if (channel >= kInSpinX && channel < kInSpinX + 3)
    return state.spin[at(kInSpinX)];
  if (channel >= kInSpeedX && channel < kInSpeedX + 3)
    return state.speed[at(kInSpeedX)];
  if (channel == kInSpeed)
    return SpeedOf(object);
  if (channel >= kInLocalSpeedX && channel < kInLocalSpeedX + 3) {
    const Vector axis = ColumnOf(state.place, at(kInLocalSpeedX));
    return Dot(object == m_vexx.object ? m_vexx.velocity : state.speed, axis) / std::max(Length(axis), 1e-6f);
  }
  if (channel == kInFractionOfHour || channel == kInFractionOfMinute) {
    const float parts = m_day * (channel == kInFractionOfHour ? 24.0f : 24.0f * 60);
    return parts - std::floor(parts);
  }
  if (channel >= kInTurningX && channel < kInTurningX + 3) {
    const Tilting* tilting = TiltingOf(object);
    return tilting ? tilting->tilter.DegreesPerSecond()[at(kInTurningX)] : 0;
  }
  if (channel >= kInScale && channel <= kInScaleX)
    return state.scale[at(kInScale) % 3] / FullSize(object)[at(kInScale) % 3];
  if (channel == kInOpacity)
    return state.opacity;
  if (channel >= kInFogThickness && channel < kInFogThickness + 6)
    return m_fog.Get(channel - kInFogThickness + kOutFogThickness);
  if (channel == kInAnimationSpeed)
    return state.animationSpeed;
  if (channel >= kInStrength && channel <= kInBlue) {
    if (channel == kInStrength)
      for (const Sensor& sensor : m_sensors)
        if (sensor.object == object)
          return sensor.value;
    const LevelLight* light = LightOf(object);
    return light ? light->Get(channel - kInStrength + kOutStrength) : 0;
  }
  if ((channel >= kInTuningRed && channel < kInTuningRed + 3) || (channel >= kInTuning && channel < kInTuning + 6))
    return m_tuning.Get(channel - kInTuningRed + kOutTuningRed); // the same order, and the same distance
  if (channel == kInHasPassenger)
    return m_ground == object ? 1.0f : 0.0f;
  if (channel == kInFractionOfDay)
    return m_day;
  if (channel == kInStick || channel == kInStick + 1)
    return m_objects[object].listens ? m_stick[at(kInStick)] : 0;
  if (channel >= kInSignedAngleX && channel < kInSignedAngleX + 3)
    return std::remainder(state.degrees[at(kInSignedAngleX)], 360.0f);
  if (channel >= kInWorldX && channel < kInWorldX + 3)
    return state.position[at(kInWorldX)];
  return std::nullopt;
}

// CActor::UpdateRegions and CActorGroundLinkConditional
std::uint32_t LevelLinks::Touches(bool isOnGround, const Vector& place, const std::function<bool(const Vector&)>& isWater) {
  constexpr float kFilm = 0.12f; // so deep at most
  if (!isWater || !isWater(place))
    return isOnGround ? 1 : 0;
  return (isOnGround ? 1u : 0u) | 4u | (isWater(place + Vector{0, kFilm, 0}) ? 0u : 8u);
}

bool LevelLinks::TouchFits(const LinkParameters& values, std::uint32_t touches) {
  const std::uint32_t any = values.Bits("an"), all = values.Bits("al");
  return (any == 0 || (touches & any) != 0) && (touches & all) == all && (touches & values.Bits("ne")) == 0;
}

std::optional<bool> LevelLinks::Holds(std::size_t self, const LinkCondition& condition, std::uint32_t other) const {
  if (condition.kind == ConditionKind::Ground && condition.target == LinkTarget::Camera && m_vexx.eye)
    return TouchFits(condition.parameters, Touches(false, *m_vexx.eye, m_isWater) & ~8u); // a camera does not float
  const auto targets = FindTargets(condition.target, condition.id, "", self, other);
  if (targets.empty() || m_objects[targets[0]].state.isRemoved)
    return std::nullopt;
  const std::size_t target = targets[0];
  const Object& object = m_objects[target];
  const LinkParameters& values = condition.parameters;
  const int test = values.Integer("c");
  int first = values.Integer("v1"), second = values.Integer("v2");
  const auto counter = [&](int number) {
    const auto index = static_cast<std::size_t>(number - 1);
    return number > 0 && index < object.counters.size() ? std::optional(object.counters[index]) : std::nullopt;
  };
  switch (condition.kind) {
    case ConditionKind::History: {
      const std::uint32_t uses = values.Bits("f"); // of the numbers of counters
      const auto low = (uses & 1) != 0 ? counter(first) : first, high = (uses & 2) != 0 ? counter(second) : second;
      const auto [file, item] = ValueOf(target, values.Text("h"), values.Integer("n"));
      return low && high && TestInteger(test, History(file, item), *low, *high);
    }
    case ConditionKind::Counter: {
      const auto value = counter(values.Integer("n"));
      return value && TestInteger(test, *value, first, second);
    }
    case ConditionKind::Channel: {
      const auto value = ReadChannel(target, values.Integer("ch"));
      return value && TestFloat(test, *value, static_cast<float>(values.Number("v1")), static_cast<float>(values.Number("v2")));
    }
    case ConditionKind::Mode:
      return SameName(values.Text("m"), target == m_vexx.object ? m_vexx.mode : object.state.mode) == (test == 0);
    case ConditionKind::TimeOfDay:
      return TestDay(values, m_minute < 0 ? static_cast<int>(m_day * kDayMinutes) : m_minute);
    case ConditionKind::InstanceValue:
      return TestInteger(test, InstanceValue(target), first, second);
    case ConditionKind::Language:
      return HoldsForConsole(condition);
    case ConditionKind::Ground: {
      const bool isVexx = target == m_vexx.object; // whether the others stand on something is not known
      return TouchFits(values, Touches(isVexx && m_vexx.isOnGround, isVexx ? m_vexx.middle : object.state.position, m_isWater));
    }
    case ConditionKind::SavedCount: { // CVexxSpecialCaseLinkConditional: 0 is the number of a copy, which no file asks for
      constexpr int kStuns = 2;
      const int count = values.Integer("v") == kStuns && m_output ? m_output->CountStuns(target).ofThis : 0;
      if (test < 2) // unlike in the other conditions
        return (count != 0) == (test == 0);
      return TestFloat(test - 2, static_cast<float>(count), static_cast<float>(values.Number("v1")), static_cast<float>(values.Number("v2")));
    }
    case ConditionKind::Level: // CLevelLinkConditional: only 1, which asks whether it is there. The port has one level at a time.
      return test == 1 && !m_level.objects.empty() && m_level.objects[0].type && SameFileName(m_level.objects[0].type->file, values.Text("ln"));
    default:
      return false; // not supported
  }
}

// -- Events ----------------------------------------------------------------------------------------------------------------

void LevelLinks::Happen(std::size_t self, const LinkEvent& event, std::uint32_t other) {
  if (event.kind == EventKind::SpawnParticle)
    return StartEffects(self, event, other);
  if (event.kind == EventKind::History && !event.parameters.Text("hstf").empty() && event.parameters.Integer("fnc") != kChooseOwn)
    return ChangeHistory(self, event.parameters);
  if (event.kind == EventKind::HistoryCopy)
    return CopyHistory(event.parameters);
  if (event.kind == EventKind::CheckSavedHearts) { // CJinxedGame::SetSaveGamesHeartsChecked. A menu of the Xbox waits for it
    constexpr int kAreChecked = 19;
    return SetHistory("data\\history\\memoryunit.hst", kAreChecked, 1, false);
  }
  if (event.kind == EventKind::Level)
    return ChangeLevel(event.parameters);
  if (event.kind == EventKind::Damage && event.parameters.Number("damage") < 0)
    return m_output->Heal(static_cast<float>(-event.parameters.Number("damage")));
  if (event.kind == EventKind::Damage && self != m_vexx.object && !m_level.objects[self].type->creature) // those of creatures have a reach
    return Damage(self, event, other);
  if (event.kind == EventKind::VexxDamage || event.kind == EventKind::Damage)
    return m_output->Strike(self, event);
  if (event.kind == EventKind::SpawnActor && !CanAppear(LinkedLevel::SpawnedFile(event)))
    return m_output->Spawn(self, event);
  if (event.kind == EventKind::SpawnActor && event.target == LinkTarget::Camera)
    return SpawnAtCamera(self, event);
  if (event.kind == EventKind::ForceImpulse)
    return PushAround(self, event.parameters);
  if (event.kind == EventKind::ScreenShake || event.kind == EventKind::TimeWarp || event.kind == EventKind::Rumble || event.kind == EventKind::RumbleActivate)
    return m_output->Direct(self, event);
  if (event.kind == EventKind::Velocity && m_level.objects[self].type->creature) // it throws what it holds
    return m_output->Throw(self, event);
  for (const std::size_t target : FindTargets(event.target, event.id, event.targetName, self, other))
    if (!m_objects[target].state.isRemoved && !HandlesMenu(event, target) && !Handles(self, event, target, other))
      Apply(self, event, target, other);
}

void LevelLinks::Apply(std::size_t self, const LinkEvent& event, std::size_t target, std::uint32_t other) {
  const LinkParameters& parameters = event.parameters;
  Object& object = m_objects[target];
  if (event.kind == EventKind::Name) {
    LinkTrigger trigger;
    trigger.kind = CauseKind::Name;
    trigger.other = OtherOf(self);
    trigger.name = parameters.Text("name");
    if (m_level.objects[target].type->widget)
      if (const std::string answer = m_output->AskIterator(target, self, trigger.name); !answer.empty()) {
        LinkTrigger back;
        back.kind = CauseKind::Name;
        back.other = OtherOf(target);
        back.name = answer;
        Handle(self, back);
      }
    return Handle(target, trigger);
  }
  if (event.kind == EventKind::Hey) {
    constexpr int kFightsBoss = 127; // CNormalYabu1::HandleHey; the links of the other bosses set it themselves
    if (SameName(parameters.Text("m"), "BossFightTriggered"))
      SetSaved("data\\history\\game.hst", kFightsBoss, 1);
    const std::size_t source = FindSource(self, event, target, other);
    std::size_t subject = kNone;
    if (const int kind = parameters.Integer("k"); kind == 0)
      subject = other == 0 ? kNone : static_cast<std::size_t>(other - 1);
    else if (kind == 1 && source != kNone)
      subject = m_objects[source].finger;
    return m_output->Say(target, parameters.Text("m"), subject);
  }
  if (event.kind == EventKind::SoundProcess) { // CLinkEventToProcessSound: the camera dives, or comes out of the water
    const int source = parameters.Integer("fnc") - 1; // CEventValue: M1 to M5 of the calculator instead of `V`
    const bool isCalculated = source >= 0 && source < 5;
    const float volume = isCalculated ? m_calculator[static_cast<std::size_t>(source)] : static_cast<float>(parameters.Number("v"));
    constexpr std::size_t kKinds = 6;
    for (std::size_t i = 0; i < kKinds; ++i)
      if ((parameters.Bits("c") >> i & 1) != 0)
        m_output->SetSoundCategory(i, volume);
    return;
  }
  if (event.kind == EventKind::Lightning) {
    if (const std::size_t from = FindSource(self, event, target, 0); from != kNone)
      m_output->Lighten(from, target, event);
    return;
  }
  if (event.kind == EventKind::PlaySound)
    return m_output->PlaySound(target, event);
  if (event.kind == EventKind::ScreenFlash)
    return m_output->StartFlash(target, event);
  if (event.kind == EventKind::ParticlesRelease) // CFollowingParticlesLinkEvent: 0 is the only thing that it can do
    return parameters.Integer("a") == 0 ? m_output->EndFollowing(target) : void();
  if (event.kind == EventKind::SpawnActor)
    return Spawn(self, event, target);
  if (event.kind == EventKind::SpawnOnReload)
    return LeaveBehind(target);
  if (event.kind == EventKind::History)
    return ChangeHistory(target, parameters);
  if (target == m_vexx.object && event.kind == EventKind::ChangeMode)
    return m_output->ChangeVexx(parameters.Text("new"));
  if (event.kind == EventKind::Camera) { // SetMicrophoneActor in JinxedCamera.cpp
    constexpr std::uint32_t kHearFrom = 0x1000, kHearAsUsual = 0x2000;
    if ((parameters.Bits("do") & kHearFrom) != 0)
      m_hearsFrom = target;
    else if ((parameters.Bits("do") & kHearAsUsual) != 0)
      m_hearsFrom = kNone;
  }
  if (IsForScene(event.kind) || event.kind == EventKind::MorphExpression || (event.kind == EventKind::Mesh && target == m_vexx.object))
    return m_output->Direct(target, event);
  if (event.kind == EventKind::Finger)
    return PointFinger(FindSource(self, event, target, other), target, parameters);
  if (event.kind == EventKind::Command)
    return RunCommand(self, event, target, other);
  if (target == m_vexx.object)
    return ApplyToVexx(event);

  if (event.kind == EventKind::SpringRegister)
    return JoinRope(FindSource(self, event, target, 0), target, parameters);
  if (event.kind == EventKind::Group)
    return ChangeGroup(parameters, target);
  if (event.kind == EventKind::SpecialCase)
    return DoSpecialCase(parameters, FindSource(self, event, target, 0), target);

  State next = object.state;
  switch (event.kind) {
    case EventKind::RespawnGame:
      if (parameters.Text("r").empty())
        m_output->Become(target, m_level.objects[target].type);
      else if (const auto type = m_level.NextTypeOf(event); type && type != m_level.objects[target].type)
        m_output->Become(target, type);
      return;
    case EventKind::Hide: {
      const float seconds = static_cast<float>(parameters.Number("t"));
      next.hiddenFor = seconds > 0 ? seconds : -1;
      break;
    }
    case EventKind::Unhide:
      next.hiddenFor = 0;
      break;
    case EventKind::TurnInvisible:
    case EventKind::TurnVisible:
      next.isRendered = next.showsEffects = event.kind == EventKind::TurnVisible;
      break;
    case EventKind::TurnOffCollision:
    case EventKind::TurnOnCollision:
      next.isSolid = event.kind == EventKind::TurnOnCollision;
      break;
    case EventKind::Set: {
      const std::uint32_t on = parameters.Bits("on"), off = parameters.Bits("off");
      next.isRendered = (next.isRendered || (on & kRendered) != 0) && (off & kRendered) == 0;
      next.isSolid = (next.isSolid || (on & kCollision) != 0) && (off & kCollision) == 0;
      next.mayBeCarried = (next.mayBeCarried || (on & kCarriable) != 0) && (off & kCarriable) == 0;
      SwitchWorks(next, on, off);
      next.isUpdated = (next.isUpdated && (on & kNeverUpdates) == 0) || (off & kNeverUpdates) != 0;
      break;
    }
    case EventKind::TurnOn:
    case EventKind::TurnOff: {
      const bool isOn = event.kind == EventKind::TurnOn;
      object.holdsCounters = !isOn;
      object.follower.Do(isOn ? PathFollower::kGo : PathFollower::kStop, {});
      if (Sensor* sensor = SensorOf(self); sensor && isOn)
        sensor->listener = target;
      if (Sensor* sensor = SensorOf(target); sensor && !isOn && object.state.isOn && sensor->settings->kind == SensorSettings::Kind::Along)
        *sensor = {target, sensor->settings};
      if (std::exchange(object.state.isOn, isOn) != isOn)
        Handle(target, isOn ? CauseKind::TurnedOn : CauseKind::TurnedOff);
      return Work(target);
    }
    case EventKind::Hold:
      return Hold(target, static_cast<float>(std::clamp(parameters.Number("p1f"), -1.0, 1e6)));
    case EventKind::Release:
      return Hold(target, 0);
    case EventKind::Remove:
      return Remove(target);
    case EventKind::Reset:
      return Reset(target);
    case EventKind::Timer:
      return SetTimer(target, parameters);
    case EventKind::StopTimer:
      object.timer = 0;
      return;
    case EventKind::KeySequence:
      if (object.lock.Change(parameters.Bits("a"), parameters.Text("s")))
        Handle(target, CauseKind::KeySequence);
      return;
    case EventKind::Counter:
      return ChangeCounter(target, parameters);
    case EventKind::ChangeMode:
      return ChangeMode(target, parameters);
    case EventKind::ChangeChannel:
      return ChangeChannel(target, parameters);
    case EventKind::MergeRegion:
      return MergeRegion(self, target, parameters.Integer("type") != 0);
    case EventKind::InstanceValue:
      if (parameters.Integer("a") == 0)
        SetInstanceValue(target, parameters.Integer("v"));
      return;
    default:
      return; // not supported
  }
  ChangeState(target, next);
}

void LevelLinks::StartEffects(std::size_t self, const LinkEvent& event, std::uint32_t other) {
  for (EffectStart& start : MakeEffects(m_level, self, event)) {
    if (start.target == kNone) { // only the running game knows it
      const auto targets = FindTargets(event.target, event.id, event.targetName, self, other);
      if (targets.empty())
        continue;
      start.target = targets[0];
    }
    if (!m_objects[start.target].state.isRemoved)
      m_output->StartEffect(start);
  }
}

void LevelLinks::SetSolid(std::size_t object, bool isSolid, Output& output) {
  if (m_objects[object].state.isRemoved)
    return;
  Output* const before = std::exchange(m_output, &output);
  State next = m_objects[object].state;
  next.isSolid = isSolid;
  ChangeState(object, next);
  m_output = before;
}

void LevelLinks::ChangeState(std::size_t object, const State& next) {
  State& state = m_objects[object].state;
  const bool isDifferent = state.IsDrawn() != next.IsDrawn() || state.IsSolid() != next.IsSolid() || state.ShowsEffects() != next.ShowsEffects() ||
                           state.opacity != next.opacity;
  state = next;
  Work(object); // it may have waited for this
  if (isDifferent)
    m_output->ShowChange(object);
}

void LevelLinks::Remove(std::size_t object) {
  Object& one = m_objects[object];
  one.state.isRemoved = true;
  if (m_advancing != object) // what else it has to do in this frame still happens, also if it removes itself
    one.runner.Clear();
  one.changes.clear();
  one.timer = 0;
  one.drives.clear();
  one.motions.clear();
  Detach(object);
  while (!one.carried.empty())
    Detach(one.carried.back());
  m_output->Remove(object);
}

void LevelLinks::Reset(std::size_t object) {
  Object& one = m_objects[object];
  const LinkedLevel::Object& from = m_level.objects[object];
  one.runner.Recharge(); // events that wait still happen
  one.changes.clear();
  std::fill(one.counters.begin(), one.counters.end(), 0);
  one.state.position = from.position, one.state.degrees = from.degrees, one.state.speed = {};
  if (PlatformOf(object)) // CActor::Reset: `if (PlatformIn(this)->m_isHeld) Hold(-1.0f)`. One that fell hangs again
    one.gravity = 0, one.state.heldFor = from.heldFor;
  if (Tilting* tilting = TiltingOf(object))
    tilting->tilter.Stop();
  one.motions.clear();
  SetPlace(object);
  one.slid = 0, one.hasDropped = false;
  if (one.follower.Path()) {
    one.follower.Reset();
    PlaceOnPath(object);
  }
  for (Drive& drive : one.drives)
    if (!drive.formula.Sets()) {
      drive.position = one.state.position;
      drive.degrees = one.state.degrees;
    }
  State next = one.state;
  next.hiddenFor = 0;
  ChangeState(object, next);
  if (from.type->creature)
    m_output->Say(object, "Reset"); // it must begin again, too
  Handle(object, CauseKind::WasReset);
}

// CActorGroupLinkEvent. The original loads and frees models with it too, which the port does not need.
// TODO: the groups of objects that a list of its own holds ("fragment") have a name instead of a number.
void LevelLinks::ChangeGroup(const LinkParameters& parameters, std::size_t target) {
  int group = parameters.Integer("g");
  if (group == 0) { // then as text, or it is the name of the target
    const std::string& text = parameters.Text("g");
    const std::string& name = text.empty() ? m_level.objects[target].name : text;
    const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), group);
    if (error != std::errc() || end != name.data() + name.size() || group == 0)
      return;
  }
  const std::uint32_t actions = parameters.Bits("a");
  for (std::size_t i = 0; i < m_objects.size(); ++i) {
    if (m_level.objects[i].group != group || m_objects[i].state.isRemoved)
      continue;
    State next = m_objects[i].state;
    if ((actions & (5 | 10 | 128)) != 0)
      next.isUpdated = (actions & 128) == 0 && (actions & 5) != 0;
    if ((actions & (17 | 34 | 128)) != 0)
      next.isGroupShown = (actions & 128) == 0 && (actions & 17) != 0;
    ChangeState(i, next);
  }
}

// CSpecialCaseLinkEvent::Apply in GameEvents.cpp. The pages of a menu lie behind each other: 10 hides those between two places, and
// 11 shows them. 13 and 14 only keep levels in memory or free them, which the port does not need.
// 0, 3, 4 and 7 to 9 choose a world and a heart: see heart_choice.cpp.
// 5 gives the time to read a text of the credits. 2 and 12 count how often Vexx has hit this creature in a row, and how many he holds up
// so, for the points of his combos.
void LevelLinks::DoSpecialCase(const LinkParameters& parameters, std::size_t source, std::size_t target) {
  enum { kStunsOfThis = 2, kTimeToRead = 5, kHidePlaces = 10, kShowPlaces = 11, kStunned = 12 };
  const int number = parameters.Integer("sc");
  if (number == 0 || number == 3 || number == 4 || (number >= 7 && number <= 9)) {
    if (source != kNone)
      ChooseHeart(number, source, target);
    return;
  }
  if (number == kTimeToRead && source != kNone) {
    m_objects[source].timer += m_output->ReadingTime(target);
    return;
  }
  if (number == kStunsOfThis || number == kStunned) {
    const auto place = static_cast<std::size_t>(std::max(parameters.Integer("a"), 0)) - 1;
    const Output::Stuns stuns = m_output->CountStuns(target);
    if (place < m_calculator.size())
      m_calculator[place] = static_cast<float>(number == kStunsOfThis ? stuns.ofThis : stuns.creatures);
    return;
  }
  if (number != kHidePlaces && number != kShowPlaces)
    return;
  const auto from = static_cast<float>(parameters.Number("a")), to = static_cast<float>(parameters.Number("b"));
  for (std::size_t i = 0; i < m_objects.size(); ++i) {
    State next = m_objects[i].state;
    if (next.isRemoved || next.position[2] < from || next.position[2] > to || i == m_vexx.object)
      continue;
    next.hiddenFor = number == kHidePlaces ? -1.0f : 0.0f;
    ChangeState(i, next);
  }
}

void LevelLinks::SetTimer(std::size_t object, const LinkParameters& parameters) {
  constexpr float kLeast = 0.0001f;
  const float seconds = static_cast<float>(parameters.Number("t"));
  float& timer = m_objects[object].timer;
  switch (parameters.Integer("a")) {
    case 0:
      timer = std::max(seconds, kLeast);
      break;
    case 1:
      timer = 0;
      break;
    case 2:
      timer += seconds;
      break;
    case 3:
      timer = std::max(timer - seconds, kLeast);
      break;
    case 4:
      timer = std::max(timer, seconds);
      break;
    case 5:
      timer = std::min(timer, seconds);
      break;
    default:
      break;
  }
  Work(object);
}

void LevelLinks::SetCounter(std::size_t object, std::size_t counter, int value) {
  Object& one = m_objects[object];
  LinkTrigger trigger;
  trigger.kind = CauseKind::Counter;
  trigger.number = static_cast<int>(counter) + 1;
  trigger.previous = one.counters[counter];
  if (!one.holdsCounters)
    one.counters[counter] = value;
  trigger.value = one.counters[counter];
  Handle(object, trigger);
}

// CActor's counters in counters.cpp: they are counted from 1, and 0 means all.
void LevelLinks::ChangeCounter(std::size_t object, const LinkParameters& parameters) {
  Object& one = m_objects[object];
  // The original adds 1 when it reads a file that says what to do.
  const int number = parameters.Integer("n"), action = parameters.Has("a") ? parameters.Integer("a") + 1 : 0, value = parameters.Integer("v");
  if (action == 4 || action == 5) { // TODO: a single one
    one.holdsCounters = action == 4;
    return;
  }
  for (std::size_t i = 0; i < one.counters.size(); ++i) {
    if (number != 0 && static_cast<std::size_t>(number) != i + 1)
      continue;
    if (action == 1)
      SetCounter(object, i, value);
    else if (action == 2)
      SetCounter(object, i, one.counters[i] + value);
    else if (action == 3)
      SetCounter(object, i, one.counters[i] == 0 ? 1 : 0);
    else if (action >= 6 && action <= 10)
      m_calculator[static_cast<std::size_t>(action - 6)] = static_cast<float>(one.counters[i]);
    else if (action >= 11 && action <= 15)
      SetCounter(object, i, static_cast<int>(std::lround(std::clamp(m_calculator[static_cast<std::size_t>(action - 11)], -1e9f, 1e9f))));
  }
}

void LevelLinks::ChangeMode(std::size_t object, const LinkParameters& parameters) {
  if (parameters.Integer("spta") == 2) {
    if (m_vexx.object != kNone && !parameters.Text("new").empty())
      m_output->ChangeVexx(parameters.Text("new"));
    return;
  }
  State& state = m_objects[object].state;
  const auto& modes = m_level.objects[object].type->modes;
  const auto findMode = [&](std::string_view name) {
    return std::find_if(modes.begin(), modes.end(), [&](const auto& mode) { return SameName(mode.name, name); });
  };
  if (parameters.Integer("usep") != 0) {
    const std::size_t parent = m_objects[object].fixed.to;
    if (parent == kNone)
      return;
    const std::string_view parentMode = m_objects[parent].state.mode;
    auto found = parentMode.empty() ? modes.end() : findMode(parentMode);
    if (found == modes.end()) {
      const std::string& fallback = parameters.Text("defm");
      if (!fallback.empty())
        found = findMode(fallback);
    }
    if (found == modes.end() || SameName(found->name, state.mode))
      return;
    LinkTrigger trigger;
    trigger.kind = CauseKind::ModeChange;
    trigger.previousName = std::exchange(state.mode, found->name);
    trigger.name = found->name;
    m_objects[object].loop = 1;
    m_output->SetMode(object, PickMode(*found));
    Handle(object, trigger);
    return;
  }
  const std::string &old = parameters.Text("old"), &wanted = parameters.Text("new");
  if (!old.empty() && !SameName(old, state.mode))
    return;
  if (wanted.empty()) { // PlayAnyModeAnimation: replay the current mode's animation
    if (!state.mode.empty())
      if (const auto found = findMode(state.mode); found != modes.end()) {
        m_objects[object].loop = 1;
        m_output->SetMode(object, PickMode(*found));
      }
    return;
  }
  const auto found = findMode(wanted);
  if (found == modes.end() || SameName(found->name, state.mode))
    return;
  LinkTrigger trigger;
  trigger.kind = CauseKind::ModeChange;
  trigger.previousName = std::exchange(state.mode, found->name);
  trigger.name = found->name;
  m_objects[object].loop = 1;
  m_output->SetMode(object, PickMode(*found));
  Handle(object, trigger);
  if (m_level.objects[object].type->creature) // it knows itself what it does then
    m_output->Say(object, std::string(Creature::kModeMessage) + found->name);
}

void LevelLinks::ChangeHistory(std::size_t target, const LinkParameters& parameters) {
  const auto [file, item] = ValueOf(target, parameters.Text("hstf"), parameters.Integer("itm"));
  const int change = parameters.Integer("val"), action = parameters.Integer("fnc");
  if (action == kChooseOwn) {
    m_objects[target].own = {file, item};
    return;
  }
  constexpr int kReset = 2, kResetUnsaved = 14;
  if (action == kResetUnsaved || (action == kReset && item == 0 && (file.empty() || file == "data\\history\\game.hst")))
    ForgetInstanceValues(), ForgetLeftBehind();
  // CGame::ResetHistories. Nobody is told. The original takes all files, also if the event names one. Only the menu for the hearts names one,
  // and its other values must live until the hub has seen them, so here it is only that file.
  if (action == kResetUnsaved && m_passingValues)
    for (const auto& [key, first] : *m_passingValues)
      if (parameters.Text("hstf").empty() || key.first == file)
        m_history[key] = first;
  if (action == kReset && !file.empty())
    return ResetHistory(file, item, (parameters.Bits("f") & 1) != 0);
  if (file.empty() || item == 0)
    return;
  const int value = History(file, item);
  const bool isQuiet = (parameters.Bits("f") & 1) != 0;
  if (action >= 3 && action <= 7)
    m_calculator[static_cast<std::size_t>(action - 3)] = static_cast<float>(value);
  else if (action >= 8 && action <= 12)
    SetHistory(file, item, static_cast<int>(std::lround(std::clamp(m_calculator[static_cast<std::size_t>(action - 8)], -1e9f, 1e9f))), isQuiet);
  else if (action == 0 || action == 1)
    SetHistory(file, item, action == 0 ? change : value + change, isQuiet);
}

void LevelLinks::SetHistory(const std::string& file, int item, int value, bool isQuiet) {
  int& saved = m_history[{file, item}];
  LinkTrigger trigger;
  trigger.kind = CauseKind::History;
  trigger.name = file;
  trigger.number = item;
  trigger.previous = saved;
  trigger.value = saved = value;
  if (isQuiet)
    return;
  for (const std::size_t object : m_historyObjects)
    Handle(object, trigger);
}

// CLinkEventToChangeLevel::Apply. Menus know all its actions; without them, only the two that lead Vexx to another level count.
void LevelLinks::ChangeLevel(const LinkParameters& parameters) {
  constexpr std::uint32_t kReplace = 1, kReplaceAll = 0x80;
  std::string level = CleanFileName(parameters.Text("ln"));
  if (const std::size_t root = level.find("data\\"); root != std::string::npos) // after "$\\"
    level.erase(0, root);
  if (constexpr std::string_view kSave = "\\ingamesave.atr"; level.ends_with(kSave))
    m_wantsSave = true;
  if (m_output->ChangeLevels({parameters.Bits("do"), parameters.Bits("f"), level, parameters.Text("en")}))
    return;
  if (level.empty())
    return;
  if ((parameters.Bits("do") & (kReplace | kReplaceAll)) == 0) {
    // The original keeps the levels around an interior in memory, and opens the interior on top of them. For Vexx that is the same as a door.
    // The links of the portals in world 5 only prepare a level like this, and he comes there through the portal. The hub "opens" itself.
    constexpr std::uint32_t kOnTop = 0x10, kOnlyPrepared = 0x140;
    const bool isSelf = !m_level.objects.empty() && SameFileName(m_level.objects[0].type->file, level);
    if ((parameters.Bits("do") & kOnTop) == 0 || (parameters.Bits("f") & kOnlyPrepared) != 0 || isSelf || level.find("\\huds\\") != std::string::npos ||
        level.find("\\frontend\\") != std::string::npos)
      return;
  }
  m_output->GoToLevel(level, parameters.Text("en"));
}

// CRegion::Merge: the target becomes a part of the region with the link, or a hole in it.
void LevelLinks::MergeRegion(std::size_t source, std::size_t target, bool isHole) {
  const auto find = [&](std::size_t object) {
    return std::find_if(m_regions.begin(), m_regions.end(), [&](const Region& region) { return region.object == object; });
  };
  const auto from = find(source), to = find(target);
  if (from == m_regions.end() || to == m_regions.end() || from == to)
    return;
  (isHole ? from->removed : from->added).push_back(static_cast<std::size_t>(to - m_regions.begin()));
  to->isPart = true;
}

// -- Channels --------------------------------------------------------------------------------------------------------------

void LevelLinks::SetPlace(std::size_t object) {
  State& state = m_objects[object].state;
  if (object == m_vexx.object) { // he goes there with the next frame, and takes the others along
    m_order.position = state.position;
    m_order.degrees = state.degrees[1];
    return;
  }
  if (m_objects[object].fixed.to != kNone)
    FollowOther(object);
  const Matrix before = state.place, place = PlaceObject(state.position, state.degrees, state.scale);
  if (place == state.place)
    return;
  state.place = place;
  for (Region& region : m_regions)
    if (region.object == object)
      region.inverse = Invert(state.place).value_or(Matrix{});
  m_output->Move(object);
  if (std::exchange(m_objects[object].isPlacing, true)) // they are fixed to each other
    return;
  for (const std::size_t other : m_objects[object].carried)
    SetPlace(other);
  if (!m_passengers.empty())
    if (const auto inv = Invert(before))
      CarryPassengers(object, Multiply(place, *inv));
  m_objects[object].isPlacing = false;
}

LevelLights LevelLinks::Lights() const {
  LevelLights lights(m_tuning);
  for (const auto& [object, light] : m_lights) {
    const State& state = m_objects[object].state;
    lights.Add(light, state.position, state.scale[0], state.IsActive());
  }
  return lights;
}

const LevelLight* LevelLinks::LightOf(std::size_t object) const {
  const auto found = std::find_if(m_lights.begin(), m_lights.end(), [&](const auto& light) { return light.first == object; });
  return found == m_lights.end() ? nullptr : &found->second;
}

// Setup of the regions: they take their size into their shape, and count from there. For all others it is 1.
Vector LevelLinks::FullSize(std::size_t object) const {
  const LinkedLevel::Object& one = m_level.objects[object];
  const bool isRegion = one.type->code.ends_with("Region") && one.scale[0] != 0 && one.scale[1] != 0 && one.scale[2] != 0;
  return isRegion ? one.scale : Vector{1, 1, 1};
}

float LevelLinks::GetChannel(std::size_t object, int channel) const {
  if (LevelFog::IsChannel(channel))
    return m_fog.Get(channel);
  if (LevelLight::IsChannel(channel)) {
    const LevelLight* light = LightOf(object);
    return light ? light->Get(channel) : 0;
  }
  if (LevelTuning::IsChannel(channel))
    return m_tuning.Get(channel);
  if (channel == kFractionOfDay)
    return m_day;
  const State& state = m_objects[object].state;
  const auto at = [&](int first) { return static_cast<std::size_t>(channel - first); };
  if (channel >= kX && channel < kX + 3)
    return state.position[at(kX)];
  if (channel >= kMoveX && channel < kMoveX + 3)
    return state.position[at(kMoveX)];
  if (channel >= kAngleX && channel < kAngleX + 3)
    return state.degrees[at(kAngleX)];
  if (channel >= kSpinX && channel < kSpinX + 3)
    return state.spin[at(kSpinX)];
  if (channel >= kScaleX && channel <= kScale)
    return state.scale[at(kScaleX) % 3] / FullSize(object)[at(kScaleX) % 3];
  if (channel >= kSpeedX && channel < kSpeedX + 3)
    return object == m_vexx.object ? m_order.worldSpeed[at(kSpeedX)].value_or(m_vexx.velocity[at(kSpeedX)]) : state.speed[at(kSpeedX)];
  if (channel >= kLocalSpeedX && channel < kLocalSpeedX + 3) { // CMachinePartFormula::ChannelValue: along its own axes
    const std::size_t axis = at(kLocalSpeedX);
    if (object == m_vexx.object)
      return m_order.speed[axis].value_or(Dot(m_vexx.velocity, ColumnOf(PlaceObject({}, state.degrees, {1, 1, 1}), axis)));
    const Vector way = ColumnOf(state.place, axis);
    return Dot(state.speed, way) / std::max(Length(way), 1e-6f);
  }
  if (channel >= kVolume && channel < kPitch + 2)
    return m_output ? m_output->SoundValue(object, (channel - kVolume) % 2 + 1, channel >= kPitch) : 0;
  if (channel == kSpeed)
    return SpeedOf(object);
  if (channel == kAnimationSpeed)
    return state.animationSpeed;
  return channel == kOpacity ? state.opacity : 0; // also the local places, as in the original
}

// SetMovementTowards and TurnTo of CActor: what is held keeps its place and its angles, such as a crate that has reached its stop.
static bool StaysPut(const LevelLinks::State& state, int channel) {
  return state.heldFor != 0 && ((channel >= kX && channel < kAngleX + 3) || (channel >= kMoveX && channel < kMoveX + 3));
}

void LevelLinks::SetChannel(std::size_t object, int channel, float value) {
  if (LevelFog::IsChannel(channel))
    return m_fog.Set(channel, value);
  if (LevelLight::IsChannel(channel)) {
    for (auto& [number, light] : m_lights)
      if (number == object)
        light.Set(channel, value);
    return;
  }
  if (LevelTuning::IsChannel(channel))
    return m_tuning.Set(channel, value);
  if (channel == kFractionOfDay) {
    m_day = value - std::floor(value);
    m_newDay = m_day, m_stepsDay = true;
    return;
  }
  State& state = m_objects[object].state;
  if (StaysPut(state, channel))
    return;
  const auto at = [&](int first) { return static_cast<std::size_t>(channel - first); };
  if (channel >= kX && channel < kX + 3)
    state.position[at(kX)] = value;
  else if (channel >= kMoveX && channel < kMoveX + 3)
    state.position[at(kMoveX)] = value;
  else if (channel >= kLocalX && channel < kLocalX + 3) {
    const Vector axis = ColumnOf(state.place, at(kLocalX));
    state.position = state.position + axis * (value - Dot(state.position, axis));
  } else if (channel >= kAngleX && channel < kAngleX + 3)
    state.degrees[at(kAngleX)] = value;
  else if (channel >= kScaleX && channel < kScaleX + 3)
    state.scale[at(kScaleX)] = value * FullSize(object)[at(kScaleX)];
  else if (channel == kScale)
    state.scale = FullSize(object) * value;
  else if (channel >= kSpinX && channel < kSpinX + 3) {
    state.spin[at(kSpinX)] = value;
    return Work(object);
  } else if (object == m_vexx.object && channel >= kLocalSpeedX && channel < kLocalSpeedX + 3) {
    m_order.speed[at(kLocalSpeedX)] = value;
    return;
  } else if (object == m_vexx.object && channel >= kSpeedX && channel < kSpeedX + 3) {
    m_order.worldSpeed[at(kSpeedX)] = value;
    return;
  } else if (channel >= kVolume && channel < kPitch + 2) {
    if (m_output)
      m_output->SetSound(object, (channel - kVolume) % 2 + 1, channel >= kPitch, value);
    return;
  } else if (channel == kSpeed) { // the direction stays
    const float now = SpeedOf(object), part = now > 0 ? value / now : 0;
    if (object != m_vexx.object) {
      state.speed = state.speed * part;
      return Work(object);
    }
    const Matrix axes = PlaceObject({}, state.degrees, {1, 1, 1});
    for (std::size_t i = 0; i < 3; ++i)
      m_order.speed[i] = Dot(m_vexx.velocity * part, ColumnOf(axes, i));
    return;
  } else if (object == m_vexx.object && channel == kHealth) {
    m_order.health = value;
    return;
  } else if (channel == kAnimationSpeed) {
    state.animationSpeed = std::max(value, 0.0f);
    return;
  } else if (channel == kOpacity && object == m_vexx.object) {
    state.opacity = std::clamp(value, 0.0f, 1.0f);
    return;
  } else if (channel >= kSpeedX && channel < kLocalSpeedX + 3 && CanBeThrown(object)) {
    if (channel < kLocalSpeedX) {
      state.speed[at(kSpeedX)] = value;
    } else {
      const Vector axis = ColumnOf(state.place, at(kLocalSpeedX));
      state.speed = state.speed + axis * (value - Dot(state.speed, axis));
    }
    return Work(object);
  } else if (channel == kOpacity) {
    State next = state;
    next.opacity = std::clamp(value, 0.0f, 1.0f);
    return ChangeState(object, next);
  } else {
    return; // not supported
  }
  SetPlace(object);
}

void LevelLinks::AddToChannel(std::size_t object, int channel, float value, float low, float high) {
  if (object == m_vexx.object && channel >= kLocalSpeedX && channel < kLocalSpeedX + 3) {
    auto& speed = m_order.speed[static_cast<std::size_t>(channel - kLocalSpeedX)];
    speed = speed.value_or(Dot(m_vexx.velocity, ColumnOf(PlaceObject({}, m_objects[object].state.degrees, {1, 1, 1}), static_cast<std::size_t>(channel - kLocalSpeedX)))) + value;
    return;
  }
  State& state = m_objects[object].state;
  if (StaysPut(state, channel))
    return;
  if (channel >= kLocalX && channel < kLocalX + 3) {
    const Vector axis = ColumnOf(state.place, static_cast<std::size_t>(channel - kLocalX));
    state.position = state.position + axis * value;
    return SetPlace(object);
  }
  const float sum = GetChannel(object, channel) + value;
  SetChannel(object, channel, low < high ? std::clamp(sum, low, high) : sum);
}

// CLinkEventToChangeChannel::Apply
void LevelLinks::ChangeChannel(std::size_t object, const LinkParameters& parameters) {
  constexpr int kBehindLast = 72;
  const auto real = [&](std::string_view name) {
    const double number = parameters.Number(name);
    return std::isfinite(number) && std::fabs(number) < 1e6 ? static_cast<float>(number) : 0.0f;
  };
  Change change{parameters.Integer("tach") + 1, parameters.Integer("app"), parameters.Integer("c"), real("v"), real("min"),
                real("max"), real("time"), real("cvm")};
  if (change.channel < 1 || change.channel >= kBehindLast)
    return;
  if (const float range = real("rv"); range != 0)
    change.value += Random(-range, range);
  if (const int number = parameters.Integer("m"); number != 0)
    change.value *= number > 0 && static_cast<std::size_t>(number) <= m_calculator.size() ? m_calculator[static_cast<std::size_t>(number - 1)] : 0;

  const float now = GetChannel(object, change.channel);
  if (change.duration > 0) {
    change.start = now;
    m_objects[object].changes.push_back(change);
    return Work(object);
  }
  const bool hasLimits = change.low < change.high;
  const float value = parameters.Integer("t") != 0 ? change.value / 60 : change.value; // for each frame
  if (change.kind == 1)
    return AddToChannel(object, change.channel, value, change.low, change.high);
  const float next = change.kind == 2 ? now * value : value;
  SetChannel(object, change.channel, hasLimits ? std::clamp(next, change.low, change.high) : next);
}

bool LevelLinks::AdvanceChange(std::size_t object, Change& change, float seconds) {
  constexpr float kAlmost = 0.001f;
  change.time += seconds;
  const bool isOver = change.duration - change.time <= kAlmost;
  const float part = isOver ? 1 : Curve(change.curve, change.time, change.duration, change.bounce);
  if (change.kind == 1) {
    const float step = change.value * part - change.applied;
    change.applied += step;
    AddToChannel(object, change.channel, step, change.low, change.high);
  } else if (change.kind == 2) { // in every frame, as in the original
    SetChannel(object, change.channel, GetChannel(object, change.channel) * change.value);
  } else {
    const bool isAngle = change.channel >= kAngleX && change.channel < kAngleX + 3;
    const float way = isAngle ? std::remainder(change.value - change.start, 360.0f) : change.value - change.start; // the short way
    SetChannel(object, change.channel, isOver ? change.value : change.start + way * part);
  }
  return !isOver;
}

} // namespace vexxed
