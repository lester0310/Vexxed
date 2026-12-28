// Tests of the player for movies, with a movie made here.
#include "movie_builder.hpp"
#include "movies/movie_player.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

constexpr int kPictures = 50; // 2 seconds
constexpr float kFrame = 1 / 60.0f;

static std::optional<MovieFile> Open(const Bytes& data) {
  std::string error;
  return MovieFile::Open(
      [&data](std::uint32_t offset, void* out, std::uint32_t size) {
        if (offset > data.size() || size > data.size() - offset)
          return false;
        std::memcpy(out, data.data() + offset, size);
        return true;
      },
      static_cast<std::uint32_t>(data.size()), error);
}

// Picture number i has the brightness 5 * i.
static int Number(const MoviePlayer& player) { return player.Picture().pixels[1] / 5; }

int main() {
  std::vector<Bytes> pictures;
  for (int i = 0; i < kPictures; ++i)
    pictures.push_back(MakePicture({}, [&](int, int) -> std::array<double, 3> { return {5.0 * i, 128, 128}; }));
  MovieOptions options;
  options.tracks = 2;
  Bytes data = MakeMovie(options, pictures, {MakeMovieSound({512, 512}, 1280), MakeMovieSound({1024, 1024}, 1280)});
  std::string error;
  std::vector<float> out(2 * 800);

  // To its end, with the sound of the second track, like the recorder does it
  {
    Mixer mixer(48000);
    CHECK(!MoviePlayer::Open(*Open(data), 2, &mixer, 1, error));
    const auto player = MoviePlayer::Open(*Open(data), 1, &mixer, 1, error);
    CHECK(player && Number(*player) == 0);
    int frames = 0;
    for (; player->Now() == MoviePlayer::State::Playing && frames < 1000; ++frames) {
      player->Update(kFrame);
      if (player->Now() != MoviePlayer::State::Playing)
        break;
      CHECK(std::abs(Number(*player) - player->Seconds() * 25) <= 1.001f);
      CHECK(std::abs(player->Seconds() - static_cast<float>(frames + 1) * kFrame) < 0.001f);
      mixer.Mix(out.data(), 800);
      if (frames > 3)
        CHECK(std::abs(out[1000] - 1024 / 32768.0f) < 0.0005f);
    }
    CHECK(player->Now() == MoviePlayer::State::Finished && player->Error().empty() && std::abs(frames - 120) <= 1);
    CHECK(Number(*player) == kPictures - 1);
    player->Skip();
    CHECK(player->Now() == MoviePlayer::State::Finished);
  }
  // The pictures follow the sound when that is slower, and when the program stood still.
  {
    Mixer mixer(48000);
    const auto player = MoviePlayer::Open(*Open(data), 0, &mixer, 1, error);
    for (int i = 0; i < 80; ++i) {
      player->Update(kFrame);
      mixer.Mix(out.data(), 760);
    }
    CHECK(std::abs(player->Seconds() - 80 * 760 / 48000.0f) < 0.08f);
    for (int i = 0; i < 20; ++i)
      mixer.Mix(out.data(), 800);
    player->Update(kFrame);
    CHECK(std::abs(player->Seconds() - (80 * 760 + 20 * 800) / 48000.0f) < 0.08f);
    player->Skip();
    CHECK(player->Now() == MoviePlayer::State::Skipped);
    mixer.Mix(out.data(), 800);
    mixer.Mix(out.data(), 800);
    CHECK(mixer.Queue().IsEmpty() && out[1000] == 0);
  }
  // Without a mixer, and in large steps
  {
    const auto player = MoviePlayer::Open(*Open(data), 0, nullptr, 1, error);
    player->Update(1);
    CHECK(Number(*player) == 25);
    player->Update(5);
    CHECK(player->Now() == MoviePlayer::State::Finished && Number(*player) == kPictures - 1);
  }
  // From the middle
  {
    Mixer mixer(48000);
    const auto player = MoviePlayer::Open(*Open(data), 0, &mixer, 1, error, 1.2f);
    CHECK(player && Number(*player) == 30 && std::abs(player->Seconds() - 1.2f) < 0.001f);
    int frames = 0;
    for (; player->Now() == MoviePlayer::State::Playing && frames < 1000; ++frames) {
      player->Update(kFrame);
      mixer.Mix(out.data(), 800);
    }
    CHECK(std::abs(frames - 48) <= 1);
  }
  // Pause freezes picture and sound, and Resume continues from the same place.
  {
    Mixer mixer(48000);
    const auto player = MoviePlayer::Open(*Open(data), 0, &mixer, 1, error);
    for (int i = 0; i < 30; ++i) {
      player->Update(kFrame);
      mixer.Mix(out.data(), 800);
    }
    const float pausedSeconds = player->Seconds();
    const int pausedPicture = Number(*player);
    player->Pause();
    CHECK(player->IsPaused() && player->Now() == MoviePlayer::State::Playing);
    for (int i = 0; i < 30; ++i) {
      player->Update(kFrame);
      mixer.Mix(out.data(), 800);
    }
    CHECK(player->Seconds() == pausedSeconds && Number(*player) == pausedPicture && out[1000] == 0);
    player->Resume();
    CHECK(!player->IsPaused());
    for (int i = 0; i < 200 && player->Now() == MoviePlayer::State::Playing; ++i) {
      player->Update(kFrame);
      mixer.Mix(out.data(), 800);
    }
    CHECK(player->Now() == MoviePlayer::State::Finished && Number(*player) == kPictures - 1);
  }
  // The file ends in the middle: it finishes there, and says why.
  {
    data.resize(data.size() / 2);
    const auto player = MoviePlayer::Open(*Open(data), 0, nullptr, 1, error);
    for (int i = 0; i < 1000 && player->Now() == MoviePlayer::State::Playing; ++i)
      player->Update(kFrame);
    CHECK(player->Now() == MoviePlayer::State::Finished && !player->Error().empty());
    CHECK(Number(*player) >= kPictures / 2 - 2 && player->Seconds() < 1.1f);
  }

  std::printf("%s\n", failures == 0 ? "All tests passed" : "Tests failed");
  return failures == 0 ? 0 : 1;
}
