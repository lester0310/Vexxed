// Checks how the poles of a level are found, with a level and files made here.
#include "player/poles.hpp"
#include "part_builder.hpp"

#include <cmath>
#include <cstdio>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static Bytes Join(std::initializer_list<Bytes> parts) {
  Bytes out;
  for (const Bytes& part : parts)
    out.insert(out.end(), part.begin(), part.end());
  return out;
}
static Bytes Name(const std::string& text) { return Join({{static_cast<std::uint8_t>(text.size())}, Text(text), {0}}); }
// A part whose size is stored in 2 bytes
static Bytes Part2(int type, const std::string& name, const Bytes& contents) {
  const auto size = contents.size();
  return Join({{static_cast<std::uint8_t>(0x80 | type), 0, static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size)},
               Name(name), contents});
}
static Bytes TypeFile(const Bytes& settings) {
  return Join({{1}, Text("atr"), Part2(2, "ACTOR", Join({Name("x.atr"), Part2(1, "ACTOR_VARIABLES", settings)}))});
}

int main() {
  int reads = 0;
  const auto read = [&](const std::string& name, std::string& error) -> std::optional<std::vector<std::uint8_t>> {
    ++reads;
    if (name == "pole")
      return TypeFile(Part2(10, "TYPE", Data(536870912.0f)));
    if (name == "box")
      return TypeFile(Part2(10, "TYPE", Data(2.0f)));
    error = "there is no such file";
    return std::nullopt;
  };
  std::string error;
  const auto file = ParseCompiledText(*read("pole", error), error);
  CHECK(file && file->size() == 1);

  LinkedLevel level;
  const auto add = [&](const std::shared_ptr<const LinkedLevel::Type>& type, float x, float length) {
    LinkedLevel::Object object;
    object.type = type;
    object.region.types = 4;
    object.place = PlaceObject({x, 5, 7}, {0, 30, 0}, {1, length, 1});
    level.objects.push_back(object);
  };
  const auto typeOf = [](const char* name) {
    LinkedLevel::Type type;
    type.file = name;
    return std::make_shared<const LinkedLevel::Type>(type);
  };
  const auto pole = typeOf("pole");
  add(typeOf("box"), 1, 2);
  add(pole, 2, 6);
  add(typeOf("missing"), 3, 2);
  add(pole, 4, 9);
  reads = 0;
  const auto poles = FindPoles(level, read);
  CHECK(poles.size() == 2 && reads == 3); // each type once
  CHECK(!poles.empty() && poles[0].types == 4);
  if (poles.size() == 2) {
    CHECK(poles[0].middle[0] == 2 && poles[0].middle[1] == 5 && poles[0].middle[2] == 7 && std::fabs(poles[0].half - 3) < 0.001f);
    CHECK(poles[1].middle[0] == 4 && std::fabs(poles[1].half - 4.5f) < 0.001f);
  }
  if (failures == 0)
    std::puts("All checks passed");
  return failures == 0 ? 0 : 1;
}
