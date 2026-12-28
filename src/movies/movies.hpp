// Finds the movies of the game by name, and starts them. The levels do this with links; the menus and the option --movie can
// do it, too:
//
//   auto movie = OpenMovie(disc, "Cine1", Language::English, &mixer, 1, error);
//   in each frame: movie->Update(seconds); DrawMovie(*movie); and movie->Skip() when the player presses Start.
//   When movie->Now() is not State::Playing any more, go on with what follows.
#pragma once

#include "files/game_disc.hpp"
#include "movies/movie_player.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

// The numbers of the original: see game_language_settings.cpp of Vexx Decompiled. There, 2 is British English and 5 Japanese.
enum class Language { English = 1, French = 3, German = 4, Spanish = 6, Italian = 7 };

// By its English name, such as "German", or nothing. Capital letters do not matter.
std::optional<Language> FindLanguage(std::string_view name);

// Which track of the sound has this language. A movie without speech has only one.
std::uint32_t MovieTrack(Language language);

// All movies on the disc
std::vector<GameDisc::FileName> ListMovies(const GameDisc& disc);

// The file of a movie, or an empty name. `name`: its file name, such as Cine1-ep.thp, the first part of it, or what a link
// says, such as $/Data\Videos\Cine1-ep.thp. Capital letters do not matter.
std::string FindMovie(const std::vector<GameDisc::FileName>& movies, std::string_view name);

// Reads a file that ListMovies has, whatever its format. Returns nothing, and a message in `error`, if it cannot be played.
std::unique_ptr<MovieSource> OpenMovieSource(const GameDisc& disc, const std::string& file, std::string& error);

// Starts a movie. Returns nothing, and a message in `error`, if there is none with this name or it cannot be played.
// The disc must stay open until the player is gone. For the others, see MoviePlayer::Open.
std::unique_ptr<MoviePlayer> OpenMovie(const GameDisc& disc, std::string_view name, Language language, Mixer* mixer, float volume,
                                       std::string& error, float start = 0);

} // namespace vexxed
