// What the display of the game shows while Vexx plays: at the top the hearts, soul jars and shards that he has, and at the bottom
// his health with his lives, and the air that he has left under water. Without graphics, see hud.hpp.
//
//   HudItems items;
//   items.Update(values, passed); // once a frame
//   for (const HudItem& item : items.Get()) ...
//
// The rules follow GameHUD.cpp, InventoryCounters.cpp and HealthMeter.cpp of Vexx Decompiled. See docs/notes/hud.md.
#pragma once

#include "files/vector.hpp"

#include <optional>
#include <random>
#include <vector>

namespace vexxed {

struct HudValues {
  struct Air {
    float left = 0, total = 1; // seconds
  };
  int hearts = 0, jars = 0, shards = 0, lives = 0;
  float health = 0;       // from 0 to 6
  std::optional<Air> air; // only under water
  bool isHidden = false;  // everything moves out of the picture, for example for a film scene
};

struct HudItem {
  enum class Kind { Heart, Jar, Shard, Meter, Wedge, Air, Number };
  Kind kind = Kind::Heart;
  float x = 0, y = 0; // the middle of a picture, or the middle of the top of a number, as parts of the screen
  float width = 1, height = 1; // times the size of the picture or the letters
  Vector color{1, 1, 1};       // of a number: only the lower ends of its digits
  float opacity = 1;
  int number = 0;
};

class HudItems {
public:
  void Update(const HudValues& values, float seconds);
  const std::vector<HudItem>& Get() const { return m_items; } // in the order in which they are drawn

private:
  struct Slide { // from outside of the picture to its place, and back
    float part = 0; // 1: it is there
    void Update(bool isHidden, float seconds);
    float Between(float hidden, float shown) const;
  };
  struct Counter {
    HudItem::Kind kind;
    float x;
    int value = -1;
    float changed = 1; // 0 when the number has just grown, 1 when it is at its place
  };
  struct Bubble {
    float x, y, scale, opacity, age;
    float fading, growing, rising; // each second
  };

  void UpdateCounter(Counter& counter, int value, float seconds);
  void UpdateHealth(const HudValues& values, float seconds);
  void UpdateAir(const HudValues::Air& air, float x, float y, float seconds);
  void AddBubble(const HudValues::Air& air, float x, float y);
  float Random(float low, float high);

  Slide m_slide;
  Counter m_counters[3] = {{HudItem::Kind::Heart, 0.12f}, {HudItem::Kind::Jar, 0.2f}, {HudItem::Kind::Shard, 0.28f}};
  int m_lives = -1;
  float m_livesChanged = 1, m_livesOpacity = 0;
  int m_flash = 0;       // which step of the flashing of the last piece; 0: none
  float m_flashTime = 0; // that is left of it
  float m_airShown = 0;
  float m_untilBubble = 0;
  std::vector<Bubble> m_bubbles;
  std::vector<HudItem> m_items;
  std::minstd_rand m_random;
};

} // namespace vexxed
