// Tests of the display of health, hearts and shards.
#include "menu/hud_items.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace vexxed;
using Kind = HudItem::Kind;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

static std::vector<HudItem> Find(const HudItems& items, Kind kind) {
  std::vector<HudItem> found;
  std::copy_if(items.Get().begin(), items.Get().end(), std::back_inserter(found), [&](const HudItem& item) { return item.kind == kind; });
  return found;
}

static HudValues Usual() {
  HudValues values;
  values.hearts = 2;
  values.jars = 3;
  values.shards = 45;
  values.lives = 5;
  values.health = 6;
  return values;
}

static void TestPlaces() {
  HudItems items;
  items.Update(Usual(), 0.1f);
  CHECK(Near(Find(items, Kind::Heart)[0].y, -0.03f)); // half of the way after half of the time
  items.Update(Usual(), 1);
  CHECK(Near(Find(items, Kind::Heart)[0].x, 0.12f) && Near(Find(items, Kind::Heart)[0].y, 0.14f));
  CHECK(Near(Find(items, Kind::Meter)[0].x, 0.142f) && Near(Find(items, Kind::Meter)[0].y, 0.842f));
  {
    // With the buttons for fingers, the meter is in the upper right corner and the button of the claws stands for the bars.
    HudItems touch;
    HudValues values = Usual();
    values.power = 150, values.mostPower = 300;
    touch.Update(values, 1);
    CHECK(!Find(touch, Kind::PowerBar).empty() && !Find(touch, Kind::Meter)[0].isAtRight);
    values.hasTouchButtons = true;
    touch.Update(values, 1);
    const HudItem meter = Find(touch, Kind::Meter)[0];
    CHECK(Near(meter.x, 1 - 0.142f) && Near(meter.y, 0.17f) && meter.isAtRight && Find(touch, Kind::PowerBar).empty() && Find(touch, Kind::Power).empty());
    // The parts of the meter and the number of lives lie around it as at the left: they are moved, not mirrored.
    const HudItem usualMeter = Find(items, Kind::Meter)[0];
    const auto wedges = Find(touch, Kind::Wedge), usualWedges = Find(items, Kind::Wedge);
    CHECK(wedges.size() == 6 && usualWedges.size() == 6);
    for (std::size_t i = 0; i < wedges.size() && i < usualWedges.size(); ++i)
      CHECK(wedges[i].isAtRight && Near(wedges[i].x - meter.x, usualWedges[i].x - usualMeter.x) && Near(wedges[i].y - meter.y, usualWedges[i].y - usualMeter.y));
    const auto lives = [](const HudItems& from) {
      for (const HudItem& item : from.Get())
        if (item.kind == Kind::Number && item.number == 5)
          return item;
      return HudItem{};
    };
    CHECK(lives(touch).isAtRight && Near(lives(touch).x - meter.x, lives(items).x - usualMeter.x) && Near(lives(touch).y - meter.y, lives(items).y - usualMeter.y));
    CHECK(!Find(touch, Kind::Heart)[0].isAtRight && Near(Find(touch, Kind::Heart)[0].x, 0.12f));
    // The points of a blow fly beside the meter and add up there.
    values.newPower = 12;
    touch.Update(values, 0.1f);
    values.newPower = 0;
    touch.Update(values, 1);
    const auto isSum = [](const HudItem& item) { return item.number == 12 && item.isPower && !item.hasPlus && Near(item.x, 0.73f) && Near(item.y, 0.12f); };
    CHECK(std::any_of(touch.Get().begin(), touch.Get().end(), isSum));
  }
  const auto numbers = Find(items, Kind::Number);
  CHECK(numbers.size() == 4 && numbers[0].number == 2 && numbers[1].number == 3 && numbers[2].number == 45 && numbers[3].number == 5);
  CHECK(Near(numbers[2].x, 0.29f) && Near(numbers[2].width, 1) && Near(numbers[2].opacity, 1));
}

static void TestMessage() {
  HudItems items;
  HudValues values = Usual();
  items.Update(values, 1);
  values.hasMessage = true;
  items.Update(values, 1);
  CHECK(Find(items, Kind::Number)[3].opacity == 0 && Near(Find(items, Kind::Number)[0].opacity, 1));
  values.hasMessage = false;
  items.Update(values, 0.5f);
  CHECK(Near(Find(items, Kind::Number)[3].opacity, 0.5f));
}

static void TestNumberFlies() {
  HudItems items;
  HudValues values = Usual();
  items.Update(values, 1);
  items.Update(values, 1);
  ++values.shards;
  items.Update(values, 1 / 60.0f);
  CHECK(Find(items, Kind::Number)[2].width > 1.9f && Find(items, Kind::Number)[2].opacity < 0.1f);
  items.Update(values, 0.2f - 1 / 60.0f);
  CHECK(Near(Find(items, Kind::Number)[2].width, 1.5f) && Near(Find(items, Kind::Number)[2].opacity, 0.5f));
  CHECK(Near(Find(items, Kind::Number)[0].width, 1)); // the others stay
  items.Update(values, 0.2f);
  CHECK(Near(Find(items, Kind::Number)[2].width, 1));
  values.shards = 0; // a smaller one is only written down
  items.Update(values, 0.01f);
  CHECK(Near(Find(items, Kind::Number)[2].width, 1) && Find(items, Kind::Number)[2].number == 0);
}

static void TestHealth() {
  HudItems items;
  HudValues values = Usual();
  items.Update(values, 1);
  CHECK(Find(items, Kind::Wedge).size() == 6 && Near(Find(items, Kind::Wedge)[5].color[1], 1) && Near(Find(items, Kind::Wedge)[0].opacity, 1));
  values.health = 1;
  std::vector<float> seen;
  for (int i = 0; i < 60; ++i) {
    items.Update(values, 1 / 60.0f);
    CHECK(Find(items, Kind::Wedge).size() == 1);
    seen.push_back(Find(items, Kind::Wedge)[0].opacity);
  }
  CHECK(*std::max_element(seen.begin(), seen.end()) > 0.95f && *std::min_element(seen.begin(), seen.end()) < 0.05f); // it flashes
  values.health = 0;
  items.Update(values, 1 / 60.0f);
  CHECK(Find(items, Kind::Wedge).empty());
}

static void TestHides() {
  HudItems items;
  HudValues values = Usual();
  items.Update(values, 1);
  values.isHidden = true;
  items.Update(values, 0.5f);
  CHECK(!items.Get().empty() && Near(Find(items, Kind::Heart)[0].y, -0.03f)); // it needs a second to go out
  items.Update(values, 0.6f);
  CHECK(items.Get().empty());
  values.isHidden = false;
  items.Update(values, 0.2f);
  CHECK(Near(Find(items, Kind::Heart)[0].y, 0.14f));
}

static void TestAir() {
  HudItems items;
  HudValues values = Usual();
  items.Update(values, 1);
  CHECK(Find(items, Kind::Air).empty());
  values.air = {24, 32};
  for (int i = 0; i < 60; ++i)
    items.Update(values, 1 / 60.0f);
  const auto bubbles = Find(items, Kind::Air);
  CHECK(bubbles.size() > 1 && bubbles.size() <= 11);
  CHECK(Near(bubbles[0].x, 0.142f) && bubbles[0].y > 0.842f); // a quarter of the way around: at the bottom
  values.air.reset();
  items.Update(values, 1 / 60.0f);
  CHECK(Find(items, Kind::Air).empty());
}

static void TestPower() {
  HudItems items;
  HudValues values = Usual();
  items.Update(values, 1);
  CHECK(Find(items, Kind::PowerBar).empty());
  values.mostPower = 300;
  values.power = 150;
  items.Update(values, 0.29f); // new bars grow, and are too large for a moment
  CHECK(Find(items, Kind::PowerBar).size() == 3 && Find(items, Kind::PowerBar)[0].width > 1.4f);
  items.Update(values, 1);
  const auto bars = Find(items, Kind::PowerBar), power = Find(items, Kind::Power);
  CHECK(bars.size() == 3 && Near(bars[0].x, 0.9f) && Near(bars[2].x, 0.78f) && Near(bars[0].y, 0.1f) && bars[0].width == 1);
  CHECK(power.size() == 2 && Near(power[0].width, 2.21f) && Near(power[1].width, 1.105f) && Near(power[1].x, 0.88f) && power[0].opacity == 1);
  values.power = 300;
  items.Update(values, 0.45f); // all are full: they flash
  CHECK(Find(items, Kind::Power).size() == 3 && Near(Find(items, Kind::Power)[0].opacity, 0.2f));
  const auto findGains = [&] {
    auto numbers = Find(items, Kind::Number);
    std::erase_if(numbers, [](const HudItem& item) { return !item.isPower; });
    return numbers;
  };
  CHECK(findGains().empty());
  values.newPower = 2;
  items.Update(values, 0);
  CHECK(findGains().size() == 1 && findGains()[0].hasPlus && findGains()[0].number == 2 && Near(findGains()[0].x, 0.7f));
  values.newPower = 0;
  items.Update(values, 0.35f);
  values.newPower = 2;
  items.Update(values, 0);
  values.newPower = 0;
  items.Update(values, 0.5f); // the first one is there, the second one still flies
  CHECK(findGains().size() == 2 && findGains()[0].hasPlus && !findGains()[1].hasPlus && findGains()[1].number == 2);
  items.Update(values, 0.5f);
  CHECK(findGains().size() == 1 && findGains()[0].number == 4);
  items.Update(values, 3);
  CHECK(findGains().empty());
}

int main() {
  TestPlaces();
  TestMessage();
  TestNumberFlies();
  TestHealth();
  TestHides();
  TestAir();
  TestPower();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
