// Tests of finding a level's music, with levels made here.
#include "files/level_music.hpp"

#include <cstdio>
#include <cstring>
#include <map>

using vexxed::FindLevelMusic;
using vexxed::FindLevelMusicTrack;
using vexxed::LevelMusic;
using vexxed::SoundInfo;
using Bytes = std::vector<std::uint8_t>;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void Add(Bytes& bytes, const Bytes& more) { bytes.insert(bytes.end(), more.begin(), more.end()); }

static Bytes Join(std::initializer_list<Bytes> parts) {
  Bytes joined;
  for (const Bytes& part : parts)
    Add(joined, part);
  return joined;
}

static Bytes Text(const std::string& text) { return Bytes(text.begin(), text.end()); }
static Bytes Name(const std::string& text) { return Join({{static_cast<std::uint8_t>(text.size())}, Text(text), {0}}); }

static Bytes Part(int type, const std::string& name, const Bytes& contents) {
  const std::size_t size = contents.size();
  return Join({{static_cast<std::uint8_t>(type | 0x80), 0, static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size)},
               Name(name), contents});
}
static Bytes TextOf(const std::string& name, const std::string& text) { return Part(11, name, Join({Text(text), {0}})); }
static Bytes Number(const std::string& name, int value) {
  return Part(9, name, {static_cast<std::uint8_t>(value >> 8), static_cast<std::uint8_t>(value)});
}
static Bytes File(std::initializer_list<Bytes> parts) { return Join({{1}, Text("ati"), Join(parts)}); }

static Bytes Link(const std::string& cause, const Bytes& settings, const Bytes& events) {
  return Part(1, "LINK", Join({Part(2, "CAUSE", Join({Name(cause), settings})), Part(1, "EVENTS", events)}));
}
static Bytes Object(const Bytes& links) { return Part(2, "ACTOR", Join({Name("deity.atr"), Part(1, "LINKS", links)})); }
static Bytes Sound(int action, const std::string& sound) {
  return Part(2, "EVENT", Join({Name("Play sound"), Number("A", action), TextOf("SOUNDFILE", sound)}));
}

static std::map<std::string, Bytes> files;

static LevelMusic FindTrack(bool isNight = false) {
  return FindLevelMusicTrack(
      "level.atr",
      [](const std::string& name, std::string& error) {
        const auto found = files.find(name);
        error = "missing";
        return found == files.end() ? std::nullopt : std::optional(found->second);
      },
      [](int number) -> std::optional<SoundInfo> { // 1 to 99 is music, and the even ones repeat
        if (number > 200)
          return std::nullopt;
        SoundInfo info;
        info.type = SoundInfo::Type::Stream;
        info.category = number < 100 ? SoundInfo::Category::Music : SoundInfo::Category::Effects;
        info.plays = number % 2;
        return info;
      },
      isNight);
}

static std::optional<int> Find(bool isNight = false) {
  const LevelMusic track = FindTrack(isNight);
  return track.loop != 0 ? std::optional(track.loop) : track.intro != 0 ? std::optional(track.intro) : std::nullopt;
}

static void SetLevel(const Bytes& links) { files["data\\level.ati"] = File({Object(links)}); }

static void TestInside() {
  CHECK(!Find());
  files["level.atr"] = File({Part(2, "ACTOR", Join({Name("x"), TextOf("ACTORINSTANCES", "Y:\\Data\\Level.ati")}))});
  CHECK(!Find());
  const Bytes enter = Number("AN", 1024), leave = Number("AN", 2048);
  SetLevel(Join({Link("Level.", leave, Sound(1, "S=2")), Link("Level.", enter, Join({Sound(2, "S=4"), Sound(1, "S=100"), Sound(1, "S=300"),
                                                                                     Sound(1, "x"), Sound(1, "S=")}))}));
  CHECK(!Find()); // stopped, not music, unknown, damaged
  SetLevel(Link("Level.", enter, Join({Sound(1, "S=7,V=2,0"), Sound(1, "S=8"), Sound(1, "S=10")})));
  CHECK(Find() == 8); // 7 is an introduction
  const LevelMusic introAndLoop = FindTrack();
  CHECK(introAndLoop.intro == 7 && introAndLoop.loop == 8);
  SetLevel(Join({Link("Level.", enter, Sound(1, "S=7")), Link("Setup", {}, Sound(1, "S=8"))}));
  const LevelMusic splitTrack = FindTrack();
  CHECK(splitTrack.intro == 7 && splitTrack.loop == 8);
  SetLevel(Join({Link("Setup", {}, Sound(1, "S=12")), Link("Entered", {}, Sound(1, "S=14"))}));
  CHECK(Find() == 12);
}

static void TestOutside() {
  const auto history = [](int value) {
    return Part(2, "EVENT", Join({Name("Hist"), TextOf("HSTF", "$\\Data\\History\\Game.hst"), Number("ITM", 109), Number("VAL", value)}));
  };
  SetLevel(Join({Link("Setup", {}, Sound(1, "S=12")), Link("Level.", Number("AN", 2048), history(0)), Link("Level.", Number("AN", 1024), history(2))}));
  CHECK(Find() == 12); // without the administrator
  const auto music = [](int place, int time, const std::string& sound) {
    return Link("Name", TextOf("NAME", "PlayMusic"),
                Join({Part(2, "EVENT", Join({Name("lc_ch"), Number("CH", 36), Number("C", time)})),
                      Part(2, "EVENT", Join({Name("lc_hist"), TextOf("H", "$\\Data\\History\\Game.hst"), Number("N", 109), Number("V1", place)})),
                      Sound(2, "S=20"), Sound(1, sound)}));
  };
  files["data\\actors\\devices\\autospawnadministrator\\autospawnadministrator.atr"] =
      File({Object(Join({music(1, 6, "S=30"), music(1, 7, "S=32"), music(2, 6, "S=34"), music(2, 7, "S=136")}))});
  CHECK(Find() == 34 && Find(true) == 136);
}

int main() {
  TestInside();
  TestOutside();
  if (failures == 0)
    std::printf("All level music tests passed\n");
  return failures == 0 ? 0 : 1;
}
