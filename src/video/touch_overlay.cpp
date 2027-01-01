#include "video/touch_overlay.hpp"

#include "mods/picture_file.hpp"
#include "video/picture.hpp"

#ifdef __ANDROID__
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

namespace vexxed {
namespace {

constexpr int kSize = 256; // Attack is this many pixels wide on a phone
constexpr float kPi = 3.14159265f;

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
  case TouchButton::Camera: // it goes around to his back: most of a circle, and the head of an arrow
    return {{0.5f, 0, 0.35f, 0.35f}, {0.35f, 0.35f, 0, 0.5f}, {0, 0.5f, -0.35f, 0.35f}, {-0.35f, 0.35f, -0.5f, 0}, {-0.5f, 0, -0.35f, -0.35f},
            {-0.35f, -0.35f, 0, -0.5f}, {0, -0.5f, 0.3f, -0.4f}, {0.3f, -0.4f, 0.04f, -0.2f}, {0.3f, -0.4f, 0.22f, -0.7f}};
  case TouchButton::Fly: // two wings
    return {{0, 0.3f, 0.3f, -0.05f}, {0.3f, -0.05f, 0.42f, -0.42f}, {0.42f, -0.42f, 0.66f, 0.18f}, {0.66f, 0.18f, 0.36f, 0.12f}, {0.36f, 0.12f, 0, 0.3f},
            {0, 0.3f, -0.3f, -0.05f}, {-0.3f, -0.05f, -0.42f, -0.42f}, {-0.42f, -0.42f, -0.66f, 0.18f}, {-0.66f, 0.18f, -0.36f, 0.12f}, {-0.36f, 0.12f, 0, 0.3f}};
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

// A part of a ring, around its top: `part` of the whole, less a gap at each end
Texture MakeArc(float part) {
  return MakePicture([half = part * kPi - 0.09f](float x, float y) {
    const float away = std::abs(std::atan2(x, -y));
    return std::min(Edge(std::abs(std::hypot(x, y) - 0.92f) - 0.045f), Edge((away - half) * 0.92f));
  });
}

struct Sheet { // the pictures of a short film, side by side and in rows
  Texture picture;
  int columns = 1, rows = 1;
  float perSecond = 30;
};

struct Pictures {
  Texture disc = MakePicture([](float x, float y) { return Edge(std::hypot(x, y) - 0.96f); });
  Texture ring = MakePicture([](float x, float y) { return Edge(std::abs(std::hypot(x, y) - 0.95f) - 0.022f); });
  Texture classicRing = MakePicture([](float x, float y) { return Edge(std::abs(std::hypot(x, y) - 0.93f) - 0.03f); });
  Texture dashes = MakePicture([](float x, float y) {
    const float turn = std::fmod(std::atan2(y, x) + kPi, kPi / 10) - kPi / 20; // twenty of them
    return std::min(Edge(std::abs(std::hypot(x, y) - 0.95f) - 0.018f), Edge((std::abs(turn) - kPi / 34) * 0.95f));
  });
  Texture glow = MakePicture([](float x, float y) { // brightest in the middle, nothing at the edge
    const float rest = std::max(1 - std::hypot(x, y), 0.0f);
    return rest * rest;
  });
  Texture halo = MakePicture([](float x, float y) { // a soft ring
    const float off = (std::hypot(x, y) - 0.72f) / 0.26f;
    return std::max(1 - off * off, 0.0f);
  });
  Texture drag = MakePicture([](float x, float y) { // a finger that goes to both sides
    float nearest = std::hypot(x, y) - 0.12f;
    for (const Line& line : {Line{0.35f, -0.25f, 0.62f, 0}, Line{0.62f, 0, 0.35f, 0.25f}})
      nearest = std::min(nearest, DistanceTo(line, std::abs(x), y));
    return Edge(nearest - 0.075f);
  });
  std::array<Texture, kTouchButtons> signs;
  std::map<int, Texture> arcs; // by how many make a ring

  // From the folder of the player. A picture that is not there has no width.
  std::array<Texture, static_cast<std::size_t>(TouchIcon::Count)> icons;
  Sheet shardRing{{}, 8, 3, 20}, shardFlame{{}, 8, 6, 30};

  Pictures() {
    for (std::size_t i = 0; i < kTouchButtons; ++i)
      signs[i] = MakePicture([lines = LinesOf(static_cast<TouchButton>(i))](float x, float y) {
        float nearest = 2;
        for (const Line& line : lines)
          nearest = std::min(nearest, DistanceTo(line, x, y));
        return Edge(nearest - 0.075f);
      });
  }
  const Texture& Arc(int parts) {
    const auto found = arcs.find(parts);
    return found != arcs.end() ? found->second : arcs.emplace(parts, MakeArc(1.0f / static_cast<float>(parts))).first->second;
  }
};
Pictures& AllPictures() {
  static Pictures pictures;
  return pictures;
}

constexpr Vector kDark{0.04f, 0.024f, 0.08f}, kHeld{0.35f, 0.65f, 1}, kBright{1, 1, 1}, kGold{1, 0.69f, 0.18f}, kBlue{0.42f, 0.66f, 1},
    kShard{0.76f, 0.36f, 1};
constexpr Vector ColorOf(TouchColor color) {
  switch (color) {
  case TouchColor::Jump: return {0.44f, 0.77f, 1};
  case TouchColor::Ground: return {1, 0.71f, 0.29f};
  case TouchColor::Water: return {0.25f, 0.9f, 0.86f};
  case TouchColor::Power: return kGold;
  case TouchColor::Fire: return {1, 0.54f, 0.16f};
  case TouchColor::Stone: return {1, 0.42f, 0.3f};
  default: return {0.64f, 0.55f, 1};
  }
}

// How strongly everything is drawn: the setting of the player, from 0 to 1
float strengthOfAll = 1;

void DrawRound(const Texture& picture, float x, float y, float radius, float opacity, const Vector& color = kBright, float turn = 0) {
  if (opacity > 0 && radius > 0)
    DrawTurnedPicture(picture, {x - radius, y - radius, x + radius, y + radius}, {0, 0, 1, 1}, turn, opacity * strengthOfAll, color);
}
// Only what lies below `level` of its height, from 0 to 1
void DrawFilled(const Texture& picture, float x, float y, float radius, float level, float opacity, const Vector& color) {
  if (level > 0 && opacity > 0)
    DrawPicture(picture, {x - radius, y + radius - 2 * radius * level, x + radius, y + radius}, {0, 1 - level, 1, 1}, opacity * strengthOfAll, color);
}
void DrawFrame(const Sheet& sheet, float time, float x, float y, float radius, float opacity, float turn = 0) {
  const int count = sheet.columns * sheet.rows, frame = static_cast<int>(time * sheet.perSecond) % count;
  const float u = static_cast<float>(frame % sheet.columns) / static_cast<float>(sheet.columns), v = static_cast<float>(frame / sheet.columns) / static_cast<float>(sheet.rows);
  const float inX = 0.5f / static_cast<float>(sheet.picture.width), inY = 0.5f / static_cast<float>(sheet.picture.height); // not into the next one
  DrawTurnedPicture(sheet.picture, {x - radius, y - radius, x + radius, y + radius},
                    {u + inX, v + inY, u + 1.0f / static_cast<float>(sheet.columns) - inX, v + 1.0f / static_cast<float>(sheet.rows) - inY}, turn, opacity * strengthOfAll);
}
// A soft line from one place to another
void DrawBeam(const Texture& glow, float x1, float y1, float x2, float y2, float width, float opacity, const Vector& color) {
  const float length = std::hypot(x2 - x1, y2 - y1), x = (x1 + x2) / 2, y = (y1 + y2) / 2;
  if (length > 1)
    DrawTurnedPicture(glow, {x - length / 2 - width, y - width, x + length / 2 + width, y + width}, {0, 0, 1, 1}, std::atan2(y2 - y1, x2 - x1), opacity * strengthOfAll, color);
}

float Wave(float time, float perSecond) { return 0.5f + 0.5f * std::sin(time * perSecond * 2 * kPi); }

// How a button looks between frames. The picture changes a moment after the situation, so that it does not flicker when he only
// touches the ground, and then it springs in.
struct Look {
  TouchIcon shown = TouchIcon::Count, coming = TouchIcon::Count;
  float waited = 0, sinceChange = 1, sincePress = 1, sinceRefusal = 1, sink = 0;
  bool wasHeld = false;

  void Update(TouchIcon now, bool isHeld, bool isFaded, bool atOnce, float passed) {
    constexpr float kWait = 0.1f;
    waited = now == coming ? waited + passed : 0;
    coming = now;
    if (shown != now && (atOnce || waited >= kWait || shown == TouchIcon::Count)) {
      sinceChange = shown == TouchIcon::Count ? 1 : 0;
      shown = now;
    }
    if (isHeld && !wasHeld)
      (isFaded ? sinceRefusal : sincePress) = 0;
    wasHeld = isHeld;
    sinceChange += passed, sincePress += passed, sinceRefusal += passed;
    sink += ((isHeld ? 1.0f : 0.0f) - sink) * std::min(passed * 22, 1.0f);
  }
  float Scale() const { return (1 - 0.08f * sink) * (1 + 0.16f * std::max(1 - sinceChange / 0.22f, 0.0f)); }
  float Shake() const { return sinceRefusal < 0.3f ? std::sin(sinceRefusal * 60) * 3 * (1 - sinceRefusal / 0.3f) : 0; }
};

struct State {
  float time = 0;
  std::array<Look, 4> looks; // Jump, Attack, Crouch, Claws
  Look fly;
  int flicks = 0;
  float sinceFlick = 1, sinceIgnite = 1, stickScale = 0.7f, shownPower = 0;
  bool wasBurning = false;
};

// One of the big buttons, with the picture of what it does now
void DrawAction(Pictures& pictures, const Look& look, const TouchControls::Place& place, const Vector& color, bool isFaded, bool isHot, float time) {
  const float x = place.x + look.Shake(), y = place.y, radius = place.radius * look.Scale(), strength = isFaded ? 0.42f : 1;
  if (isHot) // a flick goes here
    DrawRound(pictures.halo, x, y, radius * 1.5f, 0.45f + 0.35f * Wave(time, 2.2f), color);
  DrawRound(pictures.disc, x, y, radius, 0.5f * (isFaded ? 0.7f : 1), kDark);
  DrawRound(pictures.glow, x, y, radius, (0.2f + 0.35f * look.sink) * strength, color);
  const Texture* const icon = look.shown < TouchIcon::Count ? &pictures.icons[static_cast<std::size_t>(look.shown)] : nullptr;
  if (icon && icon->width)
    DrawRound(*icon, x, y, radius * 1.04f, strength);
  else
    DrawRound(pictures.signs[static_cast<std::size_t>(place.button)], x, y, radius, 0.9f * strength, color);
  DrawRound(pictures.ring, x, y, radius, 0.9f * strength, color);
  DrawRound(pictures.dashes, x, y, radius * 1.13f, 0.4f * strength, color, time * (isHot ? 1.6f : 0.35f));
  if (look.sincePress < 0.4f) { // a ring that runs away from the finger
    const float part = look.sincePress / 0.4f;
    DrawRound(pictures.ring, x, y, radius * (1 + 0.55f * part), 0.8f * (1 - part), kBright);
  }
}

// The power of his claws, as a button: it fills from below, its rim has a part for each 100 points, and it calls when it is full.
void DrawPower(Pictures& pictures, State& state, const Look& look, const TouchControls::Place& place, const TouchHints& hints) {
  const float x = place.x + look.Shake(), y = place.y, radius = place.radius * look.Scale(), time = state.time;
  const float strength = hints.powerFaded ? 0.4f : 1, part = std::clamp(state.shownPower / static_cast<float>(hints.powerParts), 0.0f, 1.0f);
  const Vector color = hints.isBurning ? kBlue : kGold;
  if (hints.canIgnite)
    DrawRound(pictures.halo, x, y, radius * 1.55f, 0.5f + 0.4f * Wave(time, 1.6f), kGold);
  if (hints.isBurning)
    DrawRound(pictures.halo, x, y, radius * 1.45f, 0.35f + 0.2f * Wave(time, 4.3f), {1, 0.54f, 0.16f});
  DrawRound(pictures.disc, x, y, radius, 0.5f, kDark);
  DrawFilled(pictures.disc, x, y, radius * 0.94f, part, 0.4f * strength, hints.isBurning ? Vector{1, 0.54f, 0.16f} : kGold);
  const Texture& claws = pictures.icons[static_cast<std::size_t>(TouchIcon::Claws)], &ignite = pictures.icons[static_cast<std::size_t>(TouchIcon::Ignite)];
  if ((hints.canIgnite || hints.isBurning) && ignite.width)
    DrawRound(ignite, x, y, radius * (1.05f + (hints.canIgnite ? 0.05f * Wave(time, 1.6f) : 0)), strength);
  else if (claws.width) { // grey, and in its colors up to where the power stands
    DrawRound(claws, x, y, radius * 1.04f, 0.55f * strength, {0.45f, 0.45f, 0.5f});
    DrawFilled(claws, x, y, radius * 1.04f, part, strength, kBright);
  } else
    DrawRound(pictures.signs[static_cast<std::size_t>(TouchButton::Claws)], x, y, radius, (0.35f + 0.6f * part) * strength, color);
  const Texture& arc = pictures.Arc(hints.powerParts);
  for (int i = 0; i < hints.powerParts; ++i) {
    const float full = std::clamp(state.shownPower - static_cast<float>(i), 0.0f, 1.0f), turn = (static_cast<float>(i) + 0.5f) * 2 * kPi / static_cast<float>(hints.powerParts);
    DrawRound(arc, x, y, radius * 1.1f, 0.55f * strength, kDark, turn);
    DrawRound(arc, x, y, radius * 1.1f, full * strength, color, turn);
  }
  if (look.sincePress < 0.4f)
    DrawRound(pictures.ring, x, y, radius * (1 + 0.55f * look.sincePress / 0.4f), 0.8f * (1 - look.sincePress / 0.4f), kBright);
  if (state.sinceIgnite < 0.6f) // the fire takes
    DrawRound(pictures.halo, x, y, radius * (1.2f + 2.2f * state.sinceIgnite), 1 - state.sinceIgnite / 0.6f, {1, 0.75f, 0.3f});
}

// A shard of the game: its ring, and the flame in its middle, which the thumb drags. The harder he runs, the larger it burns.
void DrawStick(Pictures& pictures, State& state, const TouchControls::Stick& stick, float passed) {
  constexpr float kRadius = TouchControls::kStickRadius;
  const float push = std::min(std::hypot(stick.thumbX, stick.thumbY) / kRadius, 1.0f), time = state.time;
  state.stickScale += ((stick.isHeld ? 1.0f : 0.7f) - state.stickScale) * std::min(passed * 14, 1.0f);
  const float scale = state.stickScale, strength = stick.isHeld ? 1 : 0.7f, x = stick.x, y = stick.y;
  const float flameX = x + stick.thumbX, flameY = y + stick.thumbY, flame = (stick.isHeld ? 0.7f + push * 0.95f : 1) * scale;
  const bool runs = stick.isHeld && push > 0.8f;
  DrawRound(pictures.glow, x, y, kRadius * scale * 1.1f, 0.22f * strength, {0.42f, 0.14f, 0.78f});
  if (pictures.shardRing.picture.width)
    DrawFrame(pictures.shardRing, time, x, y, kRadius * scale / 0.75f, strength);
  else {
    DrawRound(pictures.ring, x, y, kRadius * scale, 0.8f * strength, kShard);
    DrawRound(pictures.dashes, x, y, kRadius * scale * 0.86f, 0.5f * strength, kShard, -time * 0.8f);
  }
  if (runs) { // the rim flares where he runs to, and fire trails behind the flame
    const float turn = std::atan2(stick.thumbY, stick.thumbX);
    DrawRound(pictures.glow, x + std::cos(turn) * kRadius, y + std::sin(turn) * kRadius, kRadius * 0.6f, 0.5f + 0.3f * Wave(time, 5), {1, 0.85f, 0.54f});
    DrawBeam(pictures.glow, x + stick.thumbX * 0.2f, y + stick.thumbY * 0.2f, flameX, flameY, kRadius * 0.24f, 0.7f, {1, 0.6f, 0.2f});
  }
  if (pictures.shardFlame.picture.width)
    DrawFrame(pictures.shardFlame, time, flameX, flameY, kRadius * 0.66f * flame, strength);
  else {
    DrawRound(pictures.glow, flameX, flameY, kRadius * 0.7f * flame * (0.94f + 0.06f * Wave(time, 7)), 0.9f * strength, {1, 0.62f, 0.15f});
    DrawRound(pictures.glow, flameX, flameY, kRadius * 0.34f * flame, strength, {1, 0.96f, 0.7f});
  }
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

// A button for each one of a controller, with its letter: the style of a computer with a touchscreen
void DrawClassic(const Pictures& pictures, const TouchControls& touch) {
  constexpr Vector kDark{0.05f, 0.06f, 0.12f};
  if (const auto stick = touch.GetStick()) {
    const float strength = stick->isHeld ? 1 : 0.6f;
    DrawRound(pictures.disc, stick->x, stick->y, TouchControls::kStickRadius, 0.25f * strength, kDark);
    DrawRound(pictures.classicRing, stick->x, stick->y, TouchControls::kStickRadius, 0.5f * strength, kBright);
    DrawRound(pictures.disc, stick->x + stick->thumbX, stick->y + stick->thumbY, 25, 0.5f * strength, stick->isHeld ? kHeld : kBright);
  }
  for (const auto& [button, x, y, radius] : touch.Places()) {
    const bool isHeld = touch.IsHeld(button);
    DrawRound(pictures.disc, x, y, radius, isHeld ? 0.55f : 0.35f, isHeld ? kHeld : kDark);
    DrawRound(pictures.classicRing, x, y, radius, 0.5f, kBright);
    DrawRound(pictures.signs[static_cast<std::size_t>(button)], x, y, radius, 0.85f, kBright);
    if (const auto letter = LetterOf(button)) {
      const float side = radius * 0.72f;
      DrawRound(pictures.disc, x + side, y - side, 12, 0.7f, kDark);
      DrawRound(pictures.signs[static_cast<std::size_t>(*letter)], x + side, y - side, 13, 0.9f, kBright);
    }
  }
}

float signTime = 0; // for the signs in texts, which also move while no level runs

// The button whose sign is shown if the picture of the move is missing
TouchButton SignFor(TouchIcon icon) {
  if (icon == TouchIcon::Fly)
    return TouchButton::Fly;
  switch (ColorOf(icon)) {
  case TouchColor::Jump: case TouchColor::Stone: return TouchButton::Jump;
  case TouchColor::Power: return TouchButton::Claws;
  default: break;
  }
  switch (icon) {
  case TouchIcon::HopOut: return TouchButton::Jump;
  case TouchIcon::Crouch: case TouchIcon::GroundBlast: case TouchIcon::Dive: return TouchButton::Crouch;
  default: return TouchButton::Attack;
  }
}

void DrawSign(Pictures& pictures, TouchSign sign, float x, float y, float radius, float opacity) {
  if (sign == TouchSign::Stick) {
    DrawRound(pictures.glow, x, y, radius * 1.1f, 0.4f * opacity, {0.42f, 0.14f, 0.78f});
    if (pictures.shardRing.picture.width)
      DrawFrame(pictures.shardRing, signTime, x, y, radius / 0.75f, opacity);
    else
      DrawRound(pictures.classicRing, x, y, radius, 0.9f * opacity, kShard);
    if (pictures.shardFlame.picture.width)
      DrawFrame(pictures.shardFlame, signTime, x, y, radius * 0.75f, opacity);
    else
      DrawRound(pictures.glow, x, y, radius * 0.7f, opacity, {1, 0.75f, 0.3f});
    return;
  }
  if (sign == TouchSign::Tap) { // a finger touches, and a ring runs away from it
    const float part = std::fmod(signTime, 1.0f);
    DrawRound(pictures.disc, x, y, radius * 0.36f, 0.95f * opacity);
    DrawRound(pictures.classicRing, x, y, radius * (0.4f + 0.7f * part), (1 - part) * opacity);
    return;
  }
  DrawRound(pictures.disc, x, y, radius, 0.55f * opacity, kDark);
  DrawRound(pictures.classicRing, x, y, radius, 0.6f * opacity);
  DrawRound(sign == TouchSign::Drag ? pictures.drag : pictures.signs[static_cast<std::size_t>(sign == TouchSign::Left ? TouchButton::Left : TouchButton::Right)], x, y, radius,
            0.95f * opacity);
}

} // namespace

void DrawTouchPicture(const ActionPicture& picture, float x, float y, float radius, float opacity) {
  Pictures& pictures = AllPictures();
  strengthOfAll = 1;
  if (const TouchSign* const sign = std::get_if<TouchSign>(&picture))
    return DrawSign(pictures, *sign, x, y, radius, opacity);
  const TouchIcon icon = std::get<TouchIcon>(picture);
  const Vector color = ColorOf(ColorOf(icon));
  DrawRound(pictures.disc, x, y, radius, 0.7f * opacity, kDark);
  DrawRound(pictures.glow, x, y, radius, 0.3f * opacity, color);
  if (const Texture& painted = pictures.icons[static_cast<std::size_t>(icon)]; painted.width)
    DrawRound(painted, x, y, radius * 1.04f, opacity);
  else
    DrawRound(pictures.signs[static_cast<std::size_t>(SignFor(icon))], x, y, radius, 0.95f * opacity, color);
  DrawRound(pictures.classicRing, x, y, radius, 0.9f * opacity, color);
}

void DrawTouchAnswer(const TouchAnswer& answer) {
  DrawPicture(AllPictures().glow, {answer.left - 12, answer.top - 8, answer.right + 12, answer.bottom + 8}, {0, 0, 1, 1}, 0.45f + 0.25f * Wave(signTime, 0.8f), kGold);
}

void LoadTouchPictures(const std::filesystem::path& folder) {
  Pictures& pictures = AllPictures();
  const auto read = [&](const char* name, Texture& into) {
    std::string problem;
    const std::string fileName = std::string(name) + ".png";
    auto file = ReadWholeFile(folder / fileName, problem);
#ifdef __ANDROID__
    std::size_t size = 0;
    if (void* const own = file ? nullptr : SDL_LoadFile(("touch-icons/" + fileName).c_str(), &size)) { // in the app itself
      const auto* const bytes = static_cast<const std::uint8_t*>(own);
      file.emplace(bytes, bytes + size);
      SDL_free(own);
    }
#endif
    if (const auto picture = file ? PictureFile::Read(*file, problem) : std::nullopt)
      into = picture->ToTexture();
  };
  for (std::size_t i = 0; i < pictures.icons.size(); ++i)
    read(kTouchIconNames[i], pictures.icons[i]);
  read("stick-ring", pictures.shardRing.picture);
  read("stick-flame", pictures.shardFlame.picture);
}

void DrawTouchControls(const TouchControls& touch, float passed) {
  signTime += passed;
  if (!touch.IsShown())
    return;
  static State state;
  Pictures& pictures = AllPictures();
  strengthOfAll = touch.Opacity();
  if (touch.GetStyle() == TouchControls::Style::Classic)
    return DrawClassic(pictures, touch);
  const TouchHints& hints = touch.Hints();
  if (!hints.hasVexx)
    return; // a movie, or nothing yet
  state.time += passed;
  if (const auto stick = touch.GetStick(); stick && !hints.isWatching)
    DrawStick(pictures, state, *stick, passed);

  const auto flick = touch.GetFlick();
  state.sinceFlick = touch.Flicks() != std::exchange(state.flicks, touch.Flicks()) ? 0 : state.sinceFlick + passed;
  state.sinceIgnite = hints.isBurning && !std::exchange(state.wasBurning, hints.isBurning) ? 0 : state.sinceIgnite + passed;
  state.wasBurning = hints.isBurning;
  state.shownPower += (hints.power - state.shownPower) * std::min(passed * 8, 1.0f);
  const auto placeOf = [&](TouchButton button) -> const TouchControls::Place* {
    for (const auto& place : touch.Places())
      if (place.button == button)
        return &place;
    return nullptr;
  };
  if (flick && flick->aim) // from the thumb to where the flick goes
    if (const auto* const to = placeOf(*flick->aim)) {
      const Vector color = ColorOf(ColorOf(*flick->aim == TouchButton::Jump ? hints.flickJump : hints.flickAttack));
      const float part = std::min(flick->done, 1.0f);
      DrawBeam(pictures.glow, flick->fromX, flick->fromY, flick->fromX + (to->x - flick->fromX) * part, flick->fromY + (to->y - flick->fromY) * part, 9, 0.85f, color);
    }

  const TouchControls::Place *const slideFrom = placeOf(TouchButton::Crouch),
                             *const slideTo = hints.teachesSlideToJump ? placeOf(TouchButton::Jump) : hints.teachesSlideToAttack ? placeOf(TouchButton::Attack) : nullptr;
  const bool showsSlide = slideFrom && slideTo && !flick && !hints.isWatching;

  for (const auto& place : touch.Places()) {
    const auto& [button, x, y, radius] = place;
    const bool isHeld = touch.IsHeld(button);
    if (hints.isWatching && (button <= TouchButton::Look || button == TouchButton::Camera || button == TouchButton::Fly))
      continue;
    if (button <= TouchButton::Claws) {
      const bool isHot = flick && (button == TouchButton::Jump || button == TouchButton::Attack);
      const TouchIcon icon = button == TouchButton::Jump     ? (isHot ? hints.flickJump : hints.jump)
                             : button == TouchButton::Attack ? (isHot ? hints.flickAttack : hints.attack)
                             : button == TouchButton::Crouch ? hints.crouch : hints.canIgnite || hints.isBurning ? TouchIcon::Ignite : TouchIcon::Claws;
      const bool isFaded = button == TouchButton::Jump     ? hints.jumpFaded && !isHot
                           : button == TouchButton::Attack ? hints.attackFaded && !isHot
                           : button == TouchButton::Crouch ? hints.crouchFaded : hints.powerFaded || (!hints.canIgnite && !hints.isBurning);
      Look& look = state.looks[static_cast<std::size_t>(button)];
      look.Update(icon, isHeld, isFaded, isHot || state.sinceFlick < 0.1f, passed);
      if (button == TouchButton::Claws) {
        DrawPower(pictures, state, look, place, hints);
        continue;
      }
      DrawAction(pictures, look, place, ColorOf(ColorOf(look.shown)), isFaded, isHot && (!flick->aim || *flick->aim == button), state.time);
      if (state.sinceFlick < 0.45f && touch.LastFlick() == button) { // it has counted
        const float part = state.sinceFlick / 0.45f;
        DrawRound(pictures.halo, x, y, radius * (1.2f + 1.3f * part), 1 - part, ColorOf(ColorOf(look.shown)));
        DrawRound(pictures.ring, x, y, radius * (1 + 0.9f * part), 1 - part, kBright);
      }
      continue;
    }
    if (button == TouchButton::Fly) { // it glows while he flies
      Look& look = state.fly;
      look.Update(TouchIcon::Fly, isHeld, false, true, passed);
      DrawAction(pictures, look, place, ColorOf(TouchColor::Jump), false, hints.isFlying, state.time);
      continue;
    }
    DrawRound(pictures.disc, x, y, radius, isHeld ? 0.55f : 0.4f, isHeld ? kHeld : kDark);
    DrawRound(pictures.ring, x, y, radius, 0.5f, kBright);
    DrawRound(pictures.signs[static_cast<std::size_t>(button)], x, y, radius, 0.85f, kBright);
  }

  if (showsSlide) { // a finger of light: it touches Crouch, slides, stays for a moment and goes
    constexpr float kTouches = 0.35f, kArrives = 1.1f, kGoes = 1.5f, kAgain = 2.0f; // seconds
    const float now = std::fmod(state.time, kAgain), way = std::clamp((now - kTouches) / (kArrives - kTouches), 0.0f, 1.0f), part = way * way * (3 - 2 * way);
    const float strength = std::min({now / 0.2f, 1.0f, std::max((kAgain - 0.2f - now) / (kAgain - 0.2f - kGoes), 0.0f)}), finger = slideFrom->radius * 0.42f;
    const float x = slideFrom->x + (slideTo->x - slideFrom->x) * part, y = slideFrom->y + (slideTo->y - slideFrom->y) * part;
    const Vector color = ColorOf(ColorOf(hints.teachesSlideToJump ? hints.flickJump : hints.flickAttack));
    if (part > 0)
      DrawBeam(pictures.glow, slideFrom->x, slideFrom->y, x, y, finger * 0.7f, 0.9f * strength, color);
    DrawRound(pictures.halo, x, y, finger * 1.9f, 0.8f * strength, color);
    DrawRound(pictures.disc, x, y, finger, 0.6f * strength, kBright);
  }
}

} // namespace vexxed
