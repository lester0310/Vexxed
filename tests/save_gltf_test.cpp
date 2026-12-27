// The same synthetic disc as the catalog tests. No files are written by the shared exporter.
#include "tools/save_gltf.hpp"
#include "tool_samples.hpp"

#include <cstdio>
#include <string_view>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void TestCharacter(GameFiles& files) {
  constexpr auto model = "data/actors/creatures/test/one.atf";
  constexpr auto idle = "data/actors/creatures/test/animations/idle.anm";
  constexpr auto turn = "data/shared/turn.anm";
  std::vector<std::string> steps;
  GltfCallbacks callbacks;
  callbacks.progress = [&](const char* step, std::size_t done, std::size_t total) {
    CHECK(total && done <= total);
    steps.emplace_back(step);
    return true;
  };
  const auto result = ExportGltf(files, model, {turn, idle}, callbacks);
  CHECK(!result.cancelled && result.error.empty() && result.warnings.empty());
  CHECK(!steps.empty() && steps.front() == "Reading model or level" && steps.back() == "Complete");
  const std::string glb(result.bytes.begin(), result.bytes.end());
  CHECK(glb.starts_with("glTF") && glb.find("\"skins\"") != std::string::npos);
  CHECK(glb.find("\"name\":\"idle\"") < glb.find("\"name\":\"turn\"") && glb.find("\"name\":\"turn\"") != std::string::npos);

  // A second file with the same base name must not be included. Duplicate names and incompatible clips add nothing.
  const auto one = ExportGltf(files, model, {idle});
  CHECK(!one.bytes.empty() && one.bytes != result.bytes);
  const std::string single(one.bytes.begin(), one.bytes.end());
  const auto first = single.find("\"name\":\"idle\"");
  CHECK(first != std::string::npos && single.find("\"name\":\"idle\"", first + 1) == std::string::npos);
  CHECK(ExportGltf(files, model, {idle, "DATA/actors/creatures/test/animations/IDLE.ANM", "data/actors/creatures/test/wrong.anm"}).bytes == one.bytes);
  const auto rest = ExportGltf(files, model);
  CHECK(!rest.bytes.empty() && rest.bytes != one.bytes);
  CHECK(!ExportGltf(files, model, {"data/unrelated.txt"}).error.empty());
  const auto bad = ExportGltf(files, model, {"data/broken.anm"});
  CHECK(bad.bytes.empty() && !bad.cancelled && bad.error.find("broken.anm") != std::string::npos);
  for (const char* stage : {"Reading model or level", "Reading animations", "Encoding animations", "Complete"}) {
    callbacks.progress = [stage](std::string_view step, std::size_t, std::size_t) { return step != stage; };
    const auto cancelled = ExportGltf(files, model, {turn, idle}, callbacks);
    CHECK(cancelled.cancelled && !cancelled.error.empty() && cancelled.bytes.empty());
  }
}

static void TestLevel(GameFiles& files) {
  const auto bad = ExportGltf(files, "data/broken.mtf");
  CHECK(!bad.error.empty() && bad.bytes.empty() && !bad.warnings.empty() && bad.warnings.front().find("broken.mtf") != std::string::npos);
  for (const auto name : {"data/broken.atf", "data/levels/frontend/broken.atr", "data/missing.atf", "data/actors/test.atr", "data/unrelated.txt"}) {
    const auto result = ExportGltf(files, name);
    CHECK(!result.error.empty() && result.bytes.empty() && !result.cancelled);
  }
  const auto result = ExportGltf(files, "data/levels/world2/stage.atr");
  const std::string glb(result.bytes.begin(), result.bytes.end());
  CHECK(result.error.empty() && glb.starts_with("glTF") && glb.find("\"name\":\"one\"") != std::string::npos);
  CHECK(glb.find("\"skins\"") == std::string::npos && glb.find("\"animations\"") == std::string::npos);
  GltfCallbacks callbacks;
  callbacks.progress = [](std::string_view step, std::size_t, std::size_t) { return step != "Encoding models"; };
  const auto cancelled = ExportGltf(files, "data/levels/world2/stage.atr", {}, callbacks);
  CHECK(cancelled.cancelled && cancelled.bytes.empty());
}

int main() {
  auto files = samples::Files();
  TestCharacter(files);
  TestLevel(files);
  return failures ? 1 : 0;
}
