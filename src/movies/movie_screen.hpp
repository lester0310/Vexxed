// Shows a movie in the window.
#pragma once

namespace vexxed {

class MoviePlayer;

// Fills the 4:3 part in the middle of the window with the picture, and the sides with black. The player must stay until the
// frame has been drawn, and must not go on before that.
void DrawMovie(const MoviePlayer& movie);

} // namespace vexxed
