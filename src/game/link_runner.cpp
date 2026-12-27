#include "link_runner.hpp"

#include <algorithm>
#include <cstddef>

namespace vexxed {
namespace {

// Events can cause each other without a delay. The original has no limit; this one only stops endless circles.
constexpr int kDeepest = 32;
// The same for one event that repeats, in one frame.
constexpr int kMostRepeats = 1000;

bool TextFits(const std::string& wanted, std::string_view text) { return wanted.empty() || SameName(wanted, text); }

// An empty filter fits everything, also when there is no other object.
// Causes name a file with "$/" in front of the folder "data", or with a drive.
std::string_view FromData(std::string_view file) {
  constexpr std::string_view kData = "data";
  for (std::size_t i = 0; i + kData.size() < file.size(); ++i)
    if ((i == 0 || file[i - 1] == '/' || file[i - 1] == '\\') && SameName(file.substr(i, kData.size()), kData))
      return file.substr(i);
  return file;
}

} // namespace

bool OtherFits(const LinkCause& cause, const LinkTrigger& trigger) {
  const LinkParameters& parameters = cause.parameters;
  const bool isDrop = cause.kind == CauseKind::Drop || cause.kind == CauseKind::Dropped;
  const std::uint32_t kinds = parameters.Bits(isDrop ? "t" : "types");
  if (kinds != 0 && (trigger.kinds & kinds) == 0)
    return false;
  const std::string& type = parameters.Text("s");
  return (type.empty() || SameFileName(FromData(type), FromData(trigger.type))) && TextFits(parameters.Text("n"), trigger.objectName);
}

bool CollisionFits(const LinkCause& cause, const LinkTrigger& trigger) {
  const std::uint32_t only = cause.parameters.Bits("monly"), any = cause.parameters.Bits("many");
  return OtherFits(cause, trigger) && (any == 0 || (trigger.bits & any) != 0) && (trigger.bits & only) == only &&
         (trigger.bits & cause.parameters.Bits("mnever")) == 0;
}

namespace {

bool PathFits(const LinkCause& cause, const LinkTrigger& trigger) {
  const int node = cause.parameters.Integer("node");
  return (node == 0 || trigger.number == (node < 0 ? trigger.value : node)) && TextFits(cause.parameters.Text("pn"), trigger.name);
}

bool DamageFits(const LinkCause& cause, const LinkTrigger& trigger) {
  const std::uint32_t kinds = cause.parameters.Bits("types");
  if (kinds != 0 && (trigger.kinds & kinds) == 0)
    return false;
  const std::uint32_t damage = trigger.number >= 0 && trigger.number < 32 ? std::uint32_t{1} << trigger.number : 0;
  const std::uint32_t wanted = cause.parameters.Bits("k");
  if ((wanted != 0 && (wanted & damage) == 0) || (cause.parameters.Bits("nk") & damage) != 0)
    return false;
  const int test = cause.parameters.Integer("healthcondition"); // 0: always, then the same as in TestFloat
  return test == 0 || (test <= 6 && TestFloat(test - 1, trigger.health, static_cast<float>(cause.parameters.Number("healthvalue")), 0));
}

bool HitFits(const LinkCause& cause, const LinkTrigger& trigger) {
  const bool isVexx = cause.kind == CauseKind::HitByVexx;
  const std::uint32_t attacks = cause.parameters.Bits(isVexx ? "atta" : "a");
  if (attacks != 0 && (trigger.number < 1 || trigger.number > 32 || (attacks >> (trigger.number - 1) & 1) == 0))
    return false;
  const std::uint32_t kinds = cause.parameters.Bits(isVexx ? "kind" : "k");
  return (trigger.bits & kinds) == kinds;
}

} // namespace

bool LinkRunner::Has(CauseKind kind) const {
  return (m_object && m_object->Has(kind)) || (m_type && m_type->links.Has(kind));
}

// The parameter `Over` of blows. Links with 2 switch off all links of the object for the same blows. The original does not leave out the
// link itself, so neither 1 nor 2 ever does anything. Three objects have a 2.
bool LinkRunner::IsOverruled(const LinkCause& cause) const {
  const bool isVexx = cause.kind == CauseKind::HitByVexx;
  const char* const over = isVexx ? "over" : "o";
  if (cause.parameters.Integer(over) == 1)
    return true;
  const auto overlap = [&](const LinkCause& other, const char* name) {
    const std::uint32_t one = cause.parameters.Bits(name), two = other.parameters.Bits(name);
    return one == 0 || two == 0 || (one & two) != 0;
  };
  const auto isStrong = [&](const LinkSet& links) {
    const auto [begin, end] = links.Range(cause.kind);
    for (std::size_t i = begin; i < end; ++i)
      if (const LinkCause& other = links.All()[i].cause;
          (other.parameters.Integer(over) & 2) != 0 && overlap(other, isVexx ? "atta" : "a") && overlap(other, isVexx ? "kind" : "k"))
        return true;
    return false;
  };
  return (m_object && isStrong(*m_object)) || (m_type && isStrong(m_type->links));
}

bool LinkRunner::Fits(const LinkCause& cause, const LinkTrigger& trigger, LinkHost& host) const {
  bool fits = true;
  switch (cause.kind) {
    case CauseKind::Unknown:
      return false;
    case CauseKind::Collided:
      fits = CollisionFits(cause, trigger);
      break;
    case CauseKind::Entered:
    case CauseKind::Exited:
    case CauseKind::EmbarkedBy:
    case CauseKind::DisembarkedBy:
    case CauseKind::Spawned:
    case CauseKind::Drop:
    case CauseKind::Dropped:
      fits = OtherFits(cause, trigger);
      break;
    case CauseKind::Damaged:
      fits = DamageFits(cause, trigger);
      break;
    case CauseKind::HitByVexx:
    case CauseKind::HitByCreature:
      fits = HitFits(cause, trigger) && !IsOverruled(cause);
      break;
    case CauseKind::ModeChange:
    case CauseKind::ParentModeChange:
      fits = TextFits(cause.parameters.Text("old"), trigger.previousName) && TextFits(cause.parameters.Text("new"), trigger.name);
      break;
    case CauseKind::Name:
      fits = SameName(cause.parameters.Text("name"), trigger.name);
      break;
    case CauseKind::Countdown:
      fits = TextFits(cause.parameters.Text("n"), trigger.name);
      break;
    case CauseKind::TestPath:
      fits = TextFits(cause.parameters.Text("p"), trigger.name);
      break;
    case CauseKind::Counter:
      fits = cause.parameters.Integer("n") == trigger.number &&
             TestInteger(cause.parameters.Integer("c", 5), trigger.value, cause.parameters.Integer("v"), 0) &&
             TestInteger(cause.parameters.Integer("oc", 5), trigger.previous, cause.parameters.Integer("ov"), 0);
      break;
    case CauseKind::History:
      // The host compares the item: only the game knows which one is meant, see Accepts.
      fits = (!trigger.isInitial || cause.parameters.Integer("ios", 1) == 0) &&
             TestInteger(cause.parameters.Integer("comp"), trigger.value, cause.parameters.Integer("val"), 0);
      break;
    case CauseKind::Sound: // the file counts the places from 0
      fits = cause.parameters.Integer("a") == 0 && cause.parameters.Integer("sc") + 1 == trigger.number && cause.parameters.Integer("lg") == trigger.value;
      break;
    case CauseKind::PathArrive:
    case CauseKind::PathDepart:
      fits = PathFits(cause, trigger);
      break;
    case CauseKind::Level: {
      const std::uint32_t any = cause.parameters.Bits("an"), all = cause.parameters.Bits("on");
      fits = (any == 0 || (trigger.bits & any) != 0) && (trigger.bits & all) == all;
      break;
    }
    case CauseKind::MemoryUnit: { // `bits`: what was done, `value`: how it ended
      const std::uint32_t actions = cause.parameters.Bits("c"), results = cause.parameters.Bits("s");
      fits = (actions == 0 || (actions & trigger.bits) != 0) && (results == 0 || (results & static_cast<std::uint32_t>(trigger.value)) != 0);
      break;
    }
    case CauseKind::Focus:
      fits = cause.parameters.Bits("c") == 0 || (cause.parameters.Bits("c") & trigger.bits) != 0;
      break;
    case CauseKind::UpdateState:
    case CauseKind::Platform:
      fits = (trigger.bits & cause.parameters.Bits("c")) != 0;
      break;
    case CauseKind::Message:
      fits = cause.parameters.Integer("s") == trigger.number;
      break;
    default:
      break;
  }
  return fits && host.Accepts(cause, trigger);
}

// kAll, kAny and kNone of link_conditional.cpp. A condition about an object that does not exist is false for "all", and
// does not count for the other two.
bool LinkRunner::ConditionsHold(const Link& link, std::uint32_t other, LinkHost& host) const {
  bool hasAny = false;
  for (const LinkCondition& condition : link.conditions) {
    if (condition.kind == ConditionKind::Unknown)
      continue;
    hasAny = true;
    const std::optional<bool> holds = host.Holds(condition, other);
    if (link.cause.rule == LinkCause::Rule::All) {
      if (!holds.value_or(false))
        return false;
    } else if (holds.value_or(false)) {
      return link.cause.rule == LinkCause::Rule::Any;
    }
  }
  return !hasAny || link.cause.rule != LinkCause::Rule::Any;
}

bool LinkRunner::IsBlocked(const LinkCause& cause) const {
  return cause.recharge != 0 &&
         std::any_of(m_blocked.begin(), m_blocked.end(), [&](const Blocked& blocked) { return blocked.cause == &cause; });
}

void LinkRunner::Try(const LinkSet& links, const LinkTrigger& trigger, LinkHost& host) {
  const auto [begin, end] = links.Range(trigger.kind);
  for (std::size_t i = begin; i < end; ++i) {
    const Link& link = links.All()[i];
    if (IsBlocked(link.cause) || (!link.cause.mode.empty() && !SameName(link.cause.mode, host.Mode())) ||
        !Fits(link.cause, trigger, host) || !ConditionsHold(link, trigger.other, host))
      continue;
    if (link.cause.recharge != 0)
      m_blocked.push_back({&link.cause, link.cause.recharge});
    Start(link, trigger.other, host);
  }
}

void LinkRunner::Handle(const LinkTrigger& trigger, LinkHost& host) {
  if (m_depth >= kDeepest)
    return;
  ++m_depth;
  if (m_object)
    Try(*m_object, trigger, host);
  if (m_type)
    Try(m_type->links, trigger, host);
  --m_depth;
}

void LinkRunner::Start(const Link& link, std::uint32_t other, LinkHost& host) {
  float sum = 0; // of the chances above 0; at most one of these events happens
  float roll = 0;
  bool isChosen = false;
  for (const LinkEvent& event : link.events) {
    if (event.kind == EventKind::Unknown || (!event.mode.empty() && !SameName(event.mode, host.Mode())))
      continue;
    if (event.loop != 0) {
      const int loop = host.AnimationLoop();
      if (event.loop > 0 ? loop != event.loop : loop > -static_cast<std::int64_t>(event.loop))
        continue;
    }
    if (event.chance > 0) {
      if (isChosen)
        continue;
      if (sum == 0)
        roll = host.Random(0, 100);
      sum += event.chance;
      isChosen = sum >= roll;
      if (!isChosen)
        continue;
    }

    // Without a delay, all repeats fall together, and the original then does it only once. With a delay and repeats, the
    // first time is now. With a delay alone, it is after the delay.
    const bool isDelayed = event.delay != 0;
    bool isNow = isDelayed ? event.repeats != 0 : event.repeats >= 0;
    const int left = event.repeats < 0 ? -1 : !isDelayed ? 0 : std::max(event.repeats, 1);
    if (left != 0) {
      const float range = event.delayRange > 0 ? host.Random(-event.delayRange, event.delayRange) : 0;
      m_waiting.push_back({&event, other, left, event.delay + range});
    }
    // In the original this roll replaces the rule above, so an event with a delay can also happen at once.
    if (event.chance < 0)
      isNow = -event.chance >= host.Random(0, 100);
    if (isNow)
      host.Happen(event, other);
  }
}

void LinkRunner::AdvanceWaiting(float seconds, LinkHost& host) {
  // Events that are added meanwhile stand behind these, and wait for the next frame. The list can move in memory.
  std::size_t index = 0;
  const unsigned cleared = m_cleared;
  for (std::size_t count = m_waiting.size(); count > 0 && index < m_waiting.size(); --count) {
    m_waiting[index].time -= seconds;
    for (int times = 0; index < m_waiting.size() && m_waiting[index].time <= 0 && m_waiting[index].left != 0; ++times) {
      const LinkEvent& event = *m_waiting[index].event;
      if (times == kMostRepeats) {
        m_waiting[index].time = event.delay;
        break;
      }
      const std::uint32_t other = m_waiting[index].other;
      if (!(event.chance < 0) || -event.chance >= host.Random(0, 100))
        host.Happen(event, other);
      if (cleared != m_cleared)
        return;
      WaitingEvent& waiting = m_waiting[index];
      if (waiting.left > 0)
        --waiting.left;
      if (waiting.left != 0) {
        waiting.time += event.delay;
        if (event.delayRange > 0)
          waiting.time += host.Random(-event.delayRange, event.delayRange);
        if (event.delay <= 0) // would never end
          break;
      }
    }
    if (index < m_waiting.size() && m_waiting[index].left == 0)
      m_waiting.erase(m_waiting.begin() + static_cast<std::ptrdiff_t>(index));
    else
      ++index;
  }
}

void LinkRunner::Advance(float seconds, LinkHost& host) {
  AdvanceWaiting(seconds, host);
  for (Blocked& blocked : m_blocked)
    if (blocked.time > 0)
      blocked.time = std::max(blocked.time - seconds, 0.0f);
  m_blocked.erase(std::remove_if(m_blocked.begin(), m_blocked.end(), [](const Blocked& blocked) { return blocked.time == 0; }),
                  m_blocked.end());

  const TypeLinks::Timed* clock = m_type ? m_type->Clock() : nullptr;
  if (!clock)
    return;
  const float before = m_clock;
  m_clock += seconds;
  if (m_clock > clock->duration)
    m_clock -= clock->duration;
  TryTimes(clock->links, before, m_clock, host);
}

void LinkRunner::AdvanceAnimation(std::string_view file, float from, float to, LinkHost& host) {
  if (const LinkSet* links = m_type ? m_type->FindAnimation(file) : nullptr)
    TryTimes(*links, from, to, host);
}

// The causes "Time" do not know `recharge`.
void LinkRunner::TryTimes(const LinkSet& links, float from, float to, LinkHost& host) {
  const auto [begin, end] = links.Range(CauseKind::Time);
  for (std::size_t i = begin; i < end; ++i) {
    const Link& link = links.All()[i];
    const float time = link.cause.time;
    const bool isNow = from <= to ? from <= time && time < to : from <= time || time < to;
    if (isNow && (link.cause.mode.empty() || SameName(link.cause.mode, host.Mode())) && ConditionsHold(link, 0, host))
      Start(link, 0, host);
  }
}

void LinkRunner::Clear() {
  m_waiting.clear();
  ++m_cleared;
}

} // namespace vexxed
