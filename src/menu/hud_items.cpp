#include "hud_items.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kSlideIn = 0.2f, kSlideOut = 1.0f; // seconds

// From one number to the other: slow at both ends
float Ease(float from, float to, float part) { return from + (to - from) * (1 - std::cos(part * kPi)) / 2; }

} // namespace

void HudItems::Slide::Update(bool isHidden, float seconds) {
  part = std::clamp(part + (isHidden ? -seconds / kSlideOut : seconds / kSlideIn), 0.0f, 1.0f);
}

float HudItems::Slide::Between(float hidden, float shown) const { return Ease(hidden, shown, part); }

float HudItems::Random(float low, float high) {
  return low + (high - low) * static_cast<float>(m_random() - std::minstd_rand::min()) /
                   static_cast<float>(std::minstd_rand::max() - std::minstd_rand::min());
}

void HudItems::Update(const HudValues& values, float seconds) {
  m_items.clear();
  m_slide.Update(values.isHidden, seconds);
  const int counts[] = {values.hearts, values.jars, values.shards};
  for (std::size_t i = 0; i < std::size(m_counters); ++i)
    UpdateCounter(m_counters[i], counts[i], seconds);
  UpdateHealth(values, seconds);
  if (m_slide.part <= 0)
    m_items.clear();
}

// CInventoryCounter: a number that grows flies to its place.
void HudItems::UpdateCounter(Counter& counter, int value, float seconds) {
  constexpr float kHidden = -0.2f, kShown = 0.14f, kScale = 0.8f, kFlight = 0.4f;
  counter.changed = std::min((value > counter.value ? 0 : counter.changed) + seconds / kFlight, 1.0f);
  counter.value = value;
  const float y = m_slide.Between(kHidden, kShown), scale = Ease(2, 1, counter.changed);
  m_items.push_back({counter.kind, counter.x, y, kScale, kScale});
  m_items.push_back({HudItem::Kind::Number, counter.x + Ease(0.04f, 0.01f, counter.changed), y + Ease(0.04f, 0, counter.changed), scale, scale,
                     {250 / 255.0f, 200 / 255.0f, 10 / 255.0f}, counter.changed, value});
}

// CHealthMeter: a ring with a piece for each point of health. The last piece flashes.
void HudItems::UpdateHealth(const HudValues& values, float seconds) {
  constexpr float kHidden = -0.142f, kShown = 0.142f, kY = 0.842f, kScale = 0.79f, kFlight = 0.3f;
  constexpr struct { float x, y, scale; } kPieces[] = {{0.04187f, 0.02291f, 1}, {0.0158f, 0.05609f, 0.92f}, {-0.01817f, 0.05767f, 0.8f},
                                                       {-0.04345f, 0.02765f, 0.71f}, {-0.04977f, -0.01185f, 0.61f}, {-0.03792f, -0.04424f, 0.55f}};
  constexpr struct { float seconds, opacity; } kFlash[] = {{0, 1}, {0.25f, 1}, {0.15f, 0.6f}, {0.3f, 0}};
  float x = m_slide.Between(kHidden, kShown), y = kY;
  if (values.air && values.air->left <= 2) { // it shakes when the air is nearly gone
    x += Random(-0.005f, 0.005f);
    y += Random(-0.005f, 0.005f);
  }
  m_items.push_back({HudItem::Kind::Meter, x, y, kScale, kScale});

  const int count = std::clamp(static_cast<int>(values.health), 0, static_cast<int>(std::size(kPieces)));
  if (count != 1) {
    m_flash = 0;
  } else if (m_flash == 0 || (m_flashTime -= seconds) <= 0) {
    m_flash = m_flash % 3 + 1;
    m_flashTime = kFlash[m_flash].seconds;
  }
  const float opacity = m_flash == 0 ? 1 : kFlash[m_flash].opacity * std::sin(m_flashTime * kPi / kFlash[m_flash].seconds);
  for (int i = 0; i < count; ++i) {
    const auto& piece = kPieces[i];
    const float green = static_cast<float>((i + 1) * 255 / 6) / 255; // from red to yellow
    m_items.push_back({HudItem::Kind::Wedge, x + piece.x, y + piece.y, piece.scale * kScale, piece.scale * kScale, {1, green, 0}, opacity});
  }

  m_livesChanged = std::min((values.lives != m_lives ? 0 : m_livesChanged) + seconds / kFlight, 1.0f);
  m_lives = values.lives;
  m_livesOpacity = std::min(m_livesOpacity + seconds, 1.0f);
  const float size = Ease(8, 0.9f, m_livesChanged);
  m_items.push_back({HudItem::Kind::Number, Ease(0.25f, x + 0.01501f, m_livesChanged), Ease(0.45f, y - 0.06241f, m_livesChanged), size, size,
                     {1, 1, 1}, Ease(0, 1, m_livesChanged) * m_livesOpacity, values.lives});

  if (values.air)
    return UpdateAir(*values.air, x, y, seconds);
  m_airShown = 0;
  m_bubbles.clear();
}

// A bubble that goes around the meter while his air lasts, and leaves small ones behind
void HudItems::UpdateAir(const HudValues::Air& air, float x, float y, float seconds) {
  constexpr float kRadiusX = 0.79f * 0.09f, kRadiusY = 0.79f * 0.12f, kOpacity = 0.98f, kLongest = 2;
  std::erase_if(m_bubbles, [&](Bubble& bubble) { return (bubble.age += seconds) > kLongest; });
  for (Bubble& bubble : m_bubbles) {
    bubble.y -= bubble.rising * seconds;
    bubble.opacity = std::max(bubble.opacity - bubble.fading * seconds, 0.001f);
    bubble.scale += bubble.growing * seconds;
  }
  m_airShown = std::min(m_airShown + seconds * 2, 1.0f);
  const float angle = -2 * kPi * air.left / air.total, atX = std::cos(angle) * kRadiusX, atY = std::sin(angle) * kRadiusY;
  const float scale = Ease(8, 1, m_airShown);
  m_items.push_back({HudItem::Kind::Air, x + atX, y + atY, scale * 0.96f, scale * 1.2f, {1, 1, 1}, Ease(0, kOpacity, m_airShown)});
  for (const Bubble& bubble : m_bubbles)
    m_items.push_back({HudItem::Kind::Air, x + bubble.x, y + bubble.y, bubble.scale * 0.6f, bubble.scale * 0.6f, {1, 1, 1}, bubble.opacity * kOpacity});

  const std::size_t most = air.left <= 2 ? 15 : 10;
  if (m_bubbles.size() < most && ((m_untilBubble -= seconds) <= 0 || air.left <= 1))
    AddBubble(air, atX, atY);
}

void HudItems::AddBubble(const HudValues::Air& air, float x, float y) {
  constexpr float kLongest = 2;
  const float part = air.left / air.total;
  const bool isLate = air.left <= 2;
  Bubble bubble{x, y, isLate ? Random(0.8f, 1.1f) : (1 - part) * 0.5f + Random(0.1f, 0.4f), 0.9f, Random(0.4f, 0.8f) * (2 - part), 0, 0, 0};
  if (isLate) { // then they come from the middle
    const float angle = Random(1.5f * kPi, 2 * kPi), distance = Random(0.05f, 0.07f);
    bubble.x = std::cos(angle) * distance;
    bubble.y = std::sin(angle) * distance;
  }
  bubble.x += Random(-0.015f, 0.015f);
  bubble.y += Random(-0.015f, 0.015f);
  bubble.fading = bubble.opacity / (std::max(kLongest - bubble.age, 0.1f) * 1.5f);
  bubble.growing = Random(0.2f, 0.5f);
  bubble.rising = Random(0.05f, 0.16f) * (2 - part);
  m_bubbles.push_back(bubble);
  m_untilBubble = isLate ? 0 : std::max(air.total / 60 * (part + 0.2f), 0.01f);
}

} // namespace vexxed
