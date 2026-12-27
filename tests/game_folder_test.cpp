// Tests of a game that lies in a folder instead of a disc image. The files are made up.
#include "files/game_disc.hpp"
#include "movies/movies.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void Write(const std::filesystem::path& path, const std::string& bytes) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

static std::string Big32(std::uint32_t value) {
  std::string out;
  for (int shift = 24; shift >= 0; shift -= 8)
    out += static_cast<char>(value >> shift & 0xFF);
  return out;
}

int main() {
  const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  const std::filesystem::path root = std::filesystem::temp_directory_path() / ("vexxed-game-folder-" + std::to_string(now));
  const std::filesystem::path game = root / u8"Zoë" / "game"; // a name that is not ASCII, as a user's folder may have
  const std::u8string utf8 = game.u8string();
  const std::string path(utf8.begin(), utf8.end());
  std::filesystem::create_directories(game);
  std::string error;

  CHECK(!GameDisc::Open(path, error) && error.find("supertree0.tre") != std::string::npos);

  const std::string name = "data\\a.txt", text = "hello";
  Write(game / GameDisc::kArchive, Big32(1) + Big32(20) + Big32(5) + Big32(Crc32(name.data(), name.size())) + Big32(Crc32(text.data(), text.size())) + text);
  Write(game / "Data" / "Videos" / "Two-x.thp", "0123456789");
  Write(game / "Data" / "Videos" / "One-x.thp", "abc");
  {
    const auto disc = GameDisc::Open(path, error);
    CHECK(disc);
    if (disc) {
      const auto archive = disc->OpenArchive(error);
      const auto* entry = archive ? archive->Find("data/a.txt") : nullptr;
      const auto data = entry ? archive->Read(*entry) : std::nullopt;
      CHECK(data && std::string(data->begin(), data->end()) == text);

      const auto movies = ListMovies(*disc);
      CHECK(movies.size() == 2 && movies[0].name == "Data/Videos/One-x.thp" && movies[0].size == 3 && movies[1].size == 10);
      const auto movie = disc->OpenFile(FindMovie(movies, "two"));
      char part[4] = {};
      CHECK(movie && movie->size == 10 && movie->read(6, part, 4) && std::string(part, 4) == "6789");
      CHECK(movie && !movie->read(7, part, 4) && !movie->read(11, part, 0));
      CHECK(movie && movie->read(0, part, 2) && part[0] == '0'); // a wrong read breaks nothing
      CHECK(!disc->OpenFile("Data/Videos/Three.thp") && !disc->OpenFile("Data"));
    }
  }

  Write(game / GameDisc::kArchive, Big32(1) + Big32(20) + Big32(5) + Big32(0) + Big32(0) + "he"); // the copy was not finished
  const auto disc = GameDisc::Open(path, error);
  CHECK(disc && !disc->OpenArchive(error));

  std::error_code problem;
  std::filesystem::remove_all(root, problem);
  std::printf("%s\n", failures == 0 ? "All tests passed" : "Tests failed");
  return failures == 0 ? 0 : 1;
}
