// Tests of the readers for facial expressions, with files made here.
#include "files/expression.hpp"
#include "part_builder.hpp"

#include <cmath>
#include <cstdio>
#include <limits>
#include <utility>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

static void Put16(Bytes& out, std::initializer_list<int> values) {
  for (const int value : values) {
    out.push_back(static_cast<std::uint8_t>(value >> 8));
    out.push_back(static_cast<std::uint8_t>(value));
  }
}
static void Append(Bytes& out, const Bytes& more) { out.insert(out.end(), more.begin(), more.end()); }

struct ModelChoices {
  int group = 1;            // of the second set
  int points = 2;           // of the second set
  std::uint32_t first = 1;  // point of the second set
  int range = 1;            // of the second target
  int firstSet = 1;         // of the second range
  float version = 1.3f;
  float number = 1;
};

// Three groups: one vertex with one bone, two vertices with two bones, one with three. Two targets, with one set each.
static Bytes MakeModel(const ModelChoices& choices = {}) {
  Builder b;
  const auto mesh = b.Add(b.Add(0xFFFFFFFFu, "FILE"), "MESH");
  Bytes vertices;
  Put16(vertices, {10, 4, 1, 0, 1});
  Put(vertices, 0u);
  Put16(vertices, {1});
  vertices.resize(vertices.size() + 24);
  Put16(vertices, {1, 0, 64, 1, 1});
  Put(vertices, 0u);
  Put16(vertices, {2});
  vertices.resize(vertices.size() + 64);
  Put16(vertices, {1, 0, 64, 0, 0, 0, 1});
  Put(vertices, 0u);
  Put16(vertices, {1});
  vertices.resize(vertices.size() + 32);
  b.Add(mesh, "OPS", vertices);
  const auto morph = b.Add(mesh, "MORP");
  Bytes targets = Data(2u, 2u);
  Put16(targets, {2, choices.group});
  Put(targets, 2u);
  Put16(targets, {1, 0, 1, choices.firstSet, 0, choices.range});
  b.Add(morph, "TGTS", targets);
  Bytes data = Data(choices.version);
  Put16(data, {3});
  Append(data, Data(choices.number, 2.0f, 3.0f, 0u, 0.0f, 0.0f, 0.0f, 0u, 0.0f, -4.0f, 0.0f, 0u));
  Put16(data, {2, 1, 0});
  Put(data, 0u);
  Put16(data, {choices.points, 0});
  Put(data, choices.first);
  Put16(data, {1, 0});
  Put(data, 0u);
  Put16(data, {1, 0});
  Put(data, 1u);
  b.Add(morph, "TDAT", data);
  return b.Finish();
}

struct BitWriter {
  Bytes bytes;
  int at = 0;
  void Add(int value, int count) {
    for (int i = 0; i < count; ++i, ++at) {
      if (at % 8 == 0)
        bytes.push_back(0);
      bytes.back() = static_cast<std::uint8_t>(bytes.back() | (value >> i & 1) << (at % 8));
    }
  }
  // The start, then the changes of the speed with 5 bits each
  void Curve(int start, std::initializer_list<int> changes) {
    Add(start, 16);
    Add(5, 4);
    for (const int change : changes)
      Add(change < 0 ? 16 | -change : change, 5);
    Add(16, 5);
  }
};

struct Choices {
  float version = 1.1f;
  int frames = 3;
  std::uint32_t speed = 10;
  std::uint32_t format = 1;
  std::uint32_t target = 5;
  int blocks = 2;
  float step = 0.1f;
  int spareBytes = 0;
};

// Two curves and three frames, in blocks of two frames.
static Bytes MakeExpression(const Choices& choices = {}) {
  BitWriter one, two;
  one.Curve(0, {5, 0}); // 5, 10
  one.Curve(3, {0, 0}); // 3, 3
  two.Curve(10, {-2});  // 8
  two.Curve(0, {0});
  two.bytes.resize(two.bytes.size() + static_cast<std::size_t>(choices.spareBytes));
  const auto first = static_cast<std::uint32_t>(one.bytes.size());
  const auto size = static_cast<std::uint32_t>(first + two.bytes.size());

  Builder b;
  const auto root = b.Add(0xFFFFFFFFu, "STRM");
  Bytes head = Data(choices.version, 0u);
  Put16(head, {6, choices.frames});
  Append(head, Data(9.0f, choices.speed, choices.format, 2u));
  b.Add(root, "HDR", head);
  Bytes blocks;
  Put16(blocks, {2, choices.blocks});
  Append(blocks, Data(choices.step, size));
  Append(blocks, one.bytes);
  Append(blocks, two.bytes);
  Append(blocks, Data(3u, 0u, first, size));
  b.Add(root, "CMPR", blocks);
  b.Add(root, "SUBS", Data(0u, choices.target));
  return b.Finish();
}

static void TestTargets() {
  std::string error;
  const Bytes good = MakeModel();
  const auto found = ExpressionTargets::Parse(good, error);
  CHECK(ExpressionTargets::HasTargets(good) && !ExpressionTargets::HasTargets({}) && !ExpressionTargets::HasTargets(MakeExpression()));
  CHECK(found && found->targets.size() == 2);
  if (found && found->targets.size() == 2) {
    const auto& [last, middle] = std::pair(found->targets[0], found->targets[1]);
    CHECK(last.size() == 1 && last[0].vertex == 3 && (last[0].move == Vector{1, 2, 3}));
    CHECK(middle.size() == 1 && middle[0].vertex == 2 && middle[0].move[1] == -4); // vertex 1 does not move
  }
  for (std::size_t size = 0; size < good.size(); ++size)
    CHECK(!ExpressionTargets::Parse(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)), error));
  CHECK(!ExpressionTargets::Parse(MakeModel({.group = 0}), error)); // has another number of vertices
  CHECK(!ExpressionTargets::Parse(MakeModel({.group = 3}), error));
  CHECK(!ExpressionTargets::Parse(MakeModel({.points = 3}), error));
  CHECK(!ExpressionTargets::Parse(MakeModel({.first = 2}), error));
  CHECK(!ExpressionTargets::Parse(MakeModel({.first = 0xFFFFFFFFu}), error));
  CHECK(!ExpressionTargets::Parse(MakeModel({.range = 2}), error));
  CHECK(!ExpressionTargets::Parse(MakeModel({.range = 0}), error)); // the same set for two targets
  CHECK(!ExpressionTargets::Parse(MakeModel({.firstSet = 2}), error));
  CHECK(!ExpressionTargets::Parse(MakeModel({.version = 1.2f}), error));
  CHECK(!ExpressionTargets::Parse(MakeModel({.number = std::numeric_limits<float>::infinity()}), error));
}

static void TestExpression() {
  std::string error;
  const Bytes good = MakeExpression();
  const auto found = Expression::Parse(good, error);
  CHECK(Expression::IsExpression(good) && !Expression::IsExpression({}) && !Expression::IsExpression(MakeModel()));
  CHECK(found && found->frames == 3 && found->modelTargets == 6 && Near(found->Length(), 0.2f) && found->strengths.size() == 6);
  if (found && found->strengths.size() == 6) {
    CHECK(found->targets.size() == 2 && found->targets[0] == 0 && found->targets[1] == 5);
    CHECK(Near(found->strengths[0], 0.5f) && Near(found->strengths[2], 1.0f) && Near(found->strengths[4], 0.8f));
    CHECK(Near(found->strengths[1], 0.3f) && Near(found->strengths[3], 0.3f) && found->strengths[5] == 0);
  }
  for (std::size_t size = 0; size < good.size(); ++size)
    CHECK(!Expression::Parse(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)), error));
  CHECK(!Expression::Parse(MakeExpression({.version = 1.3f}), error));
  CHECK(!Expression::Parse(MakeExpression({.frames = 0}), error));
  CHECK(!Expression::Parse(MakeExpression({.frames = 4}), error));
  CHECK(!Expression::Parse(MakeExpression({.frames = 5}), error));
  CHECK(!Expression::Parse(MakeExpression({.speed = 0}), error));
  CHECK(!Expression::Parse(MakeExpression({.format = 0}), error));
  CHECK(!Expression::Parse(MakeExpression({.target = 6}), error));
  CHECK(!Expression::Parse(MakeExpression({.blocks = 3}), error));
  CHECK(!Expression::Parse(MakeExpression({.step = 0}), error));
  CHECK(!Expression::Parse(MakeExpression({.step = std::numeric_limits<float>::quiet_NaN()}), error));
  CHECK(!Expression::Parse(MakeExpression({.spareBytes = 1}), error)); // more data than the expression needs
}

int main() {
  TestTargets();
  TestExpression();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
