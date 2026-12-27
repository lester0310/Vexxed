// Tests of the reader for performances, with a file made here, and of Vexx when he plays one.
#include "files/performance.hpp"
#include "player/play.hpp"

#include <cmath>
#include <cstdio>
#include <string>

using vexxed::Performance;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

using Bytes = std::vector<std::uint8_t>;
static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

static void Add(Bytes& out, std::uint8_t type, std::uint8_t depth, const std::string& name, const Bytes& contents) {
  out.insert(out.end(), {static_cast<std::uint8_t>(0x40 | type), depth, static_cast<std::uint8_t>(contents.size()), static_cast<std::uint8_t>(name.size())});
  out.insert(out.end(), name.begin(), name.end());
  out.push_back(0);
  out.insert(out.end(), contents.begin(), contents.end());
}

static Bytes Make(const Bytes& stream) {
  Bytes inner = {4, 'J', 'i', 'n', 'x', 0};
  Add(inner, 10, 1, "START", {0x3F, 0, 0, 0});      // 0.5
  Add(inner, 10, 1, "SAMPLE", {0x3D, 0xCC, 0xCC, 0xCD}); // 0.1
  Add(inner, 3, 1, "STREAM", stream);
  Bytes file;
  Add(file, 2, 0, "PERFORMANCE", inner);
  return file;
}

int main() {
  // At (1, 2, 0) with mode 1; then x and the yaw change; then z, with a new mode
  const Bytes stream = {0x40 | 32 | 16 | 1, 64, 0x3F, 0x80, 0, 0, 0x40, 0, 0, 0, 1, 32 | 2, 50, 0xF6, 8 | 1, 64, 100, 5};
  std::string error;
  const auto one = Performance::Parse(Make(stream), error);
  CHECK(one && one->performer == "Jinx" && one->moments.size() == 3 && Near(one->start, 0.5f) && Near(one->sample, 0.1f) && Near(one->Length(), 0.7f));
  if (one) {
    CHECK(Near(one->moments[1].position[0], 1.5f) && Near(one->moments[1].yaw, -10 * 3.14159265f / 180) && one->moments[1].mode == 1);
    CHECK(Near(one->moments[2].position[2], 1) && one->moments[2].mode == 5);
    CHECK(Near(one->At(0.3f).position[0], 1) && Near(one->At(0.55f).position[0], 1.25f) && Near(one->At(0.65f).position[2], 0.5f) && Near(one->At(9).position[2], 1));

    // He goes the whole way, whatever the player does, and is free afterwards.
    vexxed::Play play({5, 0, 5}, 0, -100);
    const vexxed::VexxSettings settings;
    const vexxed::SolidWorld world;
    play.Perform(one);
    CHECK(Near(play.Get().position[0], 1) && play.IsPerforming());
    for (int i = 0; i < 41; ++i)
      play.Update(settings, world, {1, 1, true}, {}, 1 / 60.0f);
    CHECK(play.IsPerforming() && play.Get().action == vexxed::Vexx::Action::Move && play.Get().velocity[2] > 5);
    for (int i = 0; i < 2; ++i)
      play.Update(settings, world, {}, {}, 1 / 60.0f);
    CHECK(!play.IsPerforming() && std::fabs(play.Get().position[2] - 1) < 0.3f);
  }
  CHECK(!Performance::Parse(Make({}), error) && !Performance::Parse({1, 2, 3}, error));
  const Bytes cut(stream.begin(), stream.end() - 1);
  const auto damaged = Performance::Parse(Make(cut), error);
  CHECK(damaged && damaged->moments.size() == 2);
  if (failures == 0)
    std::puts("All checks passed.");
  return failures == 0 ? 0 : 1;
}
