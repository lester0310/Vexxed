#include "video/touch_overlay.hpp"

#include "video/picture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>

namespace vexxed {
namespace {

constexpr int kSize = 128;

// `cover`: how much of the pixel is filled, for a place from -1 to 1
Texture MakePicture(const std::function<float(float, float)>& cover) {
  Texture out{Texture::Format::I8, kSize, kSize, 1, std::vector<std::uint8_t>(TextureLevelSize(Texture::Format::I8, kSize, kSize))};
  for (int y = 0; y < kSize; ++y)
    for (int x = 0; x < kSize; ++x) { // GX_TF_I8: blocks of 8x4 pixels
      const int block = y / 4 * (kSize / 8) + x / 8;
      const auto place = [](int at) { return (static_cast<float>(at) + 0.5f) * 2 / kSize - 1; };
      out.pixels[static_cast<std::size_t>(block * 32 + y % 4 * 8 + x % 8)] = static_cast<std::uint8_t>(std::clamp(cover(place(x), place(y)), 0.0f, 1.0f) * 255);
    }
  return out;
}

// From full to nothing within about a pixel of the picture, which is a bit more than one of the screen
float Edge(float distance) { return 0.5f - distance * kSize / 3; }

struct Line {
  float x1, y1, x2, y2;
};
float DistanceTo(const Line& line, float x, float y) {
  const float dx = line.x2 - line.x1, dy = line.y2 - line.y1, length = dx * dx + dy * dy;
  const float along = length == 0 ? 0 : std::clamp(((x - line.x1) * dx + (y - line.y1) * dy) / length, 0.0f, 1.0f);
  return std::hypot(x - line.x1 - along * dx, y - line.y1 - along * dy);
}

std::vector<Line> LinesOf(TouchButton button) {
  switch (button) {
  case TouchButton::Jump: return {{0, -0.5f, 0, 0.5f}, {0, -0.5f, -0.38f, -0.1f}, {0, -0.5f, 0.38f, -0.1f}};
  case TouchButton::Crouch: return {{0, -0.5f, 0, 0.3f}, {0, 0.3f, -0.36f, -0.06f}, {0, 0.3f, 0.36f, -0.06f}, {-0.4f, 0.52f, 0.4f, 0.52f}};
  case TouchButton::Attack: return {{-0.2f, -0.5f, -0.5f, 0.35f}, {0.15f, -0.5f, -0.15f, 0.5f}, {0.5f, -0.35f, 0.2f, 0.5f}}; // the traces of claws
  case TouchButton::Claws: // a flame
    return {{0.05f, -0.6f, 0.38f, -0.05f}, {0.38f, -0.05f, 0.36f, 0.3f}, {0.36f, 0.3f, 0, 0.55f}, {0, 0.55f, -0.36f, 0.3f}, {-0.36f, 0.3f, -0.36f, -0.02f},
            {-0.36f, -0.02f, -0.2f, -0.22f}, {-0.2f, -0.22f, -0.1f, -0.05f}, {-0.1f, -0.05f, 0.05f, -0.6f}};
  case TouchButton::Look: // an eye
    return {{-0.6f, 0, -0.3f, -0.27f}, {-0.3f, -0.27f, 0, -0.36f}, {0, -0.36f, 0.3f, -0.27f}, {0.3f, -0.27f, 0.6f, 0}, {0.6f, 0, 0.3f, 0.27f},
            {0.3f, 0.27f, 0, 0.36f}, {0, 0.36f, -0.3f, 0.27f}, {-0.3f, 0.27f, -0.6f, 0}, {-0.05f, 0, 0.05f, 0}, {0, -0.05f, 0, 0.05f}};
  case TouchButton::Pause: return {{-0.2f, -0.38f, -0.2f, 0.38f}, {0.2f, -0.38f, 0.2f, 0.38f}};
  case TouchButton::Up: return {{-0.36f, 0.18f, 0, -0.22f}, {0, -0.22f, 0.36f, 0.18f}};
  case TouchButton::Down: return {{-0.36f, -0.18f, 0, 0.22f}, {0, 0.22f, 0.36f, -0.18f}};
  case TouchButton::Left: return {{0.18f, -0.36f, -0.22f, 0}, {-0.22f, 0, 0.18f, 0.36f}};
  case TouchButton::Right: return {{-0.18f, -0.36f, 0.22f, 0}, {0.22f, 0, -0.18f, 0.36f}};
  case TouchButton::A: return {{-0.36f, 0.45f, 0, -0.45f}, {0, -0.45f, 0.36f, 0.45f}, {-0.22f, 0.12f, 0.22f, 0.12f}};
  case TouchButton::B:
    return {{-0.28f, -0.45f, -0.28f, 0.45f}, {-0.28f, -0.45f, 0.1f, -0.45f}, {0.1f, -0.45f, 0.25f, -0.33f}, {0.25f, -0.33f, 0.25f, -0.15f}, {0.25f, -0.15f, 0.1f, -0.02f},
            {-0.28f, -0.02f, 0.1f, -0.02f}, {0.1f, -0.02f, 0.3f, 0.12f}, {0.3f, 0.12f, 0.3f, 0.32f}, {0.3f, 0.32f, 0.12f, 0.45f}, {0.12f, 0.45f, -0.28f, 0.45f}};
  case TouchButton::X: return {{-0.32f, -0.42f, 0.32f, 0.42f}, {0.32f, -0.42f, -0.32f, 0.42f}};
  case TouchButton::Y: return {{-0.34f, -0.44f, 0, 0.02f}, {0.34f, -0.44f, 0, 0.02f}, {0, 0.02f, 0, 0.46f}};
  case TouchButton::L: return {{-0.22f, -0.45f, -0.22f, 0.45f}, {-0.22f, 0.45f, 0.28f, 0.45f}};
  case TouchButton::R:
    return {{-0.26f, -0.45f, -0.26f, 0.45f}, {-0.26f, -0.45f, 0.12f, -0.45f}, {0.12f, -0.45f, 0.28f, -0.3f}, {0.28f, -0.3f, 0.28f, -0.14f}, {0.28f, -0.14f, 0.12f, 0},
            {0.12f, 0, -0.26f, 0}, {0.04f, 0, 0.3f, 0.45f}};
  }
  return {};
}

// That of the controller, because the game says "press A" and shows its buttons
std::optional<TouchButton> LetterOf(TouchButton button) {
  switch (button) {
  case TouchButton::Jump: return TouchButton::A;
  case TouchButton::Attack: return TouchButton::B;
  case TouchButton::Crouch: return TouchButton::L;
  case TouchButton::Claws: return TouchButton::R;
  case TouchButton::Look: return TouchButton::X;
  default: return std::nullopt;
  }
}

struct Pictures {
  Texture disc = MakePicture([](float x, float y) { return Edge(std::hypot(x, y) - 0.96f); });
  Texture ring = MakePicture([](float x, float y) { return Edge(std::abs(std::hypot(x, y) - 0.93f) - 0.03f); });
  std::array<Texture, kTouchButtons> signs;

  Pictures() {
    for (std::size_t i = 0; i < kTouchButtons; ++i)
      signs[i] = MakePicture([lines = LinesOf(static_cast<TouchButton>(i))](float x, float y) {
        float nearest = 2;
        for (const Line& line : lines)
          nearest = std::min(nearest, DistanceTo(line, x, y));
        return Edge(nearest - 0.075f);
      });
  }
};

void DrawRound(const Texture& picture, float x, float y, float radius, float opacity, const Vector& color) {
  DrawPicture(picture, {x - radius, y - radius, x + radius, y + radius}, {0, 0, 1, 1}, opacity, color);
}

} // namespace

void DrawTouchControls(const TouchControls& touch) {
  if (!touch.IsShown())
    return;
  static const Pictures pictures;
  constexpr Vector kDark{0.05f, 0.06f, 0.12f}, kHeld{0.35f, 0.65f, 1}, kBright{1, 1, 1};
  if (const auto stick = touch.GetStick()) {
    const float strength = stick->isHeld ? 1 : 0.6f;
    DrawRound(pictures.disc, stick->x, stick->y, TouchControls::kStickRadius, 0.25f * strength, kDark);
    DrawRound(pictures.ring, stick->x, stick->y, TouchControls::kStickRadius, 0.5f * strength, kBright);
    DrawRound(pictures.disc, stick->x + stick->thumbX, stick->y + stick->thumbY, 25, 0.5f * strength, stick->isHeld ? kHeld : kBright);
  }
  for (const auto& [button, x, y, radius] : touch.Places()) {
    const bool isHeld = touch.IsHeld(button);
    DrawRound(pictures.disc, x, y, radius, isHeld ? 0.55f : 0.35f, isHeld ? kHeld : kDark);
    DrawRound(pictures.ring, x, y, radius, 0.5f, kBright);
    DrawRound(pictures.signs[static_cast<std::size_t>(button)], x, y, radius, 0.85f, kBright);
    if (const auto letter = LetterOf(button)) {
      const float side = radius * 0.72f;
      DrawRound(pictures.disc, x + side, y - side, 12, 0.7f, kDark);
      DrawRound(pictures.signs[static_cast<std::size_t>(*letter)], x + side, y - side, 13, 0.9f, kBright);
    }
  }
}

} // namespace vexxed
