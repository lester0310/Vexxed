// Tests of the sounds that links play at objects of a level, with sounds made here.
#include "audio/level_sounds.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }

// All sounds are one second long. 5 (intro) and 6 (loop) are music, and 2 and 6 repeat.
static SoundPlayer::Source Sounds() {
  const auto readInfo = [](int number) {
    SoundInfo info;
    info.type = SoundInfo::Type::Sample;
    info.dataNumber = number;
    info.category = (number == 5 || number == 6) ? SoundInfo::Category::Music : SoundInfo::Category::Effects;
    info.plays = (number == 2 || number == 6) ? 0 : 1;
    info.isPlaced = true;
    info.nearest = 2;
    info.farthest = 10;
    info.rolloff = 1;
    if (number == 10) { // plays only on grass, and if its other condition is 1
      info.type = SoundInfo::Type::List;
      info.dataNumber = 0;
      info.conditions = {0, 1};
      info.conditionValues = {4, 2};
      info.members.push_back({1, 100, {3, 1}});
    }
    return std::optional(info);
  };
  return {readInfo, [](int) { return std::optional(Sound{1, 1000, std::vector<std::int16_t>(1000, 10000)}); }};
}

struct Level {
  Mixer mixer{1000};
  SoundPlayer player{mixer, Sounds()};
  LevelSounds sounds{player};
  Listener listener{{0, 0, 0}, {1, 0, 0}};
  Vector place = {5, 0, 0};

  void Play(Parts values, std::size_t object = 1) {
    Parts parts;
    parts.push_back(LinkOf(Cause("Setup"), {Event("Play sound", std::move(values))}));
    sounds.Handle(object, ReadLinks(Group("actor", std::move(parts))).All()[0].events[0]);
  }
  void Step(float seconds = 0) {
    std::vector<float> out(static_cast<std::size_t>(seconds * 1000) * 2);
    mixer.Mix(out.data(), out.size() / 2);
    player.Update(seconds);
    sounds.Update(listener, [this](std::size_t, const std::string&) { return place; });
  }
  std::size_t Playing() const { return mixer.CountPlaying(); }
};

static void TestDistance() {
  SoundInfo info;
  info.nearest = 2;
  info.farthest = 10;
  info.rolloff = 1;
  CHECK((SoundPlayer::Place{100, 0}.VolumeOf(info)) == 1);
  info.isPlaced = true;
  CHECK((SoundPlayer::Place{2, 0}.VolumeOf(info)) == 1 && Near(SoundPlayer::Place{4, 0}.VolumeOf(info), 0.5f));
  CHECK(Near(SoundPlayer::Place{10, 0}.VolumeOf(info), 0.2f) && Near(SoundPlayer::Place{100, 0}.VolumeOf(info), 0.2f));
  const Listener listener{{1, 0, 0}, {0, 0, 1}};
  const auto place = listener.Hear({1, 3, -4});
  CHECK(Near(place.distance, 5) && Near(place.side, -0.8f) && listener.Hear({1, 0, 0}).side == 0);
}

static void TestStart() {
  Level level;
  level.Play({Words("soundfile", "S=1"), Value("a", 1), Value("dv", 6)});
  level.Play({Words("soundfile", "S=5"), Value("a", 1), Value("dv", -1)}); // music
  level.Play({Words("soundfile", "0"), Value("a", 1)});
  CHECK(level.sounds.Count() == 1 && level.Playing() == 0);
  level.place = {7, 0, 0};
  level.Step();
  CHECK(level.Playing() == 0); // it waits until he is near
  level.place = {5, 0, 0};
  level.Step();
  CHECK(level.Playing() == 1);
  level.place = {50, 0, 0};
  level.Step(0.5f);
  CHECK(level.Playing() == 1); // and then goes on
  level.Step(0.6f);
  level.Step();
  CHECK(level.Playing() == 0 && level.sounds.Count() == 0);
}

static void TestNear() {
  Level level;
  level.Play({Words("soundfile", "S=2,V=0,0"), Value("a", 1), Value("dv", 6), Value("f", 8), Value("sc", 3)});
  level.Step();
  CHECK(level.Playing() == 1);
  level.place = {7, 0, 0};
  level.Step(0.1f);
  CHECK(level.Playing() == 0 && level.sounds.Count() == 1);
  level.place = {4, 0, 0};
  level.Step(3);
  CHECK(level.Playing() == 1);
  // A stop needs only the slot, and only the right object has it.
  level.Play({Words("soundfile", "0"), Value("a", 2), Value("sc", 3)}, 2);
  level.Play({Words("soundfile", "0"), Value("a", 2), Value("sc", 4)});
  CHECK(level.Playing() == 1);
  level.Play({Words("soundfile", "0"), Value("a", 2), Value("sc", 3)});
  level.Step();
  CHECK(level.Playing() == 0 && level.sounds.Count() == 0);
}

static void TestSlots() {
  Level level;
  const auto play = [&](const char* sound, int slot, int owner = 0) {
    level.Play({Words("soundfile", sound), Value("a", 1), Value("sc", slot), Value("lg", owner), Value("dv", -1)});
    level.Step();
  };
  play("S=1", 1);
  play("S=2", 1); // in the place of the first one
  CHECK(level.Playing() == 1 && level.sounds.Count() == 1);
  play("S=1", 0);
  play("S=3", 0); // these are known by their numbers
  CHECK(level.Playing() == 3);
  play("S=2", 1, 1); // of the level
  CHECK(level.Playing() == 4);
  level.sounds.Remove(1);
  level.Step();
  CHECK(level.Playing() == 1 && level.sounds.Count() == 1);
  level.Play({Words("soundfile", "0"), Value("a", 0x4000)});
  level.Step();
  CHECK(level.Playing() == 0 && level.sounds.Count() == 0);
}

static void TestEnd() {
  Level level;
  level.Play({Words("soundfile", "S=1"), Value("a", 1), Value("dv", -1), Value("sc", 4), Value("lg", 1)});
  level.Play({Words("soundfile", "S=3"), Value("a", 1), Value("dv", -1)}); // nobody hears of one without a number
  level.Step();
  CHECK(level.sounds.TakeEnded().empty());
  level.Step(1.1f);
  level.Step();
  const auto ended = level.sounds.TakeEnded();
  CHECK(ended.size() == 1 && ended[0].slot == 4 && ended[0].whose == 1 && level.sounds.TakeEnded().empty());
  level.Play({Words("soundfile", "S=1"), Value("a", 1), Value("dv", -1), Value("sc", 1)});
  level.Step();
  level.Play({Words("soundfile", "0"), Value("a", 2), Value("sc", 1)}); // stopped, which is no end
  level.Step();
  CHECK(level.sounds.Count() == 0 && level.sounds.TakeEnded().empty());
}

// An octave deeper, a sound takes twice as long.
static void TestPitch() {
  Level level;
  level.Play({Words("soundfile", "S=1"), Value("a", 65), Value("dv", -1), Value("pit", 1), Value("pip", -1200)});
  level.Step();
  level.Step(1.5f);
  CHECK(level.Playing() == 1);
  level.Step(0.6f);
  CHECK(level.Playing() == 0);

  Level other;
  other.Play({Words("soundfile", "S=1"), Value("a", 1), Value("dv", -1)});
  other.Step();
  other.Step(0.5f);
  other.Play({Words("soundfile", "S=1"), Value("a", 64), Value("pip", 1200)}); // while it plays
  other.Step(0.3f);
  CHECK(other.Playing() == 0);
}

// A machine can ask for and change the volume and the pitch of a sound with a number.
static void TestValues() {
  Level level;
  level.Play({Words("soundfile", "S=1"), Value("a", 1), Value("dv", -1), Value("sc", 1)}, 3);
  level.Step();
  CHECK(level.sounds.Value(3, 1, false) == 1 && level.sounds.Value(3, 1, true) == 0);
  level.sounds.Set(3, 1, false, 0.25f);
  level.sounds.Set(3, 1, true, 9000);
  CHECK(level.sounds.Value(3, 1, false) == 0.25f && level.sounds.Value(3, 1, true) == 4800);
  CHECK(level.sounds.Value(3, 2, false) == 0 && level.sounds.Value(4, 1, false) == 0);
}

// One sound waits, and goes on with the rest of its second.
static void TestPause() {
  Level level;
  const auto tell = [&](int does) {
    level.Play({Words("soundfile", "S=1"), Value("a", does), Value("sc", 1), Value("dv", -1)});
    level.Step();
  };
  tell(1);
  level.Step(0.7f);
  tell(4);
  level.Step(3);
  CHECK(level.Playing() == 1);
  tell(8);
  level.Step(0.2f);
  CHECK(level.Playing() == 1);
  level.Step(0.2f);
  CHECK(level.Playing() == 0);
}

// All sounds stand still for a moment, and go on where they were.
static void TestHush() {
  Level level;
  level.Play({Words("soundfile", "S=1"), Value("a", 1), Value("dv", -1)});
  level.Step();
  level.Play({Words("soundfile", "0"), Value("a", 1024)});
  level.Step(3);
  CHECK(level.Playing() == 1);
  level.Play({Words("soundfile", "0"), Value("a", 2048)});
  level.Step(1.1f);
  CHECK(level.Playing() == 0);
}

static void TestGround() {
  constexpr std::uint32_t kGrass = 2, kStone = 128;
  const auto count = [](std::optional<std::uint32_t> ground, const char* file) {
    Level level;
    level.sounds.SetGround([&](std::size_t object) { return object == 1 ? ground : std::nullopt; });
    level.Play({Words("soundfile", file), Value("a", 1), Value("f", 4)});
    level.Step();
    return level.Playing();
  };
  CHECK(count(kGrass, "S=10,V=0,0,V=1,1") == 1 && count(kStone, "S=10,V=0,0,V=1,1") == 0 && count(kGrass, "S=10") == 0);
  CHECK(count(kStone, "S=1,V=0,0") == 1 && count(std::nullopt, "S=1,V=0,0") == 0); // in the air
}

static void TestPanAndDynamicMusic() {
  // Pan action (0x80) shifts a playing sound's balance.
  Level level;
  level.Play({Words("soundfile", "S=2"), Value("a", 1), Value("sc", 1), Value("dv", -1)});
  level.Step();
  level.Play({Words("soundfile", "S=2"), Value("a", 128), Value("sc", 1), Value("pat", 1), Value("pap", 1)});
  level.Step(0.05f);
  CHECK(level.Playing() == 1);

  // Initial music is not double-started by a duplicate Setup link, and ambient music switches cleanly.
  Level music;
  music.sounds.PlayMusic();
  const auto first = music.player.Play(5);
  music.sounds.SetInitialMusic(5, first);
  music.Play({Words("soundfile", "S=5"), Value("a", 1), Value("dv", -1)});
  music.Step();
  CHECK(music.Playing() == 1);
  music.sounds.SwitchAmbientMusic(5);
  CHECK(music.Playing() == 1);

  // An event also stops the music that the port has started without one.
  music.Play({Words("soundfile", "S=5"), Value("a", 2)});
  music.Step(0.6f);
  CHECK(music.Playing() == 0 && music.sounds.CurrentMusic() == 0);

  // Intro music plays first, ignores premature loop starts, and seamlessly transitions to the looping track when done.
  Level intro;
  intro.sounds.PlayMusic();
  const auto introHandle = intro.player.Play(5);
  intro.sounds.SetInitialMusic(5, introHandle, 6);
  intro.Play({Words("soundfile", "S=6"), Value("a", 1), Value("dv", -1)});
  intro.Step(0.5f);
  CHECK(intro.Playing() == 1 && intro.sounds.CurrentMusic() == 5);
  intro.Step(0.6f);
  intro.Step(0.1f);
  CHECK(intro.Playing() == 1 && intro.sounds.CurrentMusic() == 6);
}

int main() {
  TestPanAndDynamicMusic();
  TestGround();
  TestValues();
  TestPause();
  TestHush();
  TestPitch();
  TestEnd();
  TestDistance();
  TestStart();
  TestNear();
  TestSlots();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
