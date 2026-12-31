// What the program has to do differently on some systems.
#pragma once

#include "menu/graphics_settings.hpp"

#include <functional>
#include <string>

namespace vexxed {

#if defined(__ANDROID__)
constexpr bool kCanChooseFolders = false; // SDL cannot ask for one there
constexpr bool kHasWindow = false;        // the game always fills the screen
#else
constexpr bool kCanChooseFolders = true;
constexpr bool kHasWindow = true;
#endif

// Call first. On Android nobody sees stdout and stderr, so their lines go to the log of the system, with the tag "Vexxed".
void PreparePlatform();

// The graphics settings until the player chooses others
GraphicsSettings UsualGraphics();

// The name of a file from the picker of the system. Empty: it is that of the path. Android's picker gives no paths.
std::string NameOfChosenFile(const std::string& path);

// Whether one swipe is enough for the back gesture of Android. While playing it takes two, as the thumbs are near the sides.
// Call every frame. Computers have no such gesture.
void SetBackAtOnce(bool isAtOnce);

// Calls `leave` when the app goes to the background, where the system may end it. SDL then stops the program before it sees any
// event, so this cannot wait for the next frame. Computers never do this.
class BackgroundWatch {
public:
  explicit BackgroundWatch(std::function<void()> leave);
  ~BackgroundWatch();
  BackgroundWatch(const BackgroundWatch&) = delete;
  BackgroundWatch& operator=(const BackgroundWatch&) = delete;

private:
  std::function<void()> m_leave;
};

} // namespace vexxed
