#include "links.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace vexxed {
namespace {

char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

template <typename Kind>
struct Known {
  std::string_view name;
  Kind kind;
};

// link_cause.cpp and, from JHit on, cgamecause_createcause.cpp
constexpr Known<CauseKind> kCauses[] = {
    {"AnimEnd", CauseKind::AnimationEnded}, {"CoBu", CauseKind::ControllerButton}, {"Collided", CauseKind::Collided},
    {"Contr", CauseKind::Controllers}, {"Counter", CauseKind::Counter}, {"Damaged", CauseKind::Damaged},
    {"Died", CauseKind::Died}, {"Disembarked by", CauseKind::DisembarkedBy}, {"Drop", CauseKind::Drop},
    {"Dropped", CauseKind::Dropped}, {"Embarked by", CauseKind::EmbarkedBy}, {"Entered", CauseKind::Entered},
    {"Entered by player with", CauseKind::EnteredByPlayerWith}, {"Exited", CauseKind::Exited}, {"Focus", CauseKind::Focus},
    {"Held", CauseKind::Held}, {"History", CauseKind::History}, {"KeySeq", CauseKind::KeySequence},
    {"Level.", CauseKind::Level}, {"MemU", CauseKind::MemoryUnit}, {"ModeChange", CauseKind::ModeChange},
    {"Name", CauseKind::Name}, {"NotTaken", CauseKind::NotTaken}, {"ParentModeChange", CauseKind::ParentModeChange},
    {"PathArrive", CauseKind::PathArrive}, {"PathDepart", CauseKind::PathDepart}, {"PerfFin", CauseKind::PerformanceEnded},
    {"Platform", CauseKind::Platform}, {"PlUse", CauseKind::PlayerUse}, {"Released", CauseKind::Released},
    {"Setup", CauseKind::Setup}, {"Sound", CauseKind::Sound}, {"Spawned", CauseKind::Spawned},
    {"Taken", CauseKind::Taken}, {"TestPath", CauseKind::TestPath}, {"Time", CauseKind::Time},
    {"Timer Expired", CauseKind::TimerExpired}, {"Tod", CauseKind::TimeOfDay}, {"Todr", CauseKind::TimeOfDayRange},
    {"Took actor", CauseKind::TookActor}, {"Turned off", CauseKind::TurnedOff}, {"Turned on", CauseKind::TurnedOn},
    {"UpSt", CauseKind::UpdateState}, {"VidStr", CauseKind::VideoStream}, {"Was reset", CauseKind::WasReset},
    {"JHit", CauseKind::HitByVexx}, {"JCHit", CauseKind::HitByCreature}, {"Jcntdwn", CauseKind::Countdown},
    {"Vmsg", CauseKind::Message}, {"JKill", CauseKind::KilledByVexx},
};

// link_conditional.cpp and cgameconditional_createlinkconditional.cpp
constexpr Known<ConditionKind> kConditions[] = {
    {"lc_calc", ConditionKind::Calculator}, {"lc_ch", ConditionKind::Channel}, {"lc_cont", ConditionKind::Controller},
    {"lc_count", ConditionKind::Counter}, {"lc_grnd", ConditionKind::Ground}, {"lc_hist", ConditionKind::History},
    {"lc_iv", ConditionKind::InstanceValue}, {"lc_lang", ConditionKind::Language}, {"lc_level", ConditionKind::Level},
    {"lc_mode", ConditionKind::Mode}, {"lc_sv", ConditionKind::SpecialValue}, {"lc_tod", ConditionKind::TimeOfDay},
    {"lc_vsc", ConditionKind::SavedCount},
};

// link_event_names.cpp and, from jatd on, cgameevent_createlinkevent.cpp
constexpr Known<EventKind> kEvents[] = {
    {"Calc.", EventKind::Calculate}, {"Camera", EventKind::Camera}, {"Change mode", EventKind::ChangeMode},
    {"ChCh", EventKind::ChangeChannel}, {"CoCh", EventKind::ConnectChannel}, {"Controller", EventKind::Controller},
    {"CounterE", EventKind::Counter}, {"Damage", EventKind::Damage}, {"DiscCh", EventKind::DisconnectChannel},
    {"Display message", EventKind::DisplayMessage}, {"Fall", EventKind::Fall}, {"Finger", EventKind::Finger},
    {"Focus.", EventKind::Focus}, {"Fog", EventKind::Fog}, {"Force impulse", EventKind::ForceImpulse},
    {"Group.", EventKind::Group}, {"GTFr", EventKind::GotoFrame}, {"Hey", EventKind::Hey}, {"Hide", EventKind::Hide},
    {"Hist", EventKind::History}, {"HistCopy", EventKind::HistoryCopy}, {"Hold", EventKind::Hold},
    {"Hotpoint", EventKind::HotPoint}, {"InstV.", EventKind::InstanceValue}, {"Intr", EventKind::Interrupt},
    {"KeySeq.", EventKind::KeySequence}, {"Language.", EventKind::Language}, {"Level", EventKind::Level},
    {"LtngTrig", EventKind::Lightning}, {"MachConn", EventKind::MachineConnect}, {"Mat", EventKind::Material},
    {"MemU.", EventKind::MemoryUnit}, {"MergeRegion", EventKind::MergeRegion}, {"Mesh", EventKind::Mesh},
    {"MorphExpr", EventKind::MorphExpression}, {"Move", EventKind::Move}, {"Name.", EventKind::Name},
    {"ParR", EventKind::ParticlesRelease}, {"ParticleB", EventKind::ParticleBounce}, {"Path", EventKind::Path},
    {"Play sound", EventKind::PlaySound}, {"PlayAnim", EventKind::PlayAnimation}, {"PlayPG", EventKind::PlayPerformance},
    {"Portal", EventKind::Portal}, {"PostGF", EventKind::GaussianBlur}, {"PostMB", EventKind::MotionBlur},
    {"PostPEB", EventKind::PrismBlur}, {"PostRB", EventKind::RadialBlur}, {"PostSH", EventKind::SuckHole},
    {"PostWW", EventKind::WaterWarp}, {"RegSrng", EventKind::SpringRegister}, {"Release", EventKind::Release},
    {"Remove", EventKind::Remove}, {"Reset", EventKind::Reset}, {"RmblAD", EventKind::RumbleActivate},
    {"Rumble", EventKind::Rumble}, {"Screen flash", EventKind::ScreenFlash}, {"Screen shake", EventKind::ScreenShake},
    {"Set", EventKind::Set}, {"Shadow", EventKind::Shadow}, {"Snd", EventKind::SoundProcess},
    {"SndChgProp", EventKind::SoundProperties}, {"SndMode", EventKind::SoundMode}, {"SpawnActor", EventKind::SpawnActor},
    {"SpawnParticle", EventKind::SpawnParticle}, {"Start timer", EventKind::StartTimer}, {"Stop timer", EventKind::StopTimer},
    {"Text.", EventKind::Text}, {"Texture change", EventKind::TextureChange}, {"Timer", EventKind::Timer},
    {"TimeWarp", EventKind::TimeWarp}, {"tod.", EventKind::TimeOfDay}, {"Turn", EventKind::Turn},
    {"Turn invisible", EventKind::TurnInvisible}, {"Turn off", EventKind::TurnOff},
    {"Turn off collision", EventKind::TurnOffCollision}, {"Turn on", EventKind::TurnOn},
    {"Turn on collision", EventKind::TurnOnCollision}, {"Turn visible", EventKind::TurnVisible}, {"Unhide", EventKind::Unhide},
    {"Vel.", EventKind::Velocity}, {"VidStr.", EventKind::VideoStream}, {"Wdgt.", EventKind::Widget},
    {"WidText.", EventKind::WidgetText},
    {"jatd", EventKind::VexxDamage}, {"jimpulse", EventKind::VexxImpulse}, {"jmsg", EventKind::VexxMessage},
    {"jacl", EventKind::VexxAirControlLock}, {"jhud", EventKind::Hud}, {"jnote", EventKind::VexxNote},
    {"jscase", EventKind::SpecialCase}, {"jtimer", EventKind::VexxTimer}, {"jcnstr", EventKind::VexxConstraint},
    {"jfeat", EventKind::VexxFeatures}, {"jcntdwn.", EventKind::Countdown}, {"jcrespawn.", EventKind::RespawnGame},
    {"XBOX:DASH", EventKind::XboxDashboard}, {"jlspawn", EventKind::SpawnOnReload}, {"vcsh", EventKind::CheckSavedHearts},
    {"jcmd", EventKind::Command}, {"jlvl", EventKind::VexxLevel}, {"vexxed_checkpoint", EventKind::Checkpoint},
};

template <typename Kind, std::size_t kCount>
Kind Find(const Known<Kind> (&list)[kCount], std::string_view name) {
  for (const Known<Kind>& known : list)
    if (SameName(known.name, name))
      return known.kind;
  return Kind::Unknown;
}

// "Turned <on><off>" gives "Turned on" and "Turned off". A name without < gives itself.
std::vector<std::string> Variants(const std::string& text) {
  std::vector<std::string> names;
  for (std::size_t kept = text.find('<'); kept != std::string::npos; kept = text.find('<', kept + 1)) {
    std::string name;
    for (std::size_t i = 0; i < text.size(); ++i) {
      if (text[i] != '<') {
        name += text[i];
        continue;
      }
      const std::size_t end = std::min(text.find('>', i), text.size());
      if (i == kept)
        name.append(text, i + 1, end - i - 1);
      i = end;
    }
    names.push_back(std::move(name));
  }
  if (names.empty())
    names.push_back(text);
  return names;
}

float Real(double value) {
  return std::isfinite(value) && std::fabs(value) <= std::numeric_limits<float>::max() ? static_cast<float>(value) : 0;
}
int Whole(double value) {
  constexpr double kLimit = 2147483647;
  return std::isfinite(value) ? static_cast<int>(std::clamp(value, -kLimit, kLimit)) : 0;
}
std::uint32_t ToBits(double value) {
  return std::isfinite(value) && std::fabs(value) < 4294967296.0
             ? static_cast<std::uint32_t>(static_cast<std::int64_t>(value)) : 0;
}
LinkTarget Target(double value) {
  const int number = Whole(value);
  return number >= 0 && number <= static_cast<int>(LinkTarget::Named) ? static_cast<LinkTarget>(number) : LinkTarget::Object;
}
// Seconds; the files give frames as a number below 0.
float Seconds(double value) {
  const float time = Real(value);
  return time < 0 ? time / -60 : time;
}

// The bits for consoles; bit 4 is the GameCube. In events they are one place further, and bit 1 means nowhere.
constexpr int kGameCube = 4;
bool CauseIsUsed(int consoles) { return consoles == 0 || (consoles & kGameCube) != 0; }
bool EventIsUsed(int consoles) { return consoles == 0 || ((consoles >> 1 & kGameCube) != 0 && (consoles & 1) == 0); }

void Keep(LinkParameters& parameters, const TextPart& part) {
  parameters.values.push_back({part.name, part.text, part.Number()});
}

struct ReadCause {
  LinkCause cause;
  int consoles = 0;
};

ReadCause MakeCause(const TextPart& part) {
  ReadCause result;
  LinkCause& cause = result.cause;
  for (const TextPart& item : part.parts) {
    if (item.name == "cm")
      cause.mode = item.text;
    else if (item.name == "cr")
      cause.recharge = Real(item.Number());
    else if (item.name == "cp")
      result.consoles = Whole(item.Number());
    else if (item.name == "cc") {
      const int rule = Whole(item.Number());
      cause.rule = rule == 1 ? LinkCause::Rule::Any : rule == 2 ? LinkCause::Rule::None : LinkCause::Rule::All;
    } else
      Keep(cause.parameters, item);
  }
  return result;
}

LinkCondition MakeCondition(const TextPart& part) {
  LinkCondition condition;
  condition.name = part.text;
  condition.kind = FindCondition(part.text);
  for (const TextPart& item : part.parts) {
    if (item.name == "lct")
      condition.target = Target(item.Number());
    else if (item.name == "targetid")
      condition.id = ToBits(item.Number());
    else if (item.name != "lcg") // a group that nothing in the game asks for
      Keep(condition.parameters, item);
  }
  return condition;
}

LinkEvent MakeEvent(const TextPart& part, bool& isUsed) {
  LinkEvent event;
  isUsed = true;
  for (const TextPart& item : part.parts) {
    const double number = item.Number();
    if (item.name == "ed")
      event.delay = Seconds(number);
    else if (item.name == "ex")
      event.delayRange = Seconds(number);
    else if (item.name == "ep")
      event.chance = Real(number);
    else if (item.name == "er") {
      const int count = Whole(number);
      event.repeats = count < 0 ? -1 : std::max(count - 1, 0);
    } else if (item.name == "el")
      event.loop = Whole(number);
    else if (item.name == "es")
      event.target = Target(number);
    else if (item.name == "ee")
      event.source = Target(number);
    else if (item.name == "ef")
      isUsed = EventIsUsed(Whole(number));
    else if (item.name == "ea")
      event.targetName = item.text;
    else if (item.name == "targetid")
      event.id = ToBits(number);
    else if (item.name == "hpx")
      event.hotPoint = Whole(item.Number(-1));
    else if (item.name == "hotp")
      event.hotPointName = item.text;
    else if (item.name == "mode")
      event.mode = item.text;
    else if (item.name != "targetname" && item.name != "comment")
      Keep(event.parameters, item);
  }
  return event;
}

// Adds the links that one LINK part stands for.
void ReadLink(const TextPart& part, std::vector<Link>& links, LinkNotes& notes) {
  std::vector<ReadCause> causes;
  std::vector<std::optional<LinkEvent>> events; // nothing: not for this console
  std::vector<LinkEvent> unknown;
  Link first;
  std::string unknownCause;

  const auto readEvent = [&](const TextPart& item) {
    if (item.text.size() > 3 && SameName(std::string_view(item.text).substr(0, 3), "lc_")) {
      first.conditions.push_back(MakeCondition(item));
      if (first.conditions.back().kind == ConditionKind::Unknown)
        ++notes.unknownConditions[item.text];
      return;
    }
    bool isUsed = true;
    const LinkEvent event = MakeEvent(item, isUsed);
    for (std::string& name : Variants(item.text)) {
      LinkEvent variant = event;
      variant.kind = FindEvent(name);
      variant.name = std::move(name);
      if (variant.kind == EventKind::Unknown) {
        ++notes.unknownEvents[variant.name];
        unknown.push_back(std::move(variant));
      } else if (isUsed) {
        events.emplace_back(std::move(variant));
      } else {
        ++notes.otherConsoleEvents;
        events.emplace_back();
      }
    }
  };

  for (const TextPart& item : part.parts) {
    if (item.name == "cause") {
      const ReadCause cause = MakeCause(item);
      for (std::string& name : Variants(item.text)) {
        ReadCause variant = cause;
        variant.cause.kind = FindCause(name);
        if (variant.cause.kind == CauseKind::Unknown) {
          ++notes.unknownCauses[name];
          unknownCause = std::move(name);
          continue;
        }
        if (variant.cause.kind == CauseKind::Time)
          variant.cause.time = Real(variant.cause.parameters.Number("time"));
        variant.cause.name = std::move(name);
        causes.push_back(std::move(variant));
      }
    } else if (item.name == "events") {
      for (const TextPart& event : item.parts)
        if (event.name == "event")
          readEvent(event);
    } else if (item.name == "event") {
      readEvent(item);
    }
  }
  if (causes.empty()) { // kept for the eye only
    causes.emplace_back();
    causes[0].cause.name = unknownCause;
  }

  // With one cause, it gets all events. Else each cause gets one.
  const bool isPaired = causes.size() > 1;
  if (isPaired && causes.size() != events.size())
    notes.unpaired += std::max(causes.size(), events.size()) - std::min(causes.size(), events.size());
  for (std::size_t i = 0; i < causes.size(); ++i) {
    if (isPaired && i >= events.size() && (i > 0 || unknown.empty()))
      break;
    Link link = i == 0 ? std::move(first) : Link{};
    link.cause = std::move(causes[i].cause);
    const std::size_t end = isPaired ? std::min(i + 1, events.size()) : events.size();
    for (std::size_t j = isPaired ? i : 0; j < end; ++j)
      if (events[j])
        link.events.push_back(std::move(*events[j]));
    if (i == 0)
      link.events.insert(link.events.end(), std::make_move_iterator(unknown.begin()), std::make_move_iterator(unknown.end()));
    if (!CauseIsUsed(causes[i].consoles))
      ++notes.otherConsoleLinks;
    else if (link.events.empty())
      ++notes.withoutEvents;
    else
      links.push_back(std::move(link));
  }
}

} // namespace

bool SameName(std::string_view a, std::string_view b) {
  return a.size() == b.size() &&
         std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return Lower(x) == Lower(y); });
}
bool SameFileName(std::string_view a, std::string_view b) {
  const auto plain = [](char c) { return c == '/' ? '\\' : Lower(c); };
  return a.size() == b.size() &&
         std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) { return plain(x) == plain(y); });
}

const LinkParameters::Value* LinkParameters::Find(std::string_view name) const {
  for (const Value& value : values)
    if (value.name == name)
      return &value;
  return nullptr;
}
double LinkParameters::Number(std::string_view name, double other) const {
  const Value* value = Find(name);
  return value ? value->number : other;
}
int LinkParameters::Integer(std::string_view name, int other) const { return Whole(Number(name, other)); }
std::uint32_t LinkParameters::Bits(std::string_view name) const { return ToBits(Number(name)); }
Vector LinkParameters::Color(std::string_view name) const {
  const std::uint32_t bits = Bits(name);
  const auto part = [&](int shift) { return static_cast<float>(bits >> shift & 255) / 255; };
  return {part(0), part(8), part(16)};
}
const std::string& LinkParameters::Text(std::string_view name) const {
  static const std::string empty;
  const Value* value = Find(name);
  return value ? value->text : empty;
}

LinkSet::LinkSet(std::vector<Link> links) : m_links(std::move(links)) {
  std::stable_sort(m_links.begin(), m_links.end(), [](const Link& a, const Link& b) { return a.cause.kind < b.cause.kind; });
  for (const Link& link : m_links)
    m_kinds |= std::uint64_t{1} << static_cast<unsigned>(link.cause.kind);
}

std::pair<std::size_t, std::size_t> LinkSet::Range(CauseKind kind) const {
  if (!Has(kind))
    return {0, 0};
  const auto begin = std::partition_point(m_links.begin(), m_links.end(), [=](const Link& link) { return link.cause.kind < kind; });
  const auto end = std::partition_point(begin, m_links.end(), [=](const Link& link) { return link.cause.kind == kind; });
  return {static_cast<std::size_t>(begin - m_links.begin()), static_cast<std::size_t>(end - m_links.begin())};
}

const LinkSet* TypeLinks::FindAnimation(std::string_view file) const {
  // Some names begin with Y:\\ or $/\\, the places on the developers' computers.
  const auto fromData = [](std::string_view name) {
    constexpr std::string_view kRoot = "data\\";
    for (std::size_t i = 0; i + kRoot.size() <= name.size(); ++i)
      if (SameFileName(name.substr(i, kRoot.size()), kRoot))
        return name.substr(i);
    return name;
  };
  if (!file.empty())
    for (const Timed& entry : timed)
      if (SameFileName(fromData(entry.animation), fromData(file)))
        return &entry.links;
  return nullptr;
}
const TypeLinks::Timed* TypeLinks::Clock() const {
  for (const Timed& entry : timed)
    if (entry.animation.empty())
      return &entry;
  return nullptr;
}

CauseKind FindCause(std::string_view name) { return Find(kCauses, name); }
ConditionKind FindCondition(std::string_view name) { return Find(kConditions, name); }
EventKind FindEvent(std::string_view name) { return Find(kEvents, name); }

std::string_view NameOf(EventKind kind) {
  for (const auto& known : kEvents)
    if (known.kind == kind)
      return known.name;
  return "?";
}

LinkSet ReadLinks(const TextPart& part, LinkNotes* notes) {
  LinkNotes unused;
  std::vector<Link> links;
  for (const TextPart& item : part.parts)
    if (item.name == "link")
      ReadLink(item, links, notes ? *notes : unused);
  return LinkSet(std::move(links));
}

TypeLinks ReadTypeLinks(const std::vector<TextPart>& file, LinkNotes* notes) {
  TypeLinks result;
  const auto actor = std::find_if(file.begin(), file.end(), [](const TextPart& part) { return part.name == "actor"; });
  if (actor == file.end())
    return result;
  if (const TextPart* links = actor->Find("links"))
    result.links = ReadLinks(*links, notes);
  if (const TextPart* lists = actor->Find("link_lists")) {
    for (const TextPart& list : lists->parts) {
      if (list.name != "links")
        continue;
      const TextPart* duration = list.Find("anim_time");
      result.timed.push_back({list.text, duration ? Real(duration->Number()) : 0, ReadLinks(list, notes)});
    }
  }
  return result;
}

bool TestFloat(int test, float value, float low, float high) {
  switch (test) {
    case 0: return value == low;
    case 1: return value != low;
    case 2: return value < low;
    case 3: return value <= low;
    case 4: return value > low;
    case 5: return value >= low;
    case 6: return value >= low && value <= high;
    case 7: return !(value >= low && value <= high);
    default: return true;
  }
}
bool TestInteger(int test, int value, int low, int high) {
  switch (test) {
    case 0: return value == low;
    case 1: return value != low;
    case 2: return value < low;
    case 3: return value <= low;
    case 4: return value > low;
    case 5: return value >= low;
    case 6: return value == low || value == high;
    case 7: return value != low && value != high;
    case 8: return value >= low && value <= high;
    case 9: return !(value >= low && value <= high);
    default: return true;
  }
}

bool IsForScene(EventKind kind) {
  switch (kind) {
    case EventKind::Camera:
    case EventKind::Checkpoint:
    case EventKind::Countdown:
    case EventKind::DisplayMessage:
    case EventKind::Hud:
    case EventKind::MotionBlur:
    case EventKind::PlayPerformance:
    case EventKind::RadialBlur:
    case EventKind::SuckHole:
    case EventKind::VexxAirControlLock:
    case EventKind::VexxConstraint:
    case EventKind::VexxFeatures:
    case EventKind::VexxMessage:
    case EventKind::VexxTimer:
    case EventKind::WaterWarp:
      return true;
    default:
      return false;
  }
}

} // namespace vexxed
