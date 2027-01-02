// What the program has to do differently on some systems.
#pragma once

#include "menu/graphics_settings.hpp"

#include <filesystem>
#include <functional>
#include <string>

namespace vexxed {

#if defined(__ANDROID__)
constexpr bool kCanChooseFolders = false; // SDL cannot ask for one there
constexpr bool kHasWindow = false;        // the game always fills the screen
constexpr bool kSharesFiles = true;       // with the apps on the phone; folders of an app cannot be opened
#else
constexpr bool kCanChooseFolders = true;
constexpr bool kHasWindow = true;
constexpr bool kSharesFiles = false;
#endif

// Call first. On Android nobody sees stdout and stderr, so their lines go to the log of the system, with the tag "Vexxed".
void PreparePlatform();

// The graphics settings until the player chooses others
GraphicsSettings UsualGraphics();

// The name of a file from the picker of the system. Empty: it is that of the path. Android's picker gives no paths.
std::string NameOfChosenFile(const std::string& path);

// What is at this address, which begins with https. It waits for up to ten seconds, so call it from a thread of its own. Empty: nothing came
std::string ReadWebPage(const std::string& address);
// Shows the folder in the window of the system for files.
void OpenFolder(const std::filesystem::path& folder);
// Only where kSharesFiles is true: writes a text file into Downloads, and asks the player where to send it. False: it was not written
bool ShareText(const std::string& name, const std::string& text);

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
