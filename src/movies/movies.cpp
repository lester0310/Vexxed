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
  // Checked by listening, and against the PlayStation 2 movies, which have a file for each language.
  switch (language) {
  case Language::French: return 1;
  case Language::German: return 2;
  case Language::Italian: return 3;
  case Language::Spanish: return 4;
  default: return 0;
  }
}

namespace {

// The name without its folders and its ending, in small letters
std::string Stem(std::string_view name) {
  const std::string small = Small(name.substr(name.find_last_of("/\\") + 1)); // npos + 1 is 0
  return small.substr(0, small.rfind('.'));
}

// The PlayStation 2 has a file for each language, such as cine1-gp.pss: e, f, g, i or s, then p for PAL or n for NTSC. The Xbox
// has only cine1-en.xmv. Gives the file in the wanted language, or `file` if there is none.
std::string InLanguage(const std::vector<GameDisc::FileName>& movies, const std::string& file, Language language) {
  const std::string stem = Stem(file);
  if (!Small(file).ends_with(".pss") || stem.size() < 3 || stem[stem.size() - 3] != '-' || (stem.back() != 'p' && stem.back() != 'n') ||
      std::string_view("efgis").find(stem[stem.size() - 2]) == std::string_view::npos)
    return file;
  const char letter = language == Language::German ? 'g' : language == Language::French ? 'f' : language == Language::Italian ? 'i'
                      : language == Language::Spanish ? 's' : 'e';
  for (const char signal : {'p', 'n'}) {
    const std::string wanted = stem.substr(0, stem.size() - 2) + letter + signal;
    for (const auto& movie : movies)
      if (Stem(movie.name) == wanted)
        return movie.name;
  }
  return file;
}

} // namespace

std::vector<GameDisc::FileName> ListMovies(const GameDisc& disc) {
  std::vector<GameDisc::FileName> movies = disc.ListFiles();
  std::erase_if(movies, [](const GameDisc::FileName& file) {
    const std::string name = Small(file.name);
    return !name.ends_with(".thp") && !name.ends_with(".pss") && !name.ends_with(".xmv");
  });
  return movies;
}

std::string FindMovie(const std::vector<GameDisc::FileName>& movies, std::string_view name) {
  const std::size_t folder = name.find_last_of("/\\");
  const std::string wanted = Small(folder == std::string_view::npos ? name : name.substr(folder + 1));
  if (wanted.empty())
    return {};
  if (wanted.empty())
    return {};
  const auto file = [](const GameDisc::FileName& movie) {
    return Small(std::string_view(movie.name).substr(movie.name.find_last_of('/') + 1)); // npos + 1 is 0
  };
  for (const auto& movie : movies)
    if (file(movie) == wanted)
      return movie.name;
  // A level can name the movie of another console, such as Cine1-ep.thp where the disc has Cine1-en.xmv.
  const std::size_t dot = wanted.rfind('.');
  const std::string stem = wanted.substr(0, dot);
  if (dot != std::string::npos)
    for (const auto& movie : movies)
      if (Stem(movie.name) == stem)
        return movie.name;
  for (const auto& movie : movies) // the first one that fits
    if (file(movie).starts_with(wanted))
      return movie.name;
  // Else another one of the same: cine1- for Cine1-ep, or attr for the Attract of the PlayStation 2 demo. A European one first.
  if (const std::size_t dash = stem.find('-'); dash != std::string::npos)
    for (const std::size_t length : {dash + 1, dash})
      for (const bool mustBeEuropean : {true, false})
        for (const auto& movie : movies)
          if (file(movie).starts_with(stem.substr(0, length)) && (!mustBeEuropean || Stem(movie.name).ends_with("p")))
            return movie.name;
  return {};
}

std::unique_ptr<MoviePlayer> OpenMovie(const GameDisc& disc, std::string_view name, Language language, Mixer* mixer, float volume,
                                       std::string& error, float start) {
  const auto movies = ListMovies(disc);
  std::string file = FindMovie(movies, name);
  if (!file.empty())
    file = InLanguage(movies, file, language);
  if (file.empty()) {
    error = "The game has no movie " + std::string(name);
    return nullptr;
  }
  auto source = OpenMovieSource(disc, file, error);
  if (!source)
    return nullptr;
  const std::uint32_t track = source->About().tracks > 1 ? MovieTrack(language) : 0;
  return MoviePlayer::Open(std::move(source), track, mixer, volume, error, start);
}

std::unique_ptr<MovieSource> OpenMovieSource(const GameDisc& disc, const std::string& file, std::string& error) {
  auto opened = disc.OpenFile(file);
  if (!opened) {
    error = "cannot be read";
    return nullptr;
  }
  if (!Small(file).ends_with(".thp"))
    return OpenFfmpegMovie(std::move(opened->read), opened->size, Small(file).ends_with(".pss"), error);
  auto movie = MovieFile::Open(std::move(opened->read), opened->size, error);
  return movie ? OpenThp(std::move(*movie)) : nullptr;
}

} // namespace vexxed
