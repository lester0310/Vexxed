// Tests of how movies and their languages are found. The names of the files are made up.
#include "movies/movies.hpp"

#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

int main() {
  const std::vector<GameDisc::FileName> movies = {{"Data/Films/First-long.thp", 1}, {"Data/Films/First.thp", 1}, {"second-x.thp", 1}};
  CHECK(FindMovie(movies, "first.THP") == "Data/Films/First.thp");
  CHECK(FindMovie(movies, "First") == "Data/Films/First-long.thp"); // the first one that fits
  CHECK(FindMovie(movies, "$/Data\\Films\\first-long.thp") == "Data/Films/First-long.thp");
  CHECK(FindMovie(movies, "SECOND") == "second-x.thp");
  CHECK(FindMovie(movies, "third").empty() && FindMovie(movies, "").empty() && FindMovie(movies, "Films/").empty());

  CHECK(FindLanguage("german") == Language::German && FindLanguage("Italian") == Language::Italian && !FindLanguage("Latin"));
  CHECK(MovieTrack(Language::English) == 0 && MovieTrack(Language::German) == 1 && MovieTrack(Language::French) == 2);
  CHECK(MovieTrack(Language::Italian) == 3 && MovieTrack(Language::Spanish) == 4);

  std::printf("%s\n", failures == 0 ? "All tests passed" : "Tests failed");
  return failures == 0 ? 0 : 1;
}
