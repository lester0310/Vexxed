#include "widgets.hpp"

#include "text_iterator.hpp"

#include "files/tree_archive.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace vexxed {
namespace {

constexpr float kWidth = 640, kHeight = 480;

float Real(double value) { return std::isfinite(value) && std::fabs(value) < 1e6 ? static_cast<float>(value) : 0; }

// Red is in the lowest byte.
Widget::Color ToColor(double number) {
  const auto bits = static_cast<std::uint32_t>(std::clamp(number, 0.0, 4294967295.0));
  return {static_cast<std::uint8_t>(bits), static_cast<std::uint8_t>(bits >> 8), static_cast<std::uint8_t>(bits >> 16)};
}

// "$\Data\Text\FrontEnd.txm" becomes "data\text\frontend.txm".
std::string ToFile(const std::string& name) {
  const std::string clean = CleanFileName(name);
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

void Apply(const TextPart& settings, Widget& widget) {
  for (const TextPart& part : settings.parts) {
    const std::string& name = part.name;
    const float number = Real(part.Number());
    if (name == "w_sp") {
      const int bits = static_cast<int>(number);
      widget.canHaveFocus = (bits & 1) != 0;
      widget.fromMiddle = (bits & 2) != 0;
      widget.isTranslated = (bits & 4) != 0;
    } else if (name == "w_bm")
      widget.picture = ToFile(part.text);
    else if (name == "w_t")
      widget.text = part.text;
    else if (name == "w_tmf")
      widget.textFile = ToFile(part.text);
    else if (name == "w_tmn")
      widget.textNumber = static_cast<int>(number);
    else if (name == "w_thf")
      widget.valueFile = ToFile(part.text);
    else if (name == "w_thi")
      widget.valueNumber = static_cast<int>(number);
    else if (name == "w_sub" && static_cast<int>(number) != 0)
      widget.substitutions.emplace_back();
    else if (name == "w_subm") {
      if (widget.substitutions.empty()) widget.substitutions.emplace_back();
      widget.substitutions.back().marker = part.text;
    } else if (name == "w_suhf") {
      if (widget.substitutions.empty()) widget.substitutions.emplace_back();
      widget.substitutions.back().file = ToFile(part.text);
    } else if (name == "w_suhi") {
      if (widget.substitutions.empty()) widget.substitutions.emplace_back();
      widget.substitutions.back().number = static_cast<int>(number);
    }
    else if (name == "w_fon")
      widget.font = ToFile(part.text);
    else if (name == "w_fsx")
      widget.letterWidth = number;
    else if (name == "w_fsy")
      widget.letterHeight = number;
    else if (name == "w_fc")
      widget.upper = ToColor(part.Number());
    else if (name == "w_fbc")
      widget.lower = ToColor(part.Number());
    else if (name == "w_dsc")
      widget.shadow = ToColor(part.Number());
    else if (name == "w_dsx")
      widget.shadowX = number;
    else if (name == "w_dsy")
      widget.shadowY = number;
    else if (name == "w_bc")
      widget.background = ToColor(part.Number());
    else if (name == "w_ba")
      widget.backgroundOpacity = number;
    else if (name == "w_xlay")
      widget.alignX = static_cast<int>(number);
    else if (name == "w_ylay")
      widget.alignY = static_cast<int>(number);
    else if (name == "w_u1" || name == "w_v1" || name == "w_u2" || name == "w_v2")
      widget.cut[(name[3] == '2' ? 2u : 0u) + (name[2] == 'v' ? 1u : 0u)] = number;
  }
}

// How far a stretch is from another one, 0 if they touch
float Gap(float low, float size, float from, float to) { return low > to ? low - to : low + size < from ? from - low - size : 0; }

} // namespace

Widgets::Widgets(const LinkedLevel& level, Write write) : m_level(level), m_write(std::move(write)) {
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const LinkedLevel::Object& object = level.objects[i];
    if (SameName(object.type->code, "Widget: screen proxy"))
      m_screen = i;
    if (!object.type->widget || TextIterator::IsOne(object.type->code))
      continue;
    Widget& widget = m_all.emplace_back();
    widget.object = i;
    widget.isAstaran = SameName(object.type->code, "Astani text");
    if (const TextPart* settings = object.type->widget->Find("actor_variables"))
      Apply(*settings, widget);
    if (object.widget)
      Apply(*object.widget, widget);
  }
}

const Widget* Widgets::Find(std::size_t object) const {
  const auto found = std::find_if(m_all.begin(), m_all.end(), [&](const Widget& widget) { return widget.object == object; });
  return found == m_all.end() ? nullptr : &*found;
}

std::vector<std::size_t> Widgets::Order(const LevelLinks& links) const {
  std::vector<std::size_t> order(m_all.size());
  for (std::size_t i = 0; i < order.size(); ++i)
    order[i] = i;
  std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
    return links.Get(m_all[a].object).position[2] < links.Get(m_all[b].object).position[2];
  });
  return order;
}

void Widgets::SetText(std::size_t object, const std::string& file, int number) {
  if (const Widget* found = Find(object)) {
    Widget& widget = m_all[static_cast<std::size_t>(found - m_all.data())];
    widget.textFile = file;
    widget.textNumber = number;
  }
}

void Widgets::SetFocusable(std::size_t object, bool canHaveFocus) {
  if (const Widget* found = Find(object))
    m_all[static_cast<std::size_t>(found - m_all.data())].canHaveFocus = canHaveFocus;
}

// CWidgetLinkEvent::Apply: what the event does not say stays as it is.
void Widgets::Change(std::size_t object, const LinkParameters& parameters) {
  const Widget* found = Find(object);
  if (!found)
    return;
  Widget& widget = m_all[static_cast<std::size_t>(found - m_all.data())];
  if (!parameters.Text("w_t").empty())
    widget.text = parameters.Text("w_t");
  if (!parameters.Text("w_tmf").empty()) {
    widget.textFile = ToFile(parameters.Text("w_tmf"));
    widget.textNumber = parameters.Integer("w_tmn");
  }
  if (const float size = Real(parameters.Number("w_fsx", -1)); size >= 0)
    widget.letterWidth = size;
  if (const float size = Real(parameters.Number("w_fsy", -1)); size >= 0)
    widget.letterHeight = size;
  if (!parameters.Text("w_fon").empty())
    widget.font = ToFile(parameters.Text("w_fon"));
  const auto change = [&](const char* name, Widget::Color& color) {
    if (const Widget::Color wanted = ToColor(parameters.Number(name)); wanted != Widget::Color{})
      color = wanted;
  };
  change("w_fc", widget.upper);
  change("w_fbc", widget.lower);
  change("w_bc", widget.background);
  if (const float opacity = Real(parameters.Number("w_ba", -1)); opacity >= 0)
    widget.backgroundOpacity = opacity;
  if (const std::string& picture = parameters.Text("w_bm"); !picture.empty())
    widget.picture = SameName(picture, "None") ? std::string() : ToFile(picture);
}

std::array<float, 2> Widgets::LetterSize(const Widget& widget, const LevelLinks& links) {
  const Vector& scale = links.Get(widget.object).scale;
  return {widget.letterWidth * scale[0], widget.letterHeight * scale[1]};
}

// CWidget::Begin, FinalizeX and FinalizeY. The level measures upwards, the screen downwards.
Widget::Box Widgets::Place(const Widget& widget, const LevelLinks& links) const {
  constexpr float kUnitsAcross = 64, kUnitsDown = 48; // of a screen
  Vector screen{0, 0, 0}, size{kUnitsAcross, kUnitsDown, 1};
  if (m_screen && !widget.fromMiddle) {
    screen = links.Get(*m_screen).position;
    size = links.Get(*m_screen).scale;
  }
  const LevelLinks::State& state = links.Get(widget.object);
  const auto& full = m_level.objects[widget.object].scale;
  Widget::Box box;
  box.width = full[0] / size[0] * kWidth * state.scale[0];
  box.height = full[1] / size[1] * kHeight * state.scale[1];
  box.left = (state.position[0] - screen[0] + size[0] / 2) / size[0] * kWidth - box.width / 2;
  box.top = (-state.position[1] - screen[1] + size[1] / 2) / size[1] * kHeight - box.height / 2;
  return box;
}

// CWidget::FindFocusAbove and the three others. Those that are not beside it count too if they are near enough.
std::size_t Widgets::FindFocus(std::size_t from, LevelLinks::FocusWay way, float tolerance, bool goesAround, const LevelLinks& links) const {
  using Way = LevelLinks::FocusWay;
  const Widget* start = Find(from);
  if (!start)
    return LevelLinks::kNone;
  const bool isDown = way == Way::Up || way == Way::Down, isForward = way == Way::Down || way == Way::Right;
  const auto along = [&](const Widget::Box& box) { return (isDown ? box.top : box.left) * (isForward ? 1.0f : -1.0f); };
  const Widget::Box box = Place(*start, links);
  const float low = isDown ? box.left : box.top, size = isDown ? box.width : box.height;
  std::size_t next = LevelLinks::kNone, first = LevelLinks::kNone;
  float nextAt = std::numeric_limits<float>::max(), firstAt = nextAt;
  for (const Widget& widget : m_all) {
    if (&widget == start || !widget.canHaveFocus || !links.Get(widget.object).IsActive())
      continue;
    const Widget::Box other = Place(widget, links);
    if (Gap(isDown ? other.left : other.top, isDown ? other.width : other.height, low, low + size) > tolerance * size)
      continue;
    const float at = along(other);
    if (at < along(box)) { // behind it
      if (goesAround && at < firstAt) {
        first = widget.object;
        firstAt = at;
      }
    } else if (at < nextAt) {
      next = widget.object;
      nextAt = at;
    }
  }
  return next != LevelLinks::kNone ? next : first;
}

} // namespace vexxed
