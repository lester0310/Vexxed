// Tests of the reader for movies and of the decoder for their sound, with files made here.
#include "movie_builder.hpp"
#include "movies/movie_file.hpp"
#include "movies/movie_picture.hpp"

#include <cstdio>
#include <cstring>
#include <random>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool readOutside = false;

static std::optional<MovieFile> Open(const Bytes& data, std::string& error) {
  return MovieFile::Open(
      [&data](std::uint32_t offset, void* out, std::uint32_t size) {
        if (offset > data.size() || size > data.size() - offset) {
          readOutside = true;
          return false;
        }
        std::memcpy(out, data.data() + offset, size);
        return true;
      },
      static_cast<std::uint32_t>(data.size()), error);
}

// Reads everything. Returns the number of pictures.
static int ReadAll(MovieFile& movie, std::string& error) {
  int pictures = 0;
  std::vector<std::int16_t> samples;
  for (; auto part = movie.ReadNext(error); ++pictures) {
    for (const auto& sound : part->sound) {
      samples.clear();
      DecodeMovieSound(sound, movie.About().channels, samples, error);
    }
  }
  return pictures;
}

int main() {
  std::string error;
  std::vector<Bytes> pictures;
  for (const double level : {50.0, 100.0, 200.0})
    pictures.push_back(MakePicture({}, [&](int, int) -> std::array<double, 3> { return {level, 128, 128}; }));
  MovieOptions options;
  options.tracks = 2;
  const std::vector<Bytes> sounds = {MakeMovieSound({512, -768}, options.samples), MakeMovieSound({1024, 256}, options.samples)};
  const Bytes good = MakeMovie(options, pictures, sounds);
  auto movie = Open(good, error);
  CHECK(movie.has_value());
  if (!movie)
    return 1;
  CHECK(movie->About().width == 32 && movie->About().height == 32 && movie->About().pictures == 3 && movie->About().Seconds() == 0.12f);
  CHECK(movie->About().channels == 2 && movie->About().rate == 32000 && movie->About().tracks == 2 && movie->About().samples == 3 * 1280);
  std::vector<std::int16_t> samples;
  for (const Bytes& picture : pictures) {
    CHECK(movie->HasNext());
    const auto part = movie->ReadNext(error);
    CHECK(part && part->pixels == picture && part->sound == sounds);
    if (part)
      CHECK(DecodeMovieSound(part->sound[1], 2, samples, error));
  }
  CHECK(!movie->HasNext() && !movie->ReadNext(error));
  CHECK(samples.size() == 2 * 3 * 1280 && samples[0] == 1024 && samples[1] == 256 && samples.back() == 256);

  // One channel is heard on both sides, and the last group can be cut off.
  samples.clear();
  Bytes mono = MakeMovieSound({-512}, 15);
  CHECK(DecodeMovieSound(mono, 1, samples, error) && samples == std::vector<std::int16_t>(30, -512));
  CHECK(!DecodeMovieSound(mono, 2, samples, error) && !DecodeMovieSound({}, 1, samples, error));
  mono[7] = 200; // more samples than there are
  CHECK(!DecodeMovieSound(mono, 1, samples, error));
  // The samples before count: with the coefficient 1 (2048) and silence, the last one stays.
  Bytes held = MakeMovieSound({0}, 14);
  held[8] = 8;
  held[72] = 1;
  samples.clear();
  CHECK(DecodeMovieSound(held, 1, samples, error) && samples == std::vector<std::int16_t>(28, 256));

  // Without sound
  options.tracks = 0;
  const Bytes silent = MakeMovie(options, pictures, {});
  movie = Open(silent, error);
  CHECK(movie && movie->About().channels == 0 && ReadAll(*movie, error) == 3);

  for (std::size_t size = 0; size < good.size(); size += size < 0x70 ? 1 : 37) {
    const Bytes cut(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size));
    if (auto opened = Open(cut, error))
      CHECK(ReadAll(*opened, error) < 3);
  }
  std::mt19937 random(1);
  for (int i = 0; i < 20000; ++i) {
    Bytes damaged = good;
    // Mostly in the headers, where it hurts
    for (int k = 0; k < 2; ++k)
      damaged[random() % (i % 4 != 0 ? 0x70 : damaged.size())] = static_cast<std::uint8_t>(random() % 3 != 0 ? random() : 0xFF);
    if (auto opened = Open(damaged, error))
      ReadAll(*opened, error);
  }
  CHECK(!readOutside);

  std::printf("%s\n", failures == 0 ? "All tests passed" : "Tests failed");
  return failures == 0 ? 0 : 1;
}
