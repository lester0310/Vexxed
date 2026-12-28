// Tests of the reader for moving textures, with files made here.
#include "files/film.hpp"
#include "part_builder.hpp"

#include <cstdio>
#include <limits>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static Bytes Make(float speed, std::uint32_t way, std::uint32_t count, const std::vector<std::string>& texts, std::size_t cut = 0) {
  Bytes data = Data(speed, way, count);
  for (const std::string& text : texts) {
    Put(data, static_cast<std::uint32_t>(text.size()));
    data.insert(data.end(), text.begin(), text.end());
  }
  data.resize(data.size() - cut);
  Builder builder;
  const auto file = builder.Add(0xFFFFFFFFu, "FILE");
  builder.Add(builder.Add(file, "MTRL"), "ATXT", data);
  return builder.Finish();
}

int main() {
  std::string error;
  const std::vector<std::string> names = {"water", "Y:\\Data\\Textures\\Water001.tga", "Y:\\Data\\Textures\\Water003.tga"};
  const auto list = FilmList::Parse(Make(15, 2, 2, names), error);
  CHECK(list && list->picturesPerSecond == 15 && list->names.size() == 2);
  CHECK(list && list->names.back() == "data\\textures\\water003.tgax");
  for (std::size_t cut = 1; cut < 80; ++cut)
    CHECK(!FilmList::Parse(Make(15, 2, 2, names, cut), error));
  CHECK(!FilmList::Parse(Make(15, 2, 3, names), error));
  CHECK(!FilmList::Parse(Make(15, 2, 0, names), error));
  CHECK(!FilmList::Parse(Make(15, 2, 0xFFFFFFFFu, names), error));
  CHECK(!FilmList::Parse(Make(15, 4, 2, names), error));
  CHECK(!FilmList::Parse(Make(0, 2, 2, names), error));
  CHECK(!FilmList::Parse(Make(std::numeric_limits<float>::quiet_NaN(), 2, 2, names), error));
  CHECK(!FilmList::Parse(Make(15, 2, 2, {"water", "nonsense", "nonsense"}), error));
  CHECK(!FilmList::Parse({}, error));

  Film film;
  film.pictures.resize(3);
  film.picturesPerSecond = 2;
  const auto number = [&](float seconds) { return &film.At(seconds) - film.pictures.data(); };
  CHECK(number(0) == 0 && number(0.6f) == 1 && number(1.4f) == 2 && number(1.6f) == 0 && number(-1) == 0);
  // Blended frame info (CBaseTexture::GetFrameInfo)
  const auto info = film.FrameAt(0.25f, true, 2);
  CHECK(info.blended && info.first == 0 && info.next == 1 && info.fraction > 0.4f && info.fraction < 0.6f);
  const auto rev = film.FrameAt(0.25f, true, 2 | 1);
  CHECK(rev.blended && rev.first != rev.next);
  film.picturesPerSecond = 0; // a texture that does not move
  CHECK(number(100) == 0 && !film.FrameAt(0.25f, true, 2).blended);

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
