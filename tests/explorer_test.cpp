#include "explorer/browser.hpp"
#include "explorer/playback.hpp"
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
  for (const auto* name : {"data\\broken.atf", "data\\broken.mtf", "data\\absent.mtf", "data\\levels\\frontend\\broken.atr"})
    CHECK(!explorer::Preview::Read(files, name).error.empty());
  auto levelPreview = explorer::Preview::Read(files, "data\\levels\\world2\\stage.atr");
  CHECK(levelPreview.error.empty() && levelPreview.isLevel && !levelPreview.positions.empty());
  CHECK(levelPreview.levelCharacters.size() == 1 && levelPreview.levelCharacters.front().places.size() == 1);
  CHECK(levelPreview.levelCharacterWire.size() == 1 && levelPreview.levelCharacterWire.front().triangles.size() == 1);
  {
    auto& materials = levelPreview.levelCharacters.front().character.materials;
    materials.emplace_back().layers.emplace_back().texture = 3;
    levelPreview.ShowTextures(false);
    CHECK(materials.back().layers.empty());
    levelPreview.ShowTextures(true);
    CHECK(materials.back().layers.size() == 1 && materials.back().layers.front().texture == 3);
  }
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

  // Export filename helpers.
  CatalogItem named("data\\actors\\vexx\\vexx.atf");
  named.label = "Vexx: Hero / Test.atf";
  CHECK(explorer::DefaultExportName(named) == "Vexx_ Hero _ Test.glb");
  CHECK(explorer::EnsureGlbExtension("/tmp/vexx") == "/tmp/vexx.glb");
  CHECK(explorer::EnsureGlbExtension("/tmp/vexx.glb") == "/tmp/vexx.glb");
  CHECK(explorer::EnsureGlbExtension("/tmp/vexx.GLB") == "/tmp/vexx.GLB");

  // Clip loading and playback (skeletal + facial expressions + looping/scrubbing/stepping).
  auto clip = explorer::Clip::Read(files, "data\\actors\\creatures\\test\\one.atf",
                                   "data\\actors\\creatures\\test\\animations\\idle.anm", nullptr, {});
  CHECK(clip.error.empty() && clip.animation && clip.animation->bones == 1);
  auto wrong = explorer::Clip::Read(files, "data\\actors\\creatures\\test\\one.atf",
                                    "data\\actors\\creatures\\test\\wrong.anm", nullptr, {});
  CHECK(wrong.error.empty() && wrong.animation && wrong.animation->bones == 2);
  explorer::Playback playback;
  CHECK(!playback.Start(*preview.character, std::nullopt, std::move(wrong)));
  CHECK(!playback.Active());

  // Multi-frame animation with a facial expression target moving vertex 0 by +2 on X at full weight.
  ExpressionTargets targets;
  targets.targets.push_back({{0, {2.f, 0.f, 0.f}}});
  Animation multi;
  multi.bones = 1;
  multi.frames = 11;
  multi.framesPerSecond = 10;
  multi.keys.resize(11);
  for (std::size_t f = 0; f < 11; ++f)
    multi.keys[f].move = {0.f, static_cast<float>(f), 0.f};
  FaceClip faceClip;
  Expression expr;
  expr.modelTargets = 1;
  expr.frames = 11;
  expr.framesPerSecond = 10;
  expr.targets = {0};
  expr.strengths.resize(11);
  for (std::size_t f = 0; f < 11; ++f)
    expr.strengths[f] = static_cast<float>(f) / 10.f;
  faceClip.expression = std::move(expr);

  explorer::Clip synthetic{"one.atf", "walk.anm", {}, {}, std::move(multi), std::move(faceClip)};
  CHECK(playback.Start(*preview.character, targets, std::move(synthetic)));
  CHECK(playback.Active() && playback.Frame() == 0 && playback.FrameCount() == 11);
  CHECK(std::abs(playback.Length() - 1.0f) < 0.001f);
  CHECK(playback.positions.size() == 3 && std::abs(playback.positions[0][0]) < 0.001f);

  // Seek halfway: y moves by ~5, facial target weight is 0.5 -> x moves by +1.
  playback.Seek(*preview.character, targets, 0.5f);
  CHECK(playback.Frame() == 5);
  CHECK(std::abs(playback.positions[0][0] - 1.0f) < 0.01f);
  CHECK(std::abs(playback.positions[0][1] - 5.0f) < 0.01f);

  // Step one frame forward and pause.
  playback.StepFrame(*preview.character, targets, 1);
  CHECK(!playback.playing && playback.Frame() == 6);
  CHECK(std::abs(playback.positions[0][0] - 1.2f) < 0.01f);

  // Non-looping advance clamps to end and stops.
  playback.loop = false;
  playback.playing = true;
  playback.speed = 1.f;
  for (int i = 0; i < 10; ++i)
    playback.Advance(*preview.character, 0.1f);
  CHECK(!playback.playing && std::abs(playback.time - 1.0f) < 0.001f && playback.Frame() == 10);
  CHECK(std::abs(playback.positions[0][0] - 2.0f) < 0.01f);

  // Looping advance wraps cleanly.
  playback.loop = true;
  playback.playing = true;
  playback.Advance(*preview.character, 0.1f);
  CHECK(playback.playing && playback.time < 0.2f);

  playback.Clear();
  CHECK(!playback.Active() && playback.positions.empty());
  return failures ? 1 : 0;
}
