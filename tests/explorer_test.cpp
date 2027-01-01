#include "explorer/browser.hpp"
#include "explorer/playback.hpp"
#include "explorer/preview.hpp"
#include "explorer/settings.hpp"
#include "explorer/worker.hpp"
#include "mods/glb_files.hpp"
#include "scene/creature_things_part.hpp"
#include "tools/save_gltf.hpp"
#include "tool_samples.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace vexxed;
using explorer::Browser;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

// What the scene tells the creatures about Vexx. Once the values went into the wrong fields: he was "in the water" whenever he
// fell, and never hung at a ledge.
static void TestVexxAsPrey() {
  Vexx vexx;
  vexx.position = {1, 2, 3};
  vexx.yaw = 0.5f;
  vexx.onGround = true;
  vexx.action = Vexx::Action::Idle;
  Prey prey = VexxAsPrey(vexx);
  CHECK(prey.position == vexx.position && prey.yaw == 0.5f && prey.isThere && prey.isOnGround);
  CHECK(!prey.isInWater && !prey.isHanging && !prey.canBounce && !prey.passes && !prey.isInvincible && !prey.breaksFree);
  vexx.onGround = false;
  vexx.action = Vexx::Action::Fall;
  vexx.velocity = {0, -3, 0};
  prey = VexxAsPrey(vexx);
  CHECK(prey.canBounce && !prey.isInWater && !prey.isOnGround && !prey.isHanging);
  vexx.action = Vexx::Action::LedgeHang;
  prey = VexxAsPrey(vexx);
  CHECK(prey.isHanging && !prey.canBounce && !prey.isInWater);
  vexx.action = Vexx::Action::SurfaceSwim;
  prey = VexxAsPrey(vexx);
  CHECK(prey.isInWater && !prey.isHanging);
  vexx.action = Vexx::Action::Fly;
  vexx.isInvincible = true;
  prey = VexxAsPrey(vexx);
  CHECK(prey.passes && prey.isInvincible && !prey.isInWater);
}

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
  TestVexxAsPrey();
  auto files = samples::Files();
  const auto catalog = Catalog::Read(files);
  auto preview = explorer::Preview::Read(files, "data\\actors\\creatures\\test\\one.atf");
  CHECK(preview.error.empty() && preview.character && !preview.model);
  CHECK(preview.positions.size() == 3 && preview.triangles.size() == 1 && preview.edges.size() == 3);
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
  CHECK(levelPreview.levelCharacterWire.size() == 1 && levelPreview.levelCharacterWire.front().triangles.size() == 1 &&
        levelPreview.levelCharacterWire.front().edges.size() == 3);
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

  // Animation framing encloses every frame, even when animation moves far from rest pose.
  CHECK(playback.framing.has_value());
  if (playback.framing) {
    explorer::Orbit camera;
    const auto view = camera.View(playback.framing->center, playback.framing->Distance());
    const float fov = playback.framing->FieldOfView(1.f, camera.zoom);
    const float tangent = std::tan(fov * 3.14159265f / 360.f);
    for (float t : {0.f, 0.5f, 1.0f}) {
      playback.Seek(*preview.character, targets, t);
      for (const auto& point : playback.positions) {
        const auto [x, y, z] = Transform(view, point);
        CHECK(z < 0 && std::abs(x) < -z * tangent && std::abs(y) < -z * tangent);
      }
    }
  }

  playback.Clear();
  CHECK(!playback.Active() && playback.positions.empty() && !playback.framing.has_value());

  // Leading/trailing whitespace in search queries.
  {
    Browser trimmed;
    trimmed.Filter(catalog, "   one   ");
    CHECK(trimmed.results.size() == 1 && catalog.items[trimmed.results.front()].label == "one.atf");
    trimmed.Filter(catalog, "   \t  ");
    CHECK(trimmed.results.size() == 5);
  }

  // Batch multi-selection and filename collision deduplication.
  {
    Browser batch;
    batch.Filter(catalog, "");
    batch.MarkAllVisible(catalog);
    const auto exportable = batch.MarkedItems(catalog);
    CHECK(exportable.size() == 2); // one.atf and stage.atr (broken ones excluded)
    batch.ClearMarked();
    CHECK(batch.marked.empty());
    Catalog dupCatalog;
    CatalogItem a("data\\actors\\a\\crate.mtf");
    CatalogItem bItem("data\\actors\\b\\crate.mtf");
    dupCatalog.items = {a, bItem};
    const auto plan = explorer::PlanBatchExport(dupCatalog, {0, 1});
    CHECK(plan.size() == 2 && plan[0].filename == "crate.glb" && plan[1].filename == "crate_2.glb");
  }

  // Settings persistence and default folder resolution.
  {
    namespace fs = std::filesystem;
    const auto tmpDir = fs::temp_directory_path() / "vexxed_explorer_test_settings";
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
    fs::create_directories(tmpDir, ec);
    const auto file = tmpDir / "explorer.txt";

    explorer::ExplorerSettings s;
    s.windowWidth = 1600;
    s.windowHeight = 900;
    s.lastExportFolder = explorer::PathToUtf8(tmpDir);
    s.lastImportFolder = explorer::PathToUtf8(tmpDir / "blender");
    s.AddRecent(explorer::PathToUtf8(tmpDir / "disc1.rvz"));
    s.AddRecent(explorer::PathToUtf8(tmpDir / "disc2.iso"));
    s.AddRecent(explorer::PathToUtf8(tmpDir / "disc1.rvz")); // moves to front without duplicate
    CHECK(s.recent.size() == 2 && s.recent[0].ends_with("disc1.rvz"));
    CHECK(s.Save(file));

    CHECK(explorer::FileExists(explorer::PathToUtf8(file)));
    CHECK(!explorer::FileExists(explorer::PathToUtf8(tmpDir / "missing.glb")));

    const auto loaded = explorer::ExplorerSettings::Load(file);
    CHECK(loaded.windowWidth == 1600 && loaded.windowHeight == 900);
    CHECK(loaded.lastExportFolder == s.lastExportFolder);
    CHECK(loaded.lastImportFolder == s.lastImportFolder);
    CHECK(loaded.lastOpenFolder == s.lastOpenFolder);
    CHECK(loaded.recent == s.recent);

    const auto savedPath = explorer::ResolveSavePath("/nonexistent/vexxed/dir", explorer::PathToUtf8(tmpDir), "Vexx.glb");
    CHECK(savedPath.ends_with("Vexx.glb") && savedPath.find(explorer::PathToUtf8(tmpDir)) == 0);
    fs::remove_all(tmpDir, ec);
  }

  // Disc metadata badge and formatting.
  {
    const auto gc = explorer::DiscMetadata::Build(Console::GameCube, "GameCube, Europe (GJXP51)", false, 938495428ull, 4216, 4216);
    CHECK(gc.badge == "GameCube EU" && gc.platform == "GameCube" && gc.region == "Europe" && gc.code == "GJXP51");
    CHECK(explorer::FormatSize(gc.sizeBytes) == "895.0 MB");

    const auto xbox = explorer::DiscMetadata::Build(Console::Xbox, "Xbox", false, 1641676800ull, 11304, 11060);
    CHECK(xbox.badge == "Xbox ROM" && xbox.platform == "Xbox" && xbox.source == "Disc image");
    CHECK(explorer::FormatSize(xbox.sizeBytes) == "1.53 GB");

    const auto ps2 = explorer::DiscMetadata::Build(Console::PlayStation2, "PlayStation 2, early version (XXXX_123.45)", false, 2147352576ull, 11095, 9311);
    CHECK(ps2.badge == "PS2 Proto" && ps2.platform == "PlayStation 2" && ps2.code == "XXXX_123.45");

    const auto demo = explorer::DiscMetadata::Build(Console::PlayStation2, "PlayStation 2, demo (VEXXDEMO.ELF)", false, 172064768ull, 2819, 2752);
    CHECK(demo.badge == "PS2 Demo" && demo.region == "Demo");
  }

  // A model of the player's own: installed in the folder of a mod, then shown in place of the disc's.
  {
    namespace fs = std::filesystem;
    const auto folder = fs::temp_directory_path() / "vexxed_explorer_test_import";
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    fs::create_directories(folder);
    const std::string name = "data\\actors\\creatures\\test\\one.atf";
    std::string error;
    const auto exported = ExportGltf(files, name, {}, {});
    CHECK(exported.error.empty() && !exported.bytes.empty());
    const auto source = folder / "mine.glb";
    {
      std::ofstream out(source, std::ios::binary);
      out.write(reinterpret_cast<const char*>(exported.bytes.data()), static_cast<std::streamsize>(exported.bytes.size()));
    }
    const auto report = InstallGlb(files, source, name, folder / "mod", error);
    const auto place = PlaceInMod(folder / "mod", name);
    CHECK(report && report->triangles == 1 && error.empty());
    CHECK(place && fs::file_size(*place, ignored) == exported.bytes.size() && fs::exists(folder / "mod" / "mod.txt"));
    CHECK(InstallGlb(files, *place, name, folder / "mod", error).has_value() && fs::exists(*place)); // the same file again
    const auto mine = explorer::Preview::Read(files, name, {}, *place);
    CHECK(mine.replacement && mine.replacementError.empty() && mine.character && mine.positions.size() == 3);
    CHECK(mine.character && mine.character->textureNames.size() == mine.textures.size());
    { std::ofstream(*place) << "damaged"; }
    const auto broken = explorer::Preview::Read(files, name, {}, *place);
    CHECK(!broken.replacement && !broken.replacementError.empty() && broken.error.empty() && broken.character);

    explorer::Worker worker; // without a disc
    worker.Import(name, source, folder / "other");
    std::optional<explorer::ImportResult> result;
    for (int i = 0; i < 2000 && !result; ++i, std::this_thread::sleep_for(std::chrono::milliseconds(1)))
      result = worker.TakeImport();
    CHECK(result && result->item == name && !fs::exists(folder / "other"));
    CHECK(result && !result->error.empty());
    fs::remove_all(folder, ignored);
  }

  // Rapid export + immediate cancel must NEVER hang or lose the export completion result.
  {
    explorer::Worker worker;
    for (int i = 0; i < 50; ++i) {
      worker.Export("data\\actors\\jinx\\jinx_model.atf", {}, "/tmp/vexxed_never_written.glb");
      worker.CancelExport();
      std::optional<explorer::ExportResult> res;
      const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
      while (!res && std::chrono::steady_clock::now() < deadline) {
        res = worker.TakeExport();
        if (!res)
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      CHECK(res.has_value());
    }
  }
  return failures ? 1 : 0;
}
