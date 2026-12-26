#include "movie_screen.hpp"

#include "movies/movie_player.hpp"
#include "video/picture.hpp"

namespace vexxed {

void DrawMovie(const MoviePlayer& movie) {
  DrawColor({0, 0, 0}, 1);
  DrawPicture(movie.Picture(), FitOnScreen(movie.Picture()));
}

} // namespace vexxed
