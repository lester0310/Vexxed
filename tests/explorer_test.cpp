#include "explorer/browser.hpp"
#include "tool_samples.hpp"

#include <cstdio>

using namespace vexxed;
using explorer::Browser;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

int main() {
  auto files = samples::Files();
  const auto catalog = Catalog::Read(files);
  Browser b;
  b.Filter(catalog, "");
  CHECK(b.results.size() == 5 && b.kinds[0] == 5);
  CHECK(b.kinds[1] == 2 && b.kinds[2] == 1 && b.kinds[3] == 2);
  CHECK(b.worlds[2] == 1 && b.worlds[1] == 0);

  b.category = Category::Enemies;
  b.Filter(catalog, "ACTORS/CREATURES");
  CHECK(b.results.size() == 1 && b.selected && b.selected == b.results.front());
  CHECK(b.counts[static_cast<int>(Category::Enemies)] == 1 && b.worlds[2] == 0);
  CHECK(b.clips.preferred.size() == 2 && b.clips.other.size() == 1);
  b.Filter(catalog, "no such file");
  CHECK(b.results.empty() && !b.selected && b.clips.preferred.empty() && b.clips.other.empty());

  b.category = Category::Worlds;
  b.world = 1;
  b.Filter(catalog, "");
  CHECK(!b.selected && b.worlds[2] == 1);
  b.world = 2;
  b.Filter(catalog, "");
  CHECK(b.results.size() == 1 && b.selected && catalog.items[*b.selected].label == "stage.atr");
  CHECK(b.kinds[3] == 1 && b.clips.preferred.empty());

  b = {};
  b.kind = Browser::Kind::Fixed;
  b.Filter(catalog, "broken");
  CHECK(b.kinds[0] == 3 && b.results.size() == 1);
  CHECK(b.selected && catalog.items[*b.selected].label == "broken.mtf" && !catalog.items[*b.selected].error.empty());
  const auto fixed = b.selected;
  b.kind = Browser::Kind::All;
  b.Filter(catalog, "");
  CHECK(b.selected == fixed);
  if (!b.results.empty())
    b.Select(catalog, b.results.front());
  CHECK(b.selected && catalog.items[*b.selected].label == "one.atf" && !b.clips.preferred.empty());
  return failures ? 1 : 0;
}
