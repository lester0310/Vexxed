#include "explorer/browser.hpp"
#include "explorer/preview.hpp"
#include "tool_samples.hpp"

#include <cmath>
#include <cstdio>

using namespace vexxed;
using explorer::Browser;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void TestCamera() {
  using namespace vexxed::explorer;
  const std::vector<Vector> points = {{-10, 15, 3}, {5, 19, 2}, {2, 13, 8}};
  const Framing framing(points);
  Orbit camera;
  const auto view = camera.View(framing.center, framing.Distance());
  for (const float aspect : {0.4f, 1.f, 1.8f}) {
    const float fov = framing.FieldOfView(aspect, camera.zoom);
    const float tangent = std::tan(fov * 3.14159265f / 360);
    for (const auto& point : points) {
      const auto [x, y, z] = Transform(view, point);
      CHECK(z < 0 && std::abs(x) < -z * tangent * aspect && std::abs(y) < -z * tangent);
    }
  }
  camera.Turn(8, 4);
  const auto centered = Transform(camera.View(framing.center, framing.Distance()), framing.center);
  CHECK(std::abs(centered[0]) < 0.0001f && std::abs(centered[1]) < 0.0001f);
  CHECK(std::abs(centered[2] + framing.Distance()) < 0.0001f);
  camera.Zoom(1000);
  CHECK(camera.zoom == 20 && framing.FieldOfView(1, camera.zoom) < framing.FieldOfView(1, 1));
  camera.Zoom(-1000);
  CHECK(camera.zoom == 0.1f && Framing({}).Distance() > 0);
}

int main() {
  TestCamera();
  auto files = samples::Files();
  const auto catalog = Catalog::Read(files);
  auto preview = explorer::Preview::Read(files, "data\\actors\\creatures\\test\\one.atf");
  CHECK(preview.error.empty() && preview.character && !preview.model);
  CHECK(preview.positions.size() == 3 && preview.triangles.size() == 1);
  if (preview.character) {
    auto& materials = preview.character->materials;
    materials.emplace_back().layers.emplace_back().texture = 7;
    preview.ShowTextures(false);
    CHECK(materials.back().layers.empty());
    preview.ShowTextures(false);
    preview.ShowTextures(true);
    CHECK(materials.back().layers.size() == 1 && materials.back().layers.front().texture == 7);
  }
  for (const auto& triangle : preview.triangles)
    CHECK(triangle[0] == 0 && triangle[1] == 1 && triangle[2] == 2);
  for (const auto* name : {"data\\broken.atf", "data\\broken.mtf", "data\\absent.mtf"})
    CHECK(!explorer::Preview::Read(files, name).error.empty());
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
