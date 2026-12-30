#include "graphics_page.hpp"

#include "video/flying_camera.hpp"

#include <algorithm>

namespace vexxed {
namespace {

constexpr int kMixed = static_cast<int>(kQualities.size());
constexpr int kWidthUnit = 1 << 16; // a size of a window as one number

template <typename Choices> std::vector<int> ToList(const Choices& choices) { return {choices.begin(), choices.end()}; }
std::vector<int> Steps(int low, int high, int step) {
  std::vector<int> all;
  for (int value = low; value <= high; value += step)
    all.push_back(value);
  return all;
}

} // namespace

GraphicsPage::GraphicsPage(GraphicsSettings& settings, Choices choices, const GraphicsSettings& started)
    : m_settings(settings), m_started(started), m_choices(std::move(choices)) {
  for (int i = 0; i <= static_cast<int>(GraphicsRow::Defaults); ++i) {
    const auto row = static_cast<GraphicsRow>(i);
    if ((row != GraphicsRow::System || m_choices.systems.size() > 1) && (row != GraphicsRow::Window || !m_choices.windows.empty()) &&
        (m_choices.hasWindow || (row != GraphicsRow::Fullscreen && row != GraphicsRow::Window)))
      m_rows.push_back(row);
  }
}

std::vector<int> GraphicsPage::ValuesOf(GraphicsRow row) const {
  switch (row) {
    case GraphicsRow::Quality: return Steps(0, kMixed - 1, 1);
    case GraphicsRow::Window: {
      std::vector<int> all;
      for (const auto& [width, height] : m_choices.windows)
        all.push_back(width * kWidthUnit + height);
      return all;
    }
    case GraphicsRow::Shape: return ToList(kShapeChoices);
    case GraphicsRow::Lines: return ToList(kLineChoices);
    case GraphicsRow::Limit: return ToList(kFrameChoices);
    case GraphicsRow::Edges: return ToList(kEdgeChoices);
    case GraphicsRow::Textures: return ToList(kTextureChoices);
    case GraphicsRow::Shadows: return ToList(kShadowChoices);
    case GraphicsRow::Distance: return ToList(kDistanceChoices);
    case GraphicsRow::Field: return Steps(50, 90, 5);
    case GraphicsRow::Brightness: return Steps(50, 150, 5);
    case GraphicsRow::Bloom: return ToList(kBloomChoices);
    case GraphicsRow::Shake: return Steps(0, 100, 25);
    case GraphicsRow::Numbers: return Steps(0, 2, 1);
    case GraphicsRow::System: return Steps(0, static_cast<int>(m_choices.systems.size()) - 1, 1);
    case GraphicsRow::Defaults: return {};
    default: return {0, 1};
  }
}

int GraphicsPage::Get(GraphicsRow row) const {
  const GraphicsSettings& now = m_settings;
  switch (row) {
    case GraphicsRow::Quality: return static_cast<int>(FindQuality(now).value_or(kMixed));
    case GraphicsRow::Fullscreen: return now.isFullscreen;
    case GraphicsRow::Window: return now.windowWidth * kWidthUnit + now.windowHeight;
    case GraphicsRow::Shape: return now.shape;
    case GraphicsRow::Lines: return now.lines;
    case GraphicsRow::Limit: return now.mostFrames;
    case GraphicsRow::Wait: return now.waitsForScreen;
    case GraphicsRow::Edges: return now.edgeSamples;
    case GraphicsRow::Textures: return now.textureSamples;
    case GraphicsRow::Shadows: return now.shadowLines;
    case GraphicsRow::Distance: return now.moveDistance;
    case GraphicsRow::Field: return now.fieldOfView;
    case GraphicsRow::Brightness: return now.brightness;
    case GraphicsRow::Bloom: return now.bloom;
    case GraphicsRow::Blur: return now.hasBlur;
    case GraphicsRow::Reflections: return now.turnsReflections;
    case GraphicsRow::LavaGlow: return now.hasLavaGlow;
    case GraphicsRow::Shake: return now.shake;
    case GraphicsRow::Numbers: return now.shownNumbers;
    case GraphicsRow::System: {
      const auto found = std::find(m_choices.systems.begin(), m_choices.systems.end(), now.system);
      return found == m_choices.systems.end() ? 0 : static_cast<int>(found - m_choices.systems.begin());
    }
    case GraphicsRow::Defaults: break;
  }
  return 0;
}

void GraphicsPage::Set(GraphicsRow row, int value) {
  GraphicsSettings& now = m_settings;
  switch (row) {
    case GraphicsRow::Quality: SetQuality(now, static_cast<std::size_t>(value)); break;
    case GraphicsRow::Fullscreen: now.isFullscreen = value != 0; break;
    case GraphicsRow::Window:
      now.windowWidth = value / kWidthUnit;
      now.windowHeight = value % kWidthUnit;
      break;
    case GraphicsRow::Shape: now.shape = value; break;
    case GraphicsRow::Lines: now.lines = value; break;
    case GraphicsRow::Limit: now.mostFrames = value; break;
    case GraphicsRow::Wait: now.waitsForScreen = value != 0; break;
    case GraphicsRow::Edges: now.edgeSamples = value; break;
    case GraphicsRow::Textures: now.textureSamples = value; break;
    case GraphicsRow::Shadows: now.shadowLines = value; break;
    case GraphicsRow::Distance: now.moveDistance = value; break;
    case GraphicsRow::Field: now.fieldOfView = value; break;
    case GraphicsRow::Brightness: now.brightness = value; break;
    case GraphicsRow::Bloom: now.bloom = value; break;
    case GraphicsRow::Blur: now.hasBlur = value != 0; break;
    case GraphicsRow::Reflections: now.turnsReflections = value != 0; break;
    case GraphicsRow::LavaGlow: now.hasLavaGlow = value != 0; break;
    case GraphicsRow::Shake: now.shake = value; break;
    case GraphicsRow::Numbers: now.shownNumbers = value; break;
    case GraphicsRow::System: now.system = m_choices.systems[static_cast<std::size_t>(value)]; break;
    case GraphicsRow::Defaults: break;
  }
}

bool GraphicsPage::Step(int way, bool goesAround) {
  const std::vector<int> values = ValuesOf(Focus());
  if (values.empty() || !IsUsed(Focus()))
    return false;
  const int now = Get(Focus());
  // One that is not in the list, such as a window of any size, goes to the next one in it.
  const auto next = way > 0 ? std::upper_bound(values.begin(), values.end(), now) : std::lower_bound(values.begin(), values.end(), now);
  int wanted = 0;
  if (way > 0 ? next != values.end() : next != values.begin())
    wanted = way > 0 ? *next : *std::prev(next);
  else if (goesAround)
    wanted = way > 0 ? values.front() : values.back();
  else
    return false;
  if (wanted == now)
    return false;
  Set(Focus(), wanted);
  return true;
}

bool GraphicsPage::CanStep(GraphicsRow row, int way) const {
  const std::vector<int> values = ValuesOf(row);
  return IsUsed(row) && !values.empty() && (way > 0 ? Get(row) < values.back() : Get(row) > values.front());
}

GraphicsPage::Happened GraphicsPage::Update(float seconds, const LevelLinks::Buttons& buttons) {
  constexpr float kFirst = 0.4f, kNext = 0.09f; // seconds until a held button counts again
  constexpr std::uint32_t kUp = MenuButton::kUp | MenuButton::kStickUp, kDown = MenuButton::kDown | MenuButton::kStickDown,
                          kLeft = MenuButton::kLeft | MenuButton::kStickLeft, kRight = MenuButton::kRight | MenuButton::kStickRight,
                          kWays = kUp | kDown | kLeft | kRight;
  Happened happened;
  std::uint32_t felt = buttons.pressed;
  if ((buttons.pressed & kWays) != 0) {
    m_repeatsIn = kFirst;
  } else if ((buttons.held & kWays) != 0 && (m_repeatsIn -= seconds) <= 0) {
    m_repeatsIn = kNext;
    felt |= buttons.held & kWays;
  }
  if ((felt & MenuButton::kB) != 0) {
    happened.closed = true;
    return happened;
  }
  if ((felt & (kUp | kDown)) != 0) {
    m_focus = (m_focus + ((felt & kDown) != 0 ? 1 : m_rows.size() - 1)) % m_rows.size();
    happened.moved = true;
  } else if ((felt & (kLeft | kRight)) != 0) {
    happened.changed = Step((felt & kRight) != 0 ? 1 : -1, false);
  } else if ((felt & (MenuButton::kA | MenuButton::kStart)) != 0) {
    if (Focus() == GraphicsRow::Defaults) {
      happened.changed = !(m_settings == m_choices.usual);
      m_settings = m_choices.usual;
    } else {
      happened.changed = Step(1, true);
    }
  }
  return happened;
}

bool GraphicsPage::NeedsNewStart(GraphicsRow row) const {
  return (row == GraphicsRow::Edges && m_settings.edgeSamples != m_started.edgeSamples) ||
         (row == GraphicsRow::System && m_settings.system != m_started.system);
}

bool GraphicsPage::IsUsed(GraphicsRow row) const { return row != GraphicsRow::Window || !m_settings.isFullscreen; }

} // namespace vexxed
