// Tests of the trails behind fast things, with a file made here.
#include "files/trails.hpp"
#include "particles/lightning.hpp"
#include "particles/trail.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace vexxed;
using namespace vexxed::vector_math;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b, float range = 0.01f) { return std::abs(a - b) <= range; }

static std::string error;
static std::optional<std::vector<TrailSettings>> Parse(const std::string& text) {
  error.clear();
  return TrailSettings::Parse(std::vector<std::uint8_t>(text.begin(), text.end()), error);
}

static const std::string kFile = "*SWOOSH = \"red one\"\r\n{\r\n\t*VERTS = 2\r\n\t*TEXTURE_NAME = \"a\\b.tga\"\r\n\t*SIZE_START = 0.5\r\n\t*SIZE_END = 0.0\r\n"
                                 "\t*TIME_END_SEG = 1.0\r\n\t*TIME_FADE_SEG = 0.5\r\n\t*SHAPE = 1\r\n\t*TYPE = 1\r\n\t*TEXBLENDTYPE = 0\r\n\t*USE_COLOR = 1\r\n"
                                 "\t*SIDE_COLOR_START[ 8 ] = \r\n\t{\r\n\t\t16711680, 4278190335, 0, 0, 0, 0, 0, 0, \r\n\t}\r\n\t*TEXTURE_BITSET[ 2 ] = { 7, 0, }\r\n"
                                 "\t*ALIGN_SCREEN = 1\r\n}\r\n\r\n*SWOOSH = \"b\"\r\n{\r\n\t*VERTS = 6\r\n\t*TEXTYPE = 2\r\n}\r\n";

static void TestFile() {
  const auto trails = Parse(kFile);
  CHECK(trails && trails->size() == 2);
  if (!trails || trails->size() != 2)
    return;
  const TrailSettings& red = (*trails)[0];
  CHECK(red.name == "red one" && red.texture == "a\\b.tga" && red.pictures == 3 && red.hasTexture && red.facesCamera);
  CHECK(red.corners == 2 && red.startSize == 0.5f && red.shape == TrailSettings::Shape::Ribbon && red.blend == TrailSettings::Blend::Normal);
  CHECK((red.startColors[0] == std::array<std::uint8_t, 4>{255, 0, 0, 0}) && (red.startColors[1] == std::array<std::uint8_t, 4>{0, 0, 255, 255}));
  CHECK(!(*trails)[1].hasTexture && !(*trails)[1].facesCamera && (*trails)[1].shape == TrailSettings::Shape::Tube);
  // Damaged files
  for (std::size_t size = 0; size <= kFile.rfind('}'); ++size) {
    const auto part = Parse(kFile.substr(0, size));
    CHECK(part ? part->size() == 1 : !error.empty()); // the first trail alone is a valid file
  }
  for (const char* text : {"*VERTS = 2", "*SWOOSH = \"a\" { *VERTS = 1 }", "*SWOOSH = \"a\" { *VERTS = 99 }", "*SWOOSH = \"a\" { *SHAPE = 1 *VERTS = 3 }",
                           "*SWOOSH = \"a\" { *WHAT = 3 }", "*SWOOSH = \"a\" { *TILES = x }", "*SWOOSH = \"a\" { *TILES = 0 }", "*SWOOSH = 5 { }",
                           "*SWOOSH = \"a\" { *TILES = \"5\" }", "*SWOOSH = \"a\" { *SIDE_COLOR_END[ 8 ] = { 1, 2, } }", "*SWOOSH = \"a\" { *SHAPE = 0.5 }"})
    CHECK(!Parse(text) && !error.empty());
}

static TrailSettings Ribbon() {
  TrailSettings out;
  out.shape = TrailSettings::Shape::Ribbon;
  out.corners = 2;
  out.facesCamera = true;
  out.startSize = out.endSize = 0.5f;
  out.partLifetime = 0.5f;
  out.partFadeOut = 0.25f;
  out.samplesPerSecond = 20;
  return out;
}

static std::vector<Trail::Quad> Quads(const Trail& trail, const Vector& camera = {0, 0, 10}) {
  std::vector<Trail::Quad> out;
  trail.AddQuads(camera, out);
  return out;
}

static void TestRibbon() {
  const TrailSettings settings = Ribbon();
  Chance chance;
  Trail trail(settings, chance);
  Trail::Source source;
  for (int i = 0; i <= 60; ++i) { // one second to the right, 2 meters a second
    source.place = {static_cast<float>(i) / 30, 0, 0};
    trail.Update(i == 0 ? 0 : 1 / 60.0f, &source);
  }
  auto quads = Quads(trail);
  CHECK(quads.size() >= 12 && quads.size() <= 15); // half a second; 20 points a second become one in every second frame
  float left = 10, right = -10;
  for (const auto& quad : quads) {
    for (const auto& corner : quad.corners) {
      left = std::min(left, corner.place[0]);
      right = std::max(right, corner.place[0]);
      CHECK(Near(std::abs(corner.place[1]), 0.5f) && Near(corner.place[2], 0) && corner.x >= -0.001f && corner.x <= 1.001f);
    }
    CHECK(quad.corners[0].y != quad.corners[3].y && quad.corners[0].place[0] < quad.corners[1].place[0]);
  }
  CHECK(left >= 0.85f && left < 1.2f && right > 1.8f && right <= 2);
  if (!quads.empty())
    CHECK(quads.front().corners[0].color[3] < 60 && quads.back().corners[1].color[3] == 255); // the old end fades
  // Without the source it ends soon.
  trail.Update(0.1f, nullptr);
  CHECK(!trail.IsOver() && Quads(trail).size() < quads.size());
  trail.Update(0.6f, nullptr);
  CHECK(trail.IsOver() && Quads(trail).empty());
  // One that never got a second point ends too.
  Trail single(settings, chance);
  single.Update(0, &source);
  single.Update(0.01f, nullptr);
  CHECK(single.IsOver());
}

static void TestTube() {
  TrailSettings settings = Ribbon();
  settings.shape = TrailSettings::Shape::Tube;
  settings.corners = 6;
  settings.facesCamera = false;
  settings.usesColors = true;
  settings.startColors.fill({255, 0, 0, 255});
  settings.fades = true;
  settings.lifetime = 2;
  settings.fadeOut = 1;
  settings.stretch = TrailSettings::Stretch::Width;
  Chance chance;
  Trail trail(settings, chance);
  Trail::Source source;
  for (int i = 0; i <= 60; ++i) {
    source.place = {0, static_cast<float>(i) / 30, 0};
    trail.Update(i == 0 ? 0 : 1 / 60.0f, &source);
  }
  const auto quads = Quads(trail);
  CHECK(!quads.empty() && quads.size() % 6 == 0);
  for (const auto& quad : quads) {
    for (const auto& corner : quad.corners)
      CHECK(Near(std::hypot(corner.place[0], corner.place[2]), 0.5f) && corner.color[1] == 0);
  }
  if (!quads.empty())
    CHECK(quads.front().corners[0].color[0] == 0 && quads.back().corners[1].color[0] > 200 && Near(quads[5].corners[2].y, 1));
  for (int i = 0; i < 70; ++i)
    trail.Update(1 / 60.0f, &source);
  CHECK(trail.IsOver()); // after two seconds
}

static void TestSmoothAndSides() {
  TrailSettings settings = Ribbon();
  settings.isSmooth = true;
  settings.facesCamera = false;
  settings.partLifetime = 5;
  settings.samplesPerSecond = 60;
  settings.side = TrailSettings::Side::Right;
  Chance chance;
  Trail trail(settings, chance);
  // A circle that is seen only a few times is still nearly round.
  for (int i = 0; i <= 24; ++i) {
    const float angle = static_cast<float>(i) * 0.5235988f;
    const Vector place = {std::cos(angle), std::sin(angle), 0};
    const Trail::Source source{place, 0, {1, 1, 1}, place * 2};
    trail.Update(i == 0 ? 0 : 0.1f, &source);
  }
  const auto quads = Quads(trail);
  CHECK(quads.size() > 100);
  for (std::size_t i = 20; i < quads.size(); ++i) {
    CHECK(Near(Length(quads[i].corners[0].place), 1, 0.03f) && Near(Length(quads[i].corners[0].place - quads[i].corners[3].place), 0.5f, 0.1f));
  }
}

static void TestLightning() {
  LightningSettings settings;
  settings.wave = 1;
  settings.spread = 10;
  Lightning line(settings);
  const Vector from = {1, 2, 3}, to = {9, 2, 3};
  line.Update(from, to, 0);
  const std::vector<Vector> first = line.Points();
  CHECK(first.size() > 15 && first.size() < 45);
  CHECK(vector_math::Length(first.front() - from) < 0.001f && vector_math::Length(first.back() - to) < 0.001f);
  CHECK(first[first.size() / 2][1] > 2.3f); // it is higher in the middle
  for (int i = 0; i < 100; ++i) {
    line.Update(from, to, 1.0f / 60);
    for (const Vector& point : line.Points())
      CHECK(point[0] > 0.9f && point[0] < 9.1f && std::fabs(point[2] - 3) < 2);
  }
  settings.hasBranches = true;
  settings.lifetime = 300;
  Lightning tree(settings);
  std::size_t most = 0;
  for (int i = 0; i < 200; ++i) {
    tree.Update(from, to, 1.0f / 60);
    most = std::max(most, tree.Branches().size());
    for (const auto& branch : tree.Branches())
      CHECK(!branch.points.empty() && branch.points.back()[0] < 9.1f);
  }
  CHECK(most > 0 && most <= 3 && !tree.IsOver());
  for (int i = 0; i < 200; ++i)
    tree.Update(from, to, 1.0f / 60);
  CHECK(tree.IsOver());
  Chance chance;
  TrailSettings trail;
  trail.shape = TrailSettings::Shape::Ribbon;
  trail.corners = 2;
  std::vector<Trail::Quad> quads;
  Trail::Along(trail, chance, first).AddQuads({5, 2, 20}, quads);
  CHECK(quads.size() == first.size() - 1);
}

int main() {
  TestLightning();
  TestFile();
  TestRibbon();
  TestTube();
  TestSmoothAndSides();
  return failures == 0 ? 0 : 1;
}
