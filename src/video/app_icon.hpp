// The icon of the game and the Explorer, for the Dock, the task bar and the window.
#pragma once

struct SDL_Surface;
struct SDL_Window;

namespace vexxed {

SDL_Surface* LoadAppIcon(); // the caller destroys it; null if it fails
void SetAppIcon(SDL_Window* window);

} // namespace vexxed
