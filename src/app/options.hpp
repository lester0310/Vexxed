#pragma once

#include "files/game_disc.hpp"
#include "files/game_files.hpp"
#include "files/level.hpp"
#include "game/level_links.hpp"
#include "menu/settings.hpp"
#include "movies/movies.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {

constexpr char kSplashScreen[] = "data/textures/frontend/splashscreen.tgax";
constexpr char kPauseMenuPath[] = "data/levels/frontend/pause_screen/pause_screen.atr";
// After 10 seconds it clears what was reached, and goes to the start of the program.
constexpr char kGameOver[] = "data/levels/huds/gameover/gameover.atr";
constexpr char kFirstMenu[] = "data/levels/frontend/legalscreen/legalscreen.atr";

struct Options {
  std::string disc;
  std::string texture;    // empty: the splash screen
  std::string text;       // a text file to show instead of a picture
  std::string model;      // a model to show instead of a picture
  std::string animation;  // moves the model
  std::string expression; // moves its face
  std::string level;      // a level to show instead of a picture
  std::string effect;     // a particle effect to show instead of a picture
  std::string movie;      // a movie to play instead of a picture
  std::optional<Language> language; // of the menus and of its speech, instead of the one that the player has chosen
  bool collision = false; // show the solid surfaces
  bool noBars = false;    // for a video
  bool play = false;      // move Vexx through the level
  bool isBackground = false; // of the main menu: Vexx is there, but nobody moves him
  bool benchmark = false; // measure a fixed run through the level
  bool times = false;     // show what each part of a frame costs
  bool inside = false;    // look at the level from where Vexx stands
  float time = 0;         // where the animation starts, in seconds
  float turn = 0;         // degrees that the model is turned at the start
  float turnSpeed = 30;   // degrees per second
  float daySeconds = 0; // how long a day takes; 0: as long as in the game
  std::optional<float> hour; // of the day, from 0 to 24, instead of that of the level
  long line = 1;          // number of its first text to show
  std::string screenshot; // empty: none
  long frames = 0;        // 0: until the window is closed
  std::string sound;      // a sound to play, by name or number
  bool silent = false;
  bool headless = false; // open no window and play no sound, for tests while the computer is in use
  std::optional<std::array<std::uint32_t, 2>> window; // its size, instead of the one that the player has chosen
  int height = 0;         // of the picture in pixels, also more than the window has; 0: what the player has chosen
  std::string record;     // where to write a clip; empty: none
  std::string path;       // a file with a flight of the camera
  std::string input;      // a file with the input, instead of the player
  std::optional<Level::Start> from; // where Vexx starts, instead of the start of the level
  std::string entrance;   // the name of the object where he starts; empty: the start of the level
  std::string trail;      // where to write the way of Vexx, see walked_way.hpp; empty: nowhere
  std::string trace;      // where to write the state of Vexx in each frame, see state_trace.hpp; empty: nowhere
  std::string traceObjects, watch; // a file for the places of the objects with these names (commas between them), see state_trace.hpp
  std::string steer;      // the angles that steer Vexx instead of the camera, see state_trace.hpp; empty: none
  std::string saves;      // the folder of the saved games; empty: the usual one
  std::vector<std::string> mods; // extra mod overlay folders passed via --mod
  bool changeDisc = false;  // setup replaces the installed game
  bool isInstalled = false; // the game is the one that setup installed, not named on the command line
  bool noMods = false;    // disables loading mods for this run
  bool god = false;       // starts with God mode cheat on
  bool fly = false;       // starts with Fly mode cheat unlocked
  std::vector<std::pair<LevelLinks::SavedValues::key_type, int>> values; // of the running game, at the start
  std::string newVersion; // the main menu says that this version is there, and nobody asks GitHub; for pictures
  std::string menu;       // a menu to open; "-": none; "none": they can be opened, but none is. Without this and the options above, the game starts from its beginning

  bool HasSound() const { return !silent && !headless && !benchmark && screenshot.empty(); }
  // A level that is only looked at is quiet, but a clip of it has its music.
  bool HasMusic() const { return (play && !isBackground) || (!record.empty() && !level.empty()); }
};

bool ReadOptions(int argc, char* argv[], Options& options);
// A frame of such a run lasts as long as one of a recording, whatever the computer does: the run can be repeated exactly. It writes a clip or a trace,
// or it has no window and counts its frames.
inline bool HasFixedStep(const Options& options) {
  return !options.record.empty() || !options.trace.empty() || (options.headless && options.frames != 0);
}
// Only one disc can be open at a time, and closing any of them closes it for all. So levels, menus and movies share it.
std::shared_ptr<GameDisc> OpenDisc(const std::string& path, std::string& error);
// Where the game keeps the mods. Empty: it does not use them now
std::filesystem::path ModsFolder(const Options& options);
// The files of the mods from now on. The game asks for this each time that a level begins.
void AttachMods(const Options& options, GameFiles& files, bool log);

} // namespace vexxed
