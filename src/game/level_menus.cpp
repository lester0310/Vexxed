// What menus need of the links: buttons, the focus, the texts and pictures of widgets, languages and movies.
//
// The menus of the original are levels too. Their objects are widgets, and links say what each button does.
// The rules follow CControllerButtonLinkCause in PredefinedLinkCauses.cpp, CLanguageLinkConditional in
// predefined_link_conditionals.cpp, CFocusLinkEvent, CLinkEventToChangeController, CWidgetLinkEvent and
// CVideoStreamLinkEvent in scene_particles_link_events_suite.cpp, and CLevel::SetFocus in level_tail.cpp of Vexx Decompiled.
#include "level_links.hpp"

#include "files/tree_archive.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <string_view>

namespace vexxed {

void LevelLinks::TellAll(const LinkTrigger& trigger, Output& output) {
  const OutputInUse inUse(*this, output);
  HandleForAll(trigger);
}

void LevelLinks::SetSaved(const std::string& file, int item, int value) { m_history[{SavedName(file), item}] = value; }

std::string LevelLinks::SavedName(const std::string& file) {
  const std::string clean = CleanFileName(file);
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

void LevelLinks::ShareSaved(const SavedValues& values, Output& output) {
  if (values == m_history)
    return;
  const OutputInUse inUse(*this, output);
  std::vector<SavedValues::value_type> changed; // first all of them: the links that hear one may change others
  std::copy_if(values.begin(), values.end(), std::back_inserter(changed), [&](const auto& saved) { return History(saved.first.first, saved.first.second) != saved.second; });
  for (const auto& [key, value] : changed)
    SetHistory(key.first, key.second, value, false);
}

// -- Buttons ---------------------------------------------------------------------------------------------------------------

// All who listen at the beginning feel the buttons. Without this, one press would lead the focus through a whole menu.
void LevelLinks::UpdateButtons() {
  if ((m_buttons.pressed | m_buttons.released | m_buttons.held) == 0)
    return;
  std::vector<std::size_t> listeners;
  std::copy_if(m_buttonObjects.begin(), m_buttonObjects.end(), std::back_inserter(listeners),
               [&](std::size_t i) { return m_objects[i].listens && m_objects[i].state.IsActive(); });
  for (const std::size_t object : listeners)
    if (m_objects[object].state.IsActive())
      Handle(object, CauseKind::ControllerButton);
  m_buttons.pressed = m_buttons.released = 0;
}

// ActivateNearbyInteractiveActor and ActorProximityAllowsActivation: the first one in the level counts, not the nearest.
std::size_t LevelLinks::FindUsable(const Vector& position, const Vector& forward) const {
  using namespace vector_math;
  constexpr float kNear = 3, kCosine = 0.70710678f; // up to 45 degrees to each side
  for (const std::size_t i : m_usables) {
    const State& state = m_objects[i].state;
    const Vector way = state.position - position;
    const float flat = std::hypot(way[0], way[2]);
    if (state.isOn && state.IsActive() && Length(way) < kNear && way[0] * forward[0] + way[2] * forward[2] >= flat * kCosine)
      return i;
  }
  return kNone;
}

bool LevelLinks::Use(const Vector& position, const Vector& forward, Output& output) {
  const std::size_t i = FindUsable(position, forward);
  if (i == kNone)
    return false;
  const OutputInUse inUse(*this, output);
  LinkTrigger trigger;
  trigger.kind = CauseKind::PlayerUse;
  trigger.other = OtherOf(m_vexx.object);
  Handle(i, trigger);
  return true;
}

// AGC is for the GameCube, ANY for all consoles. A single button B counts only without them.
static std::uint32_t WantedButtons(const LinkParameters& cause) {
  const std::uint32_t wanted = cause.Bits("agc") != 0 ? cause.Bits("agc") : cause.Bits("any");
  return wanted != 0 ? wanted : 1u << std::clamp(cause.Integer("b"), 0, 24);
}

bool LevelLinks::FitsButtons(const LinkParameters& cause) const {
  const std::uint32_t down = cause.Bits("down"), up = cause.Bits("up");
  if ((m_buttons.held & down) != down || (m_buttons.held & up) != 0)
    return false;
  const std::uint32_t wanted = WantedButtons(cause);
  switch (cause.Integer("c")) {
    case 0:
      return (m_buttons.pressed & wanted) != 0;
    case 1:
      return (m_buttons.released & wanted) != 0;
    case 2:
      return (m_buttons.held & wanted) != 0;
    case 3:
      return (~m_buttons.held & wanted) != 0;
    default:
      return false;
  }
}

bool LevelLinks::FitsVideoStream(const LinkParameters& cause, std::string_view name) const {
  const std::string wanted = SavedName(cause.Text("vn"));
  if (wanted.empty() || name.empty())
    return true;
  const std::string actual = SavedName(std::string(name));
  const std::size_t stem = wanted.size() > 4 ? wanted.size() - 4 : wanted.size();
  return actual.size() >= stem && actual.compare(0, stem, wanted, 0, stem) == 0;
}

std::optional<bool> LevelLinks::HoldsForConsole(const LinkCondition& condition) const {
  constexpr std::uint32_t kPal = 2; // the television system of the European version
  const std::uint32_t languages = condition.parameters.Bits("l"), systems = condition.parameters.Bits("v");
  if (languages != 0 && ((languages >> (m_language - 1) & 1) != 0) != (condition.parameters.Integer("c") == 0))
    return false;
  return systems == 0 || (systems & kPal) != 0;
}

// -- Events ----------------------------------------------------------------------------------------------------------------

bool LevelLinks::HandlesMenu(const LinkEvent& event, std::size_t target) {
  const LinkParameters& parameters = event.parameters;
  switch (event.kind) {
    case EventKind::Focus:
      ChangeFocus(target, parameters);
      return true;
    case EventKind::Controller:
      ChangeController(target, parameters);
      return true;
    case EventKind::Widget:
    case EventKind::WidgetText:
      m_output->ChangeWidget(target, event);
      return true;
    case EventKind::Calculate:
      Calculate(target, parameters);
      return true;
    case EventKind::Language:
      if (const int language = parameters.Integer("l"); (parameters.Bits("a") & 1) != 0 && language >= 1 && language <= 7)
        m_language = language;
      return true;
    case EventKind::VideoStream: {
      const int action = parameters.Integer("a");
      if (action == 0) {
        const std::string name = SavedName(parameters.Text("vn"));
        if (name.empty())
          m_output->PauseMovie(false);
        else
          m_output->PlayMovie(target, name, static_cast<float>(std::clamp(parameters.Number("v", 1), 0.0, 1.0)));
      } else if (action == 1) {
        m_output->PlayMovie(target, {}, 0);
      } else if (action == 2) {
        m_output->PauseMovie(true);
      }
      return true;
    }
    case EventKind::SoundMode: {
      const int fn = parameters.Integer("fnc");
      const int mode = fn >= 1 && fn <= 5 ? static_cast<int>(m_calculator[static_cast<std::size_t>(fn - 1)]) : parameters.Integer("m", 2);
      m_output->SetSoundMode(mode);
      return true;
    }
    case EventKind::MemoryUnit:
      m_output->UseMemoryCard(target, event);
      return true;
    default:
      return false;
  }
}

void LevelLinks::ChangeFocus(std::size_t target, const LinkParameters& parameters) {
  enum Action { kTake, kLose, kUp, kDown, kLeft, kRight, kAllow, kForbid };
  constexpr std::uint32_t kKeepsController = 1, kGoesAround = 2;
  const int action = parameters.Integer("a");
  const std::uint32_t options = parameters.Bits("f");
  std::size_t next = m_focus;
  if (action == kAllow || action == kForbid)
    return m_output->SetFocusable(target, action == kAllow);
  if (action == kTake)
    next = target;
  else if (action == kLose)
    next = kNone;
  else if (action >= kUp && action <= kRight) {
    const std::size_t found = m_output->FindFocus(target, static_cast<FocusWay>(action - kUp),
                                                  static_cast<float>(parameters.Number("mt")), (options & kGoesAround) != 0);
    if (found == kNone)
      return;
    next = found;
  }
  if (next == m_focus)
    return;
  const std::size_t before = std::exchange(m_focus, next);
  m_previousFocus = before;
  // The controller goes with the focus.
  if (before != kNone && (options & kKeepsController) == 0 && std::exchange(m_objects[before].listens, false) && next != kNone)
    m_objects[next].listens = true;
  LinkTrigger trigger;
  trigger.kind = CauseKind::Focus;
  if (before != kNone) {
    trigger.bits = 2;
    trigger.other = OtherOf(next);
    Handle(before, trigger);
  }
  if (next != kNone && m_focus == next) {
    trigger.bits = 1;
    trigger.other = OtherOf(before);
    Handle(next, trigger);
  }
}

bool LevelLinks::GiveFocus(std::size_t object, Output& output) {
  if (m_focus == kNone || !m_objects[m_focus].listens)
    return false;
  const OutputInUse inUse(*this, output);
  ChangeFocus(object, {}); // no parameters: it takes it
  return m_focus == object;
}

bool LevelLinks::FeelsPressed(std::size_t object, std::uint32_t buttons) const { return Feels(object, buttons, 0); }
bool LevelLinks::FeelsHeld(std::size_t object, std::uint32_t buttons) const { return Feels(object, buttons, 2); }

// `how`: as "c" in FitsButtons
bool LevelLinks::Feels(std::size_t object, std::uint32_t buttons, int how) const {
  const auto feels = [&](const Link& link) {
    const LinkParameters& cause = link.cause.parameters;
    return link.cause.kind == CauseKind::ControllerButton && cause.Integer("c") == how && (WantedButtons(cause) & buttons) != 0;
  };
  const LinkedLevel::Object& from = m_level.objects[object];
  const auto &own = from.links.All(), &all = from.type->links.links.All();
  return std::any_of(own.begin(), own.end(), feels) || std::any_of(all.begin(), all.end(), feels);
}

// The port has one player with one controller, so which one does not matter.
void LevelLinks::ChangeController(std::size_t target, const LinkParameters& parameters) {
  if (const int forVexx = parameters.Integer("pact"); forVexx != 0 && m_vexx.object != kNone)
    m_objects[m_vexx.object].listens = forVexx != 2; // 1 this one, 2 none, 3 the one before
  switch (parameters.Integer("tact")) {
    case 1: // this one
    case 3: // the one before
    case 9: // those that are used
      m_objects[target].listens = true;
      break;
    case 2:
      m_objects[target].listens = false;
      break;
    default:
      break;
  }
}

bool LevelLinks::StickSteers() const {
  constexpr int kStick = 31; // to the right, and 32 forward: CMachinePartFormula::InputChannelType
  const auto isStick = [](int channel) { return channel == kStick || channel == kStick + 1; };
  const auto steers = [&](const Drive& drive) { return isStick(drive.formula.FirstChannel()) || isStick(drive.formula.SecondChannel()); };
  return !VexxListens() && std::any_of(m_objects.begin(), m_objects.end(), [&](const auto& one) {
    return one.listens && std::any_of(one.drives.begin(), one.drives.end(), steers);
  });
}

bool LevelLinks::OthersFeel(std::uint32_t buttons) const {
  for (std::size_t i = 0; i < m_objects.size(); ++i)
    if (i != m_vexx.object && m_objects[i].listens &&
        (FeelsPressed(i, buttons) || FeelsHeld(i, buttons) || ((buttons & kFasterButton) != 0 && SameName(m_level.objects[i].type->code, "WindShip"))))
      return true;
  return false;
}

// CHistories::Copy: items S1 to S2 of the one file, to T1 and those behind it of the other
void LevelLinks::CopyHistory(const LinkParameters& parameters) {
  const std::string from = SavedName(parameters.Text("sf")), to = SavedName(parameters.Text("tf"));
  const int first = parameters.Integer("s1"), last = std::min(parameters.Integer("s2"), first + 1000), target = parameters.Integer("t1");
  if (from.empty() || to.empty())
    return;
  for (int item = first; item <= last; ++item)
    SetHistory(to, target + item - first, History(from, item), false);
}

void LevelLinks::ResetHistory(const std::string& file, int item, bool isQuiet) {
  const auto first = [&](int number) {
    if (!m_firstValues)
      return 0;
    const auto found = m_firstValues->find({file, number});
    return found == m_firstValues->end() ? 0 : found->second;
  };
  if (item != 0)
    return SetHistory(file, item, first(item), isQuiet);
  std::vector<int> items; // SetHistory may change the list
  for (const auto& [key, value] : m_history)
    if (key.first == file)
      items.push_back(key.second);
  if (m_firstValues)
    for (const auto& [key, value] : *m_firstValues)
      if (key.first == file && !m_history.contains(key))
        items.push_back(key.second);
  for (const int number : items)
    SetHistory(file, number, first(number), isQuiet);
}

// CCalculatorLinkEvent and Calculator.cpp: formulas such as "m2 = max( min( X , 35 ) , -70 )", several with commas between them. They are
// short and seldom used, so they are read each time.
namespace {

class Calculation {
public:
  using Memory = std::array<float, 10>;
  Calculation(std::string_view text, float x, const Memory& memory) : m_text(text), m_x(x), m_memory(memory) {}

  // The memory afterwards; nothing if the text is not a formula
  std::optional<Memory> Run() {
    Several();
    Skip();
    const bool isRight = !m_isWrong && m_text.empty() && std::all_of(m_memory.begin(), m_memory.end(), [](float value) { return std::isfinite(value); });
    return isRight ? std::optional(m_memory) : std::nullopt;
  }

private:
  static char Small(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
  static bool IsDigit(char c) { return c >= '0' && c <= '9'; }
  void Skip() {
    while (!m_text.empty() && m_text[0] == ' ')
      m_text.remove_prefix(1);
  }
  bool Take(std::string_view wanted) { // small or large letters
    Skip();
    if (m_text.size() < wanted.size() || !std::equal(wanted.begin(), wanted.end(), m_text.begin(), [](char a, char b) { return a == Small(b); }))
      return false;
    m_text.remove_prefix(wanted.size());
    return true;
  }
  bool TakeWord(std::string_view word) {
    const std::string_view before = m_text;
    if (Take(word) && (m_text.empty() || !(IsDigit(m_text[0]) || m_text[0] == '_' || (Small(m_text[0]) >= 'a' && Small(m_text[0]) <= 'z'))))
      return true;
    m_text = before;
    return false;
  }
  std::optional<std::size_t> Place() { // m1 to m10, from 0
    const std::string_view before = m_text;
    if (!Take("m") || m_text.empty() || m_text[0] < '1' || m_text[0] > '9') {
      m_text = before;
      return std::nullopt;
    }
    const auto number = static_cast<std::size_t>(m_text[0] - '0');
    m_text.remove_prefix(1);
    if (number == 1 && !m_text.empty() && m_text[0] == '0') {
      m_text.remove_prefix(1);
      return 9;
    }
    return number - 1;
  }

  float Several() {
    float value = Assignment();
    while (!m_isWrong && Take(","))
      value = Assignment();
    return value;
  }
  float Assignment() {
    const std::string_view before = m_text;
    if (const auto place = Place(); place && !Take("==") && Take("=")) {
      const float value = Deeper() ? Assignment() : 0;
      return m_memory[*place] = value;
    }
    m_text = before;
    return Condition();
  }
  float Condition() { // "and" and "or" cannot be mixed without parentheses
    float value = Relation();
    bool hasAnd = false, hasOr = false;
    while (!m_isWrong) {
      const bool isAnd = TakeWord("and");
      if (!isAnd && !TakeWord("or"))
        break;
      (isAnd ? hasAnd : hasOr) = true;
      const float other = Relation();
      value = (isAnd ? value != 0 && other != 0 : value != 0 || other != 0) ? 1.0f : 0.0f;
    }
    m_isWrong = m_isWrong || (hasAnd && hasOr);
    return value;
  }
  float Relation() {
    float value = Sum();
    while (!m_isWrong) {
      bool holds = false;
      if (Take("=="))
        holds = value == Sum();
      else if (Take("!="))
        holds = value != Sum();
      else if (Take("<="))
        holds = value <= Sum();
      else if (Take(">="))
        holds = value >= Sum();
      else if (Take("<"))
        holds = value < Sum();
      else if (Take(">"))
        holds = value > Sum();
      else
        break;
      value = holds ? 1.0f : 0.0f;
    }
    return value;
  }
  float Sum() {
    float sum = Product();
    while (!m_isWrong) {
      if (Take("+"))
        sum += Product();
      else if (Take("-"))
        sum -= Product();
      else
        break;
    }
    return sum;
  }
  float Product() {
    float product = Signed();
    while (!m_isWrong) {
      if (Take("*"))
        product *= Signed();
      else if (Take("/"))
        product /= Signed();
      else if (Take("%"))
        product = std::fmod(std::trunc(product), std::trunc(Signed()));
      else
        break;
    }
    return product;
  }
  float Signed() {
    if (Take("-"))
      return -Value();
    Take("+");
    return Value();
  }
  float Value() {
    if (!Deeper())
      return 0;
    if (Take("("))
      return Closed(Several());
    const bool isLeast = TakeWord("min");
    if (isLeast || TakeWord("max")) {
      m_isWrong = m_isWrong || !Take("(");
      float value = Assignment();
      while (!m_isWrong && Take(",")) {
        const float other = Assignment();
        value = isLeast ? std::min(value, other) : std::max(value, other);
      }
      return Closed(value);
    }
    if (const auto place = Place())
      return m_memory[*place];
    if (Take("x"))
      return m_x;
    float number = 0;
    const auto [end, error] = std::from_chars(m_text.data(), m_text.data() + m_text.size(), number, std::chars_format::fixed);
    m_isWrong = m_isWrong || error != std::errc{} || m_text[0] == '-';
    m_text.remove_prefix(static_cast<std::size_t>(end - m_text.data()));
    return number;
  }
  float Closed(float value) {
    m_isWrong = m_isWrong || !Take(")");
    return value;
  }
  bool Deeper() { // so that a broken file cannot use all memory
    constexpr int kMost = 50;
    m_isWrong = m_isWrong || ++m_depth > kMost;
    return !m_isWrong;
  }

  std::string_view m_text;
  float m_x;
  Memory m_memory;
  int m_depth = 0; // so many values were read
  bool m_isWrong = false;
};

} // namespace

void LevelLinks::Calculate(std::size_t target, const LinkParameters& parameters) {
  float x = 0;
  const int input = parameters.Integer("x"), counter = parameters.Integer("co");
  if (input == 1)
    x = static_cast<float>(History(parameters.Text("hf"), parameters.Integer("hi")));
  else if (input == 2 && counter > 0 && static_cast<std::size_t>(counter) <= m_objects[target].counters.size())
    x = static_cast<float>(m_objects[target].counters[static_cast<std::size_t>(counter - 1)]);
  else if (input == 3)
    x = ReadChannel(target, parameters.Integer("ch")).value_or(0.0f);
  if (const auto result = Calculation(parameters.Text("f"), x, m_calculator).Run())
    m_calculator = *result;
}

} // namespace vexxed
