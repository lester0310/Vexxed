#include "movies.hpp"

#include <algorithm>
#include <utility>

namespace vexxed {
namespace {

std::string Small(std::string_view text) {
  std::string small(text);
  for (char& letter : small)
    if (letter >= 'A' && letter <= 'Z')
      letter = static_cast<char>(letter - 'A' + 'a');
  return small;
}

} // namespace

std::optional<Language> FindLanguage(std::string_view name) {
  static constexpr std::pair<std::string_view, Language> kNames[] = {{"english", Language::English},
                                                                     {"french", Language::French},
                                                                     {"german", Language::German},
                                                                     {"italian", Language::Italian},
                                                                     {"spanish", Language::Spanish}};
  const std::string wanted = Small(name);
  for (const auto& [known, language] : kNames)
    if (known == wanted)
      return language;
  return std::nullopt;
}

std::uint32_t MovieTrack(Language language) {
  // CJinxedGame::Begin in JinxedGame.cpp writes these numbers into its settings.
  switch (language) {
  case Language::German: return 1;
  case Language::French: return 2;
  case Language::Italian: return 3;
  case Language::Spanish: return 4;
  default: return 0;
  }
}

std::vector<GameDisc::FileName> ListMovies(const GameDisc& disc) {
  std::vector<GameDisc::FileName> movies = disc.ListFiles();
  std::erase_if(movies, [](const GameDisc::FileName& file) { return !Small(file.name).ends_with(".thp"); });
  return movies;
}

std::string FindMovie(const std::vector<GameDisc::FileName>& movies, std::string_view name) {
  const std::size_t folder = name.find_last_of("/\\");
  const std::string wanted = Small(folder == std::string_view::npos ? name : name.substr(folder + 1));
  if (wanted.empty())
    return {};
  const GameDisc::FileName* found = nullptr;
  for (const auto& movie : movies) {
    const std::string file = Small(std::string_view(movie.name).substr(movie.name.find_last_of('/') + 1)); // npos + 1 is 0
    if (file == wanted)
      return movie.name;
    if (!found && file.starts_with(wanted))
      found = &movie;
  }
  return found ? found->name : std::string();
}

std::unique_ptr<MoviePlayer> OpenMovie(const GameDisc& disc, std::string_view name, Language language, Mixer* mixer, float volume,
                                       std::string& error, float start) {
  const std::string file = FindMovie(ListMovies(disc), name);
  auto opened = file.empty() ? std::nullopt : disc.OpenFile(file);
  if (!opened) {
    error = "The game has no movie " + std::string(name);
    return nullptr;
  }
  auto movie = MovieFile::Open(std::move(opened->read), opened->size, error);
  if (!movie)
    return nullptr;
  const std::uint32_t track = movie->About().tracks > 1 ? MovieTrack(language) : 0;
  return MoviePlayer::Open(std::move(*movie), track, mixer, volume, error, start);
}

} // namespace vexxed
