// Vexxed: program entry. Opens a window through Aurora and shows a picture from the player's disc.
#include "animation/face.hpp"
#include "animation/pose.hpp"
#include "audio/mixer.hpp"
#include "audio/sound_output.hpp"
#include "audio/sound_player.hpp"
#include "collision/solid_model.hpp"
#include "collision/solid_world.hpp"
#include "creatures/creatures.hpp"
#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/compiled_text.hpp"
#include "files/film.hpp"
#include "files/font.hpp"
#include "files/game_disc.hpp"
#include "files/game_files.hpp"
#include "files/game_text.hpp"
#include "files/level.hpp"
#include "files/level_music.hpp"
#include "files/model.hpp"
#include "files/mods.hpp"
#include "files/saved_values.hpp"
#include "files/sound.hpp"
#include "files/texture.hpp"
#include "game/camera_shots.hpp"
#include "game/cheats.hpp"
#include "game/picture_effects.hpp"
#include "game/rumble.hpp"
#include "game/screen_shake.hpp"
#include "game/level_effects.hpp"
#include "game/hit_flash.hpp"
#include "game/generators.hpp"
#include "game/hub.hpp"
#include "game/level_time.hpp"
#include "game/lasting_blows.hpp"
#include "game/link_runner.hpp"
#include "game/portals.hpp"
#include "game/sky.hpp"
#include "game/spot_shadows.hpp"
#include "game/ring_game.hpp"
#include "game/tile_game.hpp"
#include "game/water_surface.hpp"
#include "input/camera_input.hpp"
#include "input/input_script.hpp"
#include "menu/countdowns.hpp"
#include "menu/control_settings.hpp"
#include "menu/settings.hpp"
#include "menu/hud.hpp"
#include "menu/loading_screen.hpp"
#include "menu/menu_screen.hpp"
#include "menu/menus.hpp"
#include "menu/stage.hpp"
#include "movies/movie_screen.hpp"
#include "movies/movies.hpp"
#include "player/claw_fire.hpp"
#include "player/find_water.hpp"
#include "player/play.hpp"
#include "player/vexx_body.hpp"
#include "player/poles.hpp"
#include "player/vexx_animator.hpp"
#include "player/vexx_posture.hpp"
#include "player/ground_blast.hpp"
#include "player/vexx_sounds.hpp"
#include "player/vexx_modes.hpp"
#include "player/vexx_settings.hpp"
#include "video/camera.hpp"
#include "video/camera_path.hpp"
#include "video/character.hpp"
#include "video/flying_camera.hpp"
#include "video/creature_things.hpp"
#include "video/fog.hpp"
#include "video/frame_times.hpp"
#include "video/level_reactions.hpp"
#include "video/hit_looks.hpp"
#include "video/lights.hpp"
#include "video/material.hpp"
#include "video/model.hpp"
#include "video/particle_effects.hpp"
#include "video/picture.hpp"
#include "video/picture_effects.hpp"
#include "video/screenshot.hpp"
#include "video/shadow.hpp"
#include "video/live_picture.hpp"
#include "video/rift.hpp"
#include "video/text.hpp"

#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/gfx.h>
#include <aurora/imgui.h>
#include <aurora/main.h>
#include <dolphin/gx.h>
#include <dolphin/vi.h>
#include <dolphin/gx/GXAurora.h>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_locale.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <filesystem>
#include <fstream>
#include <future>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace {

using vexxed::FrameTimes;

void LogMessage(AuroraLogLevel level, const char* module, const char* message, unsigned int length) {
  static constexpr const char* kNames[] = {"debug", "info", "warning", "error", "fatal"};
  std::FILE* out = level >= LOG_ERROR ? stderr : stdout;
  std::fprintf(out, "[%s] %s: %.*s\n", kNames[level], module, static_cast<int>(length), message);
  if (level == LOG_FATAL) {
    std::fflush(out);
    std::abort();
  }
}

// Handles the waiting events. Returns false when the program should close.
bool HandleEvents(bool& paused, vexxed::CameraInput& input) {
  for (const AuroraEvent* event = aurora_update(); event != nullptr && event->type != AURORA_NONE; ++event) {
    switch (event->type) {
    case AURORA_EXIT:
      return false;
    case AURORA_PAUSED:
      paused = true;
      break;
    case AURORA_UNPAUSED:
      paused = false;
      break;
    case AURORA_SDL_EVENT:
      input.Handle(event->sdl);
      break;
    default:
      break;
    }
  }
  return true;
}

constexpr char kSplashScreen[] = "data/textures/frontend/splashscreen.tgax";
constexpr int kTick = 5703; // the sound of a countdown: DefaultTimerSound in ResourceNames.cpp
constexpr char kSaveMenu[] = "data/levels/frontend/memorycard/ingamesave/ingamesave.atr";
// What the player has chosen. Pictures, clips and tests have the usual settings, unless --saves has others.
vexxed::GraphicsSettings g_graphics;
vexxed::ControlSettings g_controls;
vexxed::Cheats g_cheats;
std::map<std::string, std::vector<vexxed::LevelLinks::LeftBehind>> g_leftBehind; // for each level, as long as a game is played

constexpr char kPauseMenu[] = "data/levels/frontend/pause_screen/pause_screen.atr";
// After 10 seconds it clears what was reached, and goes to the start of the program.
constexpr char kGameOver[] = "data/levels/huds/gameover/gameover.atr";
constexpr char kFirstMenu[] = "data/levels/frontend/legalscreen/legalscreen.atr";
constexpr char kFont[] = "data/fonts/jinx24font.fnt"; // the default font: the first one in the game's fontindex.txt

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
  std::optional<vexxed::Language> language; // of the menus and of its speech, instead of the one that the player has chosen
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
  std::optional<std::array<std::uint32_t, 2>> window; // its size, instead of the one that the player has chosen
  int height = 0;         // of the picture in pixels, also more than the window has; 0: what the player has chosen
  std::string record;     // where to write a clip; empty: none
  std::string path;       // a file with a flight of the camera
  std::string input;      // a file with the input, instead of the player
  std::optional<vexxed::Level::Start> from; // where Vexx starts, instead of the start of the level
  std::string entrance;   // the name of the object where he starts; empty: the start of the level
  std::string saves;      // the folder of the saved games; empty: the usual one
  std::vector<std::string> mods; // extra mod overlay folders passed via --mod
  bool noMods = false;    // disables loading mods for this run
  bool god = false;       // starts with God mode cheat on
  bool fly = false;       // starts with Fly mode cheat unlocked
  std::vector<std::pair<vexxed::LevelLinks::SavedValues::key_type, int>> values; // of the running game, at the start
  std::string menu;       // a menu to open; "-": none; "none": they can be opened, but none is. Without this and the options above, the game starts from its beginning

  bool HasSound() const { return !silent && !benchmark && screenshot.empty(); }
  // A level that is only looked at is quiet, but a clip of it has its music.
  bool HasMusic() const { return (play && !isBackground) || (!record.empty() && !level.empty()); }
};

// The folder in which an installer puts the game's files, in UTF-8. Empty if they are not there. See docs/notes/game-folder.md.
std::string InstalledGame() {
  char* folder = SDL_GetPrefPath("Vexxed", "Vexxed"); // ends with a slash
  const std::string place = folder ? std::string(folder) + "game" : std::string();
  SDL_free(folder);
  std::error_code problem;
  const std::filesystem::path path(std::u8string(place.begin(), place.end()));
  return !place.empty() && std::filesystem::is_regular_file(path / vexxed::GameDisc::kArchive, problem) ? place : std::string();
}

bool ReadOptions(int argc, char* argv[], Options& options) {
  for (int i = 1; i < argc; ++i) {
    const std::string name = argv[i];
    const char* value = i + 1 < argc ? argv[i + 1] : nullptr;
    if (name.rfind("--", 0) != 0) {
      options.disc = name;
      continue;
    }
    if (name == "--times" || name == "--silent" || name == "--no-bars") {
      (name == "--times" ? options.times : name == "--silent" ? options.silent : options.noBars) = true;
      continue;
    }
    if (name == "--no-mods" || name == "--god" || name == "--fly") {
      (name == "--no-mods" ? options.noMods : name == "--god" ? options.god : options.fly) = true;
      continue;
    }
    if (name == "--inside" || name == "--collision" || name == "--play" || name == "--benchmark") { // the ones without a value
      (name == "--inside" ? options.inside : name == "--collision" ? options.collision : options.play) = true;
      options.benchmark = options.benchmark || name == "--benchmark"; // Vexx runs, so this also plays
      continue;
    }
    if (value == nullptr)
      return false;
    if (name == "--frames")
      options.frames = std::strtol(value, nullptr, 10);
    else if (name == "--texture")
      options.texture = value;
    else if (name == "--text")
      options.text = value;
    else if (name == "--model")
      options.model = value;
    else if (name == "--level")
      options.level = value;
    else if (name == "--effect")
      options.effect = value;
    else if (name == "--movie")
      options.movie = value;
    else if (name == "--language") {
      const auto language = vexxed::FindLanguage(value);
      if (!language)
        return false;
      options.language = *language;
    } else if (name == "--animation")
      options.animation = value;
    else if (name == "--expression")
      options.expression = value;
    else if (name == "--time")
      options.time = std::strtof(value, nullptr);
    else if (name == "--day")
      options.daySeconds = std::strtof(value, nullptr);
    else if (name == "--hour") {
      options.hour = std::strtof(value, nullptr);
      options.values.push_back({{"data\\history\\game.hst", 67}, static_cast<int>(*options.hour / 24 * 1000)}); // Vexx turns the clock to it
    } else if (name == "--turn")
      options.turn = std::strtof(value, nullptr);
    else if (name == "--turn-speed")
      options.turnSpeed = std::strtof(value, nullptr);
    else if (name == "--line")
      options.line = std::strtol(value, nullptr, 10);
    else if (name == "--screenshot")
      options.screenshot = value;
    else if (name == "--window") {
      auto& [width, height] = options.window.emplace();
      if (std::sscanf(value, "%u,%u", &width, &height) != 2 || width == 0 || height == 0)
        return false;
    } else if (name == "--record")
      options.record = value;
    else if (name == "--height") {
      if ((options.height = std::atoi(value)) < 1)
        return false;
    } else if (name == "--path")
      options.path = value;
    else if (name == "--input")
      options.input = value;
    else if (name == "--from") {
      auto& [position, degrees] = options.from.emplace();
      if (std::sscanf(value, "%f,%f,%f,%f", &position[0], &position[1], &position[2], &degrees) != 4)
        return false;
    } else if (name == "--entrance")
      options.entrance = value;
    else if (name == "--saves")
      options.saves = value;
    else if (name == "--mod")
      options.mods.emplace_back(value);
    else if (name == "--value") {
      const std::string text = value;
      const std::size_t last = text.rfind(','), first = last == std::string::npos || last == 0 ? std::string::npos : text.rfind(',', last - 1);
      if (first == std::string::npos)
        return false;
      options.values.push_back({{"data\\history\\" + text.substr(0, first) + ".hst", std::atoi(text.c_str() + first + 1)}, std::atoi(text.c_str() + last + 1)});
    } else if (name == "--menu")
      options.menu = value;
    else if (name == "--sound")
      options.sound = value;
    else
      return false;
    ++i;
  }
  if (options.disc.empty())
    options.disc = InstalledGame();
  if (options.play && options.level.empty())
    return false;
  if (options.menu.empty() && !options.disc.empty() && options.texture.empty() && options.text.empty() && options.model.empty() &&
      options.effect.empty() && options.movie.empty() && options.level.empty() && options.sound.empty())
    options.menu = kFirstMenu;
  if (options.menu == "-")
    options.menu.clear();
  return !options.disc.empty() || (options.texture.empty() && options.text.empty() && options.model.empty() && options.effect.empty() && options.movie.empty() &&
                                    options.level.empty() && options.sound.empty());
}

// What the window shows.
// Only one disc can be open at a time, and closing any of them closes it for all. So levels, menus and movies share it.
std::shared_ptr<vexxed::GameDisc> OpenDisc(const std::string& path, std::string& error) {
  static std::weak_ptr<vexxed::GameDisc> open;
  std::shared_ptr<vexxed::GameDisc> disc = open.lock();
  if (!disc) {
    disc = vexxed::GameDisc::Open(path, error);
    open = disc;
  }
  return disc;
}

float AnyNumber(float low, float high) { return low + (high - low) * static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX); }

struct Scene {
  std::map<std::string, vexxed::Performance> performances; // by file
  std::optional<vexxed::Texture> picture;
  std::optional<vexxed::Font> font;
  std::optional<vexxed::Texture> fontTexture;
  std::string text;
  std::optional<vexxed::Model> model;
  std::optional<vexxed::Character> character;
  std::vector<vexxed::Character::Vertex> characterVertices; // as they are at this moment
  std::optional<vexxed::Animation> animation;
  struct Expressions { // of a character that has some
    vexxed::Face face;
    vexxed::FaceClip clip; // of its animation
    float before = 0;      // time of the last frame, in the animation
    float seconds = 0;     // the same, since the start
  };
  std::optional<Expressions> expressions;
  std::vector<vexxed::Film> modelTextures;
  std::vector<vexxed::PlacedModel> level; // the ground first
  vexxed::SolidWorld solids;
  std::vector<vexxed::PlacedModel> solidModels; // the same, to look at; made when it is needed
  bool showsSolids = false;
  bool wallsStopCamera = false;
  struct Movement {
    std::optional<vexxed::Animation> animation;
    float speed;
    bool repeats;
    std::vector<vexxed::Matrix> bones; // as they are at this moment; empty without an animation
    std::optional<Expressions> expressions;
    std::string file = {}; // of the animation
    float started = 0;     // when it began, in seconds since the start of the level
    float before = 0;      // its time in the last frame
    std::uint32_t carried = 4; // see TakePose
  };
  std::vector<vexxed::PlacedCharacter> levelCharacters;
  std::vector<Movement> movements; // one for each of them
  float seconds = 0;               // since the start of the level, for them
  std::map<std::string, vexxed::Animation> otherAnimations; // of characters that a link can let do something else
  std::optional<vexxed::Level::Start> start;
  std::array<float, 3> levelLow{}, levelHigh{}; // corners of the box that the camera shows
  std::optional<vexxed::FlyingCamera> flying;   // once the player has moved the camera
  struct Vexx {
    vexxed::VexxSettings settings;
    vexxed::VexxAnimator::Animations animations;
    vexxed::VexxAnimator animator;
    vexxed::VexxPosture posture;
    std::optional<vexxed::Face> face;
    std::array<vexxed::FaceClip, vexxed::kClips> faceClips;
    std::size_t number; // in `levelCharacters`
    vexxed::Play play;
    bool isSwallowed = false; // by Rex, so that nobody sees him while he dies
    // How links can let him look, by file: only the usual one has a face that moves.
    struct Look {
      vexxed::Character character;
      std::vector<vexxed::Film> textures;
    };
    std::map<std::string, Look> looks{};
    std::string look{}; // the file of the one that he has now
    std::size_t wings = vexxed::LevelLinks::kNone; // the object
    vexxed::ClawFire fire{};
    std::array<std::size_t, 2> burning{vexxed::LevelLinks::kNone, vexxed::LevelLinks::kNone}; // the objects on his claws
  };
  std::optional<Vexx> vexx; // when the player moves him
  // The effects of what he does, such as the light behind his claws, or dust when he lands
  struct VexxEffects {
    struct Playing {
      vexxed::EffectStart start;
      vexxed::ParticleWorld::Handle handle;
    };
    std::size_t object;        // he, in `links`
    vexxed::LinkRunner runner; // of his links
    std::map<std::string, std::size_t> numbers; // of the files in `effects`
    std::vector<Playing> playing; // those that follow him
    vexxed::Clip clip = vexxed::Clip::Count;
    float charging = 0; // seconds
    int stabs = 0;      // see Vexx::Stabs
    int attack = 0;     // the number of his last one: each attack hits everybody once
    std::optional<vexxed::Blow> blow{}; // the last one of it that goes with his hand
    vexxed::LastingBlows lasting{};
    std::vector<vexxed::Matrix> bones{}; // as they are at this moment
    vexxed::GroundBlast blast{};
  };
  std::optional<VexxEffects> vexxEffects;
  std::unique_ptr<vexxed::Hud> hud; // his health and what he has; null: it is not shown
  // The creatures that move and attack, while the player moves Vexx
  struct Creatures {
    struct Show {
      std::size_t object = 0, character = 0; // in `links` and in `levelCharacters`
      const vexxed::CreatureSettings::Clip* clip = nullptr;
      vexxed::Transition transition; // to this clip
      float before = 0; // its time in the last frame
      std::vector<vexxed::Animation::Key> pose, old; // `old`: how it was when the animation changed
      float blended = 0;
      vexxed::Vector position{}; // where it was put last
      std::optional<float> deadFor{}; // seconds, if it will come back
      int returned = 0;               // so often it did
      float neck = 0;                 // see BendNeck
      float headAside = 0;            // see TurnHead; there `neck` is how far down
      std::size_t ball = vexxed::LinkedLevel::kNone; // of the Mummy, in `links`
    };
    vexxed::Creatures all; // always the same chances, so that a recording can be repeated
    std::vector<Show> shows; // one for each in `all`
    std::unique_ptr<vexxed::CreatureThings> things; // what they hold and throw
    struct Later {
      vexxed::Character character;
      std::vector<vexxed::Film> textures;
    };
    std::map<const vexxed::LinkedLevel::Type*, Later> later; // how those look that they can become
    std::vector<std::pair<std::size_t, std::shared_ptr<const vexxed::LinkedLevel::Type>>> becoming; // objects that change into this type
  };
  std::optional<Creatures> creatures;
  struct Birth {
    std::size_t owner; // in `links`
    std::string file;
    vexxed::Vector place;
  };
  std::vector<Birth> births; // of small Goo Beasts
  std::optional<vexxed::Generators> generators;
  struct HitFlashes {
    vexxed::HitLooks looks;
    vexxed::VexxFlash vexx;
    std::vector<vexxed::CreatureFlash> creatures; // one for each in `Creatures::all`
  };
  HitFlashes hits;
  // Scenes that the links of the level play: they move the camera, show texts, and can take the controller away from the player.
  std::optional<vexxed::CameraShots> shots;
  std::unique_ptr<vexxed::Stage> stage; // null: without texts
  std::uint32_t heldButtons = 0;        // in the last frame
  std::uint32_t linkButtons = 0;        // the same for the links
  bool HidesVexx() const { // TODO: let him fade
    if (!vexxEffects || !reactions)
      return false;
    const auto& state = reactions->Links().Get(vexxEffects->object);
    return !state.isRendered || state.opacity < 0.5f;
  }
  std::unique_ptr<vexxed::MenuScreen> widgets; // texts and pictures of the level on the screen; null: there are none
  // A small game against shadows of Vexx, which look and move like him
  struct SmallGame {
    std::variant<vexxed::TileGame, vexxed::RingGame> kind;
    std::vector<vexxed::VexxAnimator> animators{}; // one for each shadow
    std::vector<vexxed::VexxPosture> postures{};   // the same
    std::size_t first = 0;                         // of them in `levelCharacters`
    std::vector<vexxed::Hud::Label> points{};      // to show in this frame
    vexxed::MiniGame& Rules() { return std::visit([](vexxed::MiniGame& game) -> vexxed::MiniGame& { return game; }, kind); }
    const vexxed::MiniGame& Rules() const { return std::visit([](const vexxed::MiniGame& game) -> const vexxed::MiniGame& { return game; }, kind); }
  };
  std::optional<SmallGame> smallGame;
  float vexxFreeIn = 0;    // seconds until the player moves him again after the last fall of the Sumo; 0: not waiting
  struct Run { // a scene lets him run to this place
    vexxed::Vector goal{};
    std::optional<vexxed::Vector> looksAt{}; // when he is there, he stands and looks to it
    float stood = 0;                         // seconds
    float sinceCheck = 0, wayLeft = -1;      // whether something stops him
    float jumpsFor = 0;
    float timeLeft = 0; // seconds, if it is not 0
    bool canJump = true;
  };
  std::optional<Run> vexxRuns;
  bool PlayerMovesVexx() const { return (!reactions || reactions->Links().VexxListens()) && !(stage && stage->HasController()) && !(smallGame && smallGame->Rules().HoldsVexx()); }
  bool isFlying = false;    // the player moves the camera instead
  std::unique_ptr<vexxed::ParticleEffects> effects; // null: there are none
  struct Effect { // the one that is shown alone
    std::size_t number;
    vexxed::ParticleWorld::Handle handle;
    vexxed::Vector low, high; // the box that the camera shows
  };
  std::optional<Effect> effect;
  std::optional<vexxed::LinkedLevel> links;
  std::unique_ptr<vexxed::LevelReactions> reactions; // null: the level has no links
  struct Sky {
    std::vector<vexxed::Level::Backdrop> backdrops;
    std::vector<vexxed::PlacedModel> models; // one for each of them
    vexxed::DayClock clock;
    float daySeconds = 0; // see Options
    float seconds = 0; // since the start of the level
  };
  struct Door { // to another level; without a name, this one begins again
    std::string level, entrance;
    bool isDeath = false;
  };
  std::optional<Door> door; // Vexx has gone through it
  enum class Saving { No, Wanted, Now };
  Saving saving = Saving::No; // the game, after he has taken a heart
  bool isGameOver = false;    // he has lost his last life
  bool hadBars = false;       // the dark bars of a scene
  float listensIn = 0;        // seconds until Vexx has the controller again after them; 0: not waiting
  bool knowsDeath = false;    // the links of Vexx have heard of his death
  bool hasGameOver = false;   // there are menus that can show that
  vexxed::ScreenFlashes flashes;
  vexxed::ScreenShakes shakes;
  vexxed::Rumble rumble; // of the controller
  int collectedPower = 0; // the points of the combo that are in the power of his claws already
  vexxed::LevelTime time;
  vexxed::Countdowns countdowns;
  bool hasSilentClock = false;
  vexxed::ScreenTexts texts;
  // Of Vexx, that links show, by their names in small letters. Their times are those of one picture.
  std::map<std::string, vexxed::FaceClip::Cue> expressionsOfLinks;
  vexxed::PictureEffects pictureEffects;
  Sky sky;
  struct Spots { // below characters and objects
    vexxed::SpotShadows all;
    std::size_t model; // in `level`
  };
  std::optional<Spots> spots;
  struct Water {
    std::size_t model; // in `level`
    vexxed::WaterSurface surface;
  };
  std::vector<Water> waters;
  FrameTimes times;
  bool showsTimes = false;
  struct Sounds {
    std::shared_ptr<vexxed::GameDisc> disc; // sounds are read when they are needed
    vexxed::SoundFiles files;
    vexxed::Mixer mixer{vexxed::SoundOutput::kRate};
    vexxed::SoundPlayer player;
    std::optional<int> first; // to play at the start
    vexxed::VexxSounds vexx;
    vexxed::LevelSounds level{player};

    Sounds(std::shared_ptr<vexxed::GameDisc> opened, vexxed::SoundFiles found)
        : disc(std::move(opened)), files(std::move(found)),
          player(mixer, {[this](int number) { return files.ReadInfo(number, error); }, [this](int number) { return files.ReadSound(number, error); }},
                 std::random_device{}()) {}
    std::string error; // of the last sound that could not be read
  };
  struct Movie {
    std::shared_ptr<vexxed::GameDisc> disc; // it is read while it plays
    vexxed::Mixer mixer{vexxed::SoundOutput::kRate};
    std::unique_ptr<vexxed::MoviePlayer> player;
  };
  std::unique_ptr<Movie> movie;           // null: something else is shown
  std::optional<vexxed::CameraPath> path; // of the camera, for a video
  std::unique_ptr<Sounds> sounds; // null: the program is silent
  const vexxed::LevelLinks::SavedValues* firstValues = nullptr; // of a new game; null: all 0
  const vexxed::LevelLinks::SavedValues* passingValues = nullptr; // what his death sets back
  int language = 2; // see LevelLinks::Language
  vexxed::LevelLinks::Output* menus = nullptr; // for a level that is a part of the menus
  vexxed::LevelLinks::Output* menusOnTop = nullptr; // for one in which Vexx plays: its links can open menus
  vexxed::Hub hub;
  std::optional<vexxed::Portals> portals;
  std::optional<std::size_t> cameraFocus, steeringObject; // see HandleCamera
  bool hasFightCamera = true; // see PrepareCamera
  struct Painting { // shows another place of this level
    std::size_t object, character; // `character`: in `levelCharacters`; they are cloths that move
    float wide, high;          // degrees
  };
  std::vector<Painting> paintings;
  // The level behind the rift that is open. It stands still until Vexx is there.
  struct Behind {
    vexxed::Portals::Way way;
    std::unique_ptr<Options> options; // with this level
    std::string error;
    std::future<std::unique_ptr<Scene>> loading; // valid until it is there
    std::unique_ptr<Scene> scene;                // null: it could not be opened
    std::size_t object = 0;                      // the rift here; several can lead to the same place
    std::optional<vexxed::Matrix> through;       // from this level to it
    std::optional<vexxed::RiftSurface> surface;  // of the other side
    vexxed::Vector place{}; // of the rift, in the other level
    vexxed::RiftCut cut;
    vexxed::RiftCut cutHere;                     // of this level, without what is behind the rift
    bool isNew = true;                           // it was not drawn yet
  };
  // The level from which Vexx has come, as long as the camera is still in it: the picture is one of that level, with this one in the rift.
  struct Left {
    Scene* scene;
    vexxed::Portals::Opening opening; // in it
    vexxed::Matrix through;           // from it to this level
    vexxed::RiftCut cut;              // of its models
  };
  std::optional<vexxed::Portals::Opening> opening;
  std::unique_ptr<Behind> behind;
  std::optional<vexxed::RiftSurface> cameFrom; // until the camera is through too
  vexxed::RiftCut cut;                          // for this time
  std::optional<Left> left;                     // for this time

  vexxed::Mixer* FindMixer() { return sounds ? &sounds->mixer : movie ? &movie->mixer : nullptr; }
};

std::optional<vexxed::Texture> LoadTexture(vexxed::GameFiles& files, const std::string& name, std::string& error) {
  const auto data = files.Read(name, error);
  return data ? vexxed::Texture::Parse(*data, error) : std::nullopt;
}

// Several models of a level use the same texture.
using TextureCache = std::map<std::string, vexxed::Film>;

std::optional<vexxed::Film> LoadFilm(vexxed::GameFiles& files, const std::string& name, std::string& error) {
  vexxed::Film film;
  if (!name.ends_with(".atlx")) {
    auto texture = LoadTexture(files, name, error);
    if (!texture)
      return std::nullopt;
    film.pictures.push_back(std::move(*texture));
    return film;
  }
  const auto data = files.Read(name, error);
  const auto list = data ? vexxed::FilmList::Parse(*data, error) : std::nullopt;
  if (!list)
    return std::nullopt;
  film.picturesPerSecond = list->picturesPerSecond;
  for (const std::string& picture : list->names) {
    auto texture = LoadTexture(files, picture, error);
    if (!texture)
      return std::nullopt;
    film.pictures.push_back(std::move(*texture));
  }
  return film;
}

std::vector<vexxed::Film> LoadTextures(vexxed::GameFiles& files, const std::vector<std::string>& names, TextureCache& cache) {
  std::vector<vexxed::Film> textures;
  for (const std::string& name : names) {
    auto found = cache.find(name);
    if (found == cache.end()) {
      std::string error;
      auto texture = LoadFilm(files, name, error);
      if (!texture) {
        std::fprintf(stderr, "WARNING: %s is drawn white: %s\n", name.c_str(), error.c_str());
        texture = vexxed::Film{{vexxed::WhiteTexture()}, 0};
      }
      found = cache.emplace(name, std::move(*texture)).first;
    }
    textures.push_back(found->second);
  }
  return textures;
}

bool LoadText(vexxed::GameFiles& files, const Options& options, Scene& scene, std::string& error) {
  const auto fontData = files.Read(kFont, error);
  if (!fontData || !(scene.font = vexxed::Font::Parse(*fontData, error)))
    return false;
  if (!(scene.fontTexture = LoadTexture(files, scene.font->textureName, error)))
    return false;
  const auto data = files.Read(options.text, error);
  const auto texts = data ? vexxed::ParseTexts(*data, error) : std::nullopt;
  if (!texts)
    return false;
  for (const auto& [number, text] : *texts) {
    if (number >= options.line)
      scene.text += std::to_string(number) + "  " + text + "\n";
  }
  return true;
}

// `model`: its file. Returns nothing if it has no targets for expressions.
std::optional<vexxed::Face> LoadFace(const std::string& name, const std::vector<std::uint8_t>& model) {
  if (!vexxed::ExpressionTargets::HasTargets(model))
    return std::nullopt;
  std::string error;
  auto targets = vexxed::ExpressionTargets::Parse(model, error);
  if (!targets) {
    std::fprintf(stderr, "WARNING: the face of %s does not move: %s\n", name.c_str(), error.c_str());
    return std::nullopt;
  }
  return vexxed::Face(std::move(*targets));
}

vexxed::FaceClip LoadFaceClip(vexxed::GameFiles& files, const vexxed::Face& face, const vexxed::ExpressionNames& names) {
  return vexxed::FaceClip::Load(
      names, face.Targets(), [&](const std::string& name, std::string& error) { return files.Read(name, error); },
      [](const std::string& message) { std::fprintf(stderr, "WARNING: an expression is missing: %s\n", message.c_str()); });
}

void LoadBlink(vexxed::GameFiles& files, vexxed::Face& face, const std::optional<vexxed::BlinkNames>& blink) {
  if (!blink)
    return;
  const auto clip = LoadFaceClip(files, face, {{}, {blink->cue}});
  if (!clip.cues.empty())
    face.SetBlink(clip.cues[0], *blink);
}

// `time`: in the animation, `seconds`: since the start
const vexxed::Face* MoveFace(std::optional<Scene::Expressions>& expressions, const vexxed::Animation& animation, float time, float seconds) {
  if (!expressions)
    return nullptr;
  auto& [face, clip, before, lastSeconds] = *expressions;
  face.Update(clip, before, time, animation.Length(), seconds - lastSeconds);
  before = time;
  lastSeconds = seconds;
  return &face;
}

bool LoadModel(vexxed::GameFiles& files, const Options& options, Scene& scene, std::string& error) {
  const auto data = files.Read(options.model, error);
  if (!data)
    return false;
  if (vexxed::Model::HasSkeleton(*data))
    scene.character = vexxed::Character::Parse(*data, error);
  else
    scene.model = vexxed::Model::Parse(*data, error);
  if (!scene.model && !scene.character)
    return false;
  if (scene.character)
    scene.characterVertices = scene.character->vertices;
  if (!options.animation.empty()) {
    const auto animationData = files.Read(options.animation, error);
    if (!animationData || !(scene.animation = vexxed::Animation::Parse(*animationData, error)))
      return false;
    if (!scene.character || scene.character->bones.size() != scene.animation->bones) {
      error = "This animation belongs to another model: the number of bones is different.";
      return false;
    }
    if (!options.expression.empty()) {
      if (auto face = LoadFace(options.model, *data)) {
        auto clip = LoadFaceClip(files, *face, {options.expression, {}});
        scene.expressions = Scene::Expressions{std::move(*face), std::move(clip)};
      }
    }
    // The camera shows this box.
    vexxed::FindBox(*scene.character, *scene.animation, scene.character->low, scene.character->high);
  }
  TextureCache cache;
  scene.modelTextures = LoadTextures(files, scene.model ? scene.model->textureNames : scene.character->textureNames, cache);
  return true;
}

vexxed::ParticleEffects::Files EffectFiles(vexxed::GameFiles& files, TextureCache& cache) {
  return {[&files](const std::string& name, std::string& error) { return files.Read(name, error); },
          [&files](const std::string& name, std::string& error) { return LoadTexture(files, name, error); },
          [&files, &cache](const std::string& name, std::string& error) -> std::optional<vexxed::PlacedModel> {
            const auto data = files.Read(name, error);
            auto model = data ? vexxed::Model::Parse(*data, error) : std::nullopt;
            if (!model)
              return std::nullopt;
            auto textures = LoadTextures(files, model->textureNames, cache);
            return vexxed::PlacedModel{std::move(*model), std::move(textures), {}};
          }};
}

bool LoadEffect(vexxed::GameFiles& files, const Options& options, Scene& scene, std::string& error) {
  TextureCache cache;
  scene.effects = std::make_unique<vexxed::ParticleEffects>();
  const std::size_t number = scene.effects->Load(options.effect, EffectFiles(files, cache), error);
  if (number == vexxed::ParticleLibrary::kNone)
    return false;
  const auto box = scene.effects->FindBox(number);
  if (!box) {
    error = "This effect shows nothing by itself.";
    return false;
  }
  scene.effect = {number, 0, box->first, box->second};
  return true;
}

void AddCharacter(vexxed::GameFiles& files, const vexxed::Level::Object& object, const std::vector<std::uint8_t>& model, vexxed::Character character,
                  std::vector<vexxed::Matrix> places, TextureCache& cache, Scene& scene) {
  Scene::Movement movement{std::nullopt, object.animationSpeed, object.repeats, {}, std::nullopt, object.animation, 0, 0, object.carried};
  if (!object.animation.empty()) {
    std::string error;
    const auto data = files.Read(object.animation, error);
    movement.animation = data ? vexxed::Animation::Parse(*data, error) : std::nullopt;
    if (movement.animation && movement.animation->bones != character.bones.size()) {
      movement.animation.reset();
      error = "it belongs to another model";
    }
    if (movement.animation)
      vexxed::FindBox(character, *movement.animation, character.low, character.high);
    else
      std::fprintf(stderr, "WARNING: %s does not move, %s: %s\n", object.model.c_str(), object.animation.c_str(), error.c_str());
  }
  if (movement.animation && (!object.expressions.IsEmpty() || object.blink)) {
    if (auto face = LoadFace(object.model, model)) {
      LoadBlink(files, *face, object.blink);
      auto clip = LoadFaceClip(files, *face, object.expressions);
      movement.expressions = Scene::Expressions{std::move(*face), std::move(clip)};
    }
  }
  auto textures = LoadTextures(files, character.textureNames, cache);
  auto vertices = character.vertices;
  scene.levelCharacters.push_back({std::move(character), std::move(vertices), std::move(textures), std::move(places)});
  scene.movements.push_back(std::move(movement));
}

// Moves the characters of the level to where they are at this moment.
void MoveCharacters(Scene& scene, float seconds) {
  const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Animation);
  const float passed = seconds - std::exchange(scene.seconds, seconds);
  std::vector<bool> isCreature(scene.levelCharacters.size()); // PoseCreatures moves them
  if (scene.creatures)
    for (const auto& show : scene.creatures->shows)
      isCreature[show.character] = true;
  for (std::size_t i = 0; i < scene.levelCharacters.size(); ++i) {
    if (isCreature[i])
      continue;
    auto& [animation, speed, repeats, bones, expressions, file, started, before, carried] = scene.movements[i];
    if (!animation)
      continue;
    if (scene.reactions && scene.reactions->Rests(i))
      started += passed;
    else if (scene.reactions)
      started += passed * (1 - scene.reactions->AnimationSpeed(i));
    // At exactly its length, the animation would start again.
    const float since = (seconds - started) * speed;
    const float time = repeats ? vexxed::TimeIn(*animation, since) : std::min(since, animation->Length() * 0.9999f);
    auto& placed = scene.levelCharacters[i];
    bones = vexxed::PoseBones(placed.character, *animation, time, carried);
    if (scene.reactions)
      scene.reactions->PoseSolids(i, bones);
    vexxed::MoveVertices(placed.character, bones, placed.vertices, MoveFace(expressions, *animation, time, seconds));
    if (scene.reactions)
      scene.reactions->Animate(i, file, std::exchange(before, time), time);
  }
}

// Whether the conditions of a link hold in a new game, where all values of the saved game are 0.
bool StartsInNewGame(const std::vector<vexxed::LinkCondition>& conditions, vexxed::LinkCause::Rule rule) {
  using Rule = vexxed::LinkCause::Rule;
  std::size_t hold = 0;
  for (const auto& condition : conditions) {
    const auto& values = condition.parameters;
    const bool usesCounters = (values.Bits("f") & 3) != 0;
    if (condition.kind == vexxed::ConditionKind::History && !usesCounters &&
        vexxed::TestInteger(values.Integer("c"), 0, values.Integer("v1"), values.Integer("v2")))
      ++hold;
  }
  return conditions.empty() || (rule == Rule::All ? hold == conditions.size() : rule == Rule::Any ? hold > 0 : hold == 0);
}

struct PlacedSolid {
  std::size_t object, number; // in LinkedLevel and in SolidWorld
  bool isGhost;
};

// `isWanted`: whether something that is not solid at first is needed later
std::vector<PlacedSolid> LoadSolids(vexxed::GameFiles& files, const vexxed::Level& level, const std::function<bool(const vexxed::Level::Solid&)>& isWanted,
                                    vexxed::SolidWorld& solids) {
  std::vector<PlacedSolid> placed;
  std::map<std::pair<std::string, const void*>, std::optional<std::size_t>> meshes;
  std::size_t surfaces = 0;
  const auto place = [&](const vexxed::Level::Solid& solid, bool isLater) {
    const auto [found, isNew] = meshes.try_emplace({solid.model, solid.shapes.get()});
    if (isNew) {
      std::string error;
      const auto data = solid.hasSurface ? files.Read(solid.model, error) : std::nullopt;
      std::optional<vexxed::CollisionMesh> mesh;
      if (data && vexxed::CollisionMesh::HasCollision(*data))
        mesh = vexxed::CollisionMesh::Parse(*data, error);
      else if (!solid.shapes)
        return;
      if (solid.shapes) {
        if (!mesh)
          mesh.emplace();
        mesh->shapes = *solid.shapes;
      }
      if (mesh)
        found->second = solids.AddMesh(std::move(*mesh));
      else
        std::fprintf(stderr, "WARNING: %s is not solid: %s\n", solid.model.c_str(), error.c_str());
    }
    if (!found->second)
      return;
    // Some platforms have no friction at all in their settings. Vexx could not walk on them, so they count as normal
    // until this is compared with the original game.
    const auto number = solids.Place(*found->second, solid.place, solid.friction > 0 ? solid.friction : 1, solid.types);
    if (!number)
      return;
    solids.SetSolid(*number, !isLater);
    surfaces += solids.Meshes()[*found->second].faces.size();
    placed.push_back({solid.number, *number, solid.isGhost});
  };
  for (const auto& solid : level.solids)
    place(solid, false);
  for (const auto& solid : level.laterSolids)
    if (isWanted(solid))
      place(solid, true);
  std::printf("Solid: %zu objects with %zu triangles\n", solids.Objects().size(), surfaces);
  return placed;
}

// An animation of a creature strikes: CDamageEvent, and CJinxAttackEvent with ctype 1
void StrikeVexx(Scene& scene, std::size_t object, const vexxed::LinkEvent& event, const vexxed::Matrix& place);
void SpawnThing(Scene& scene, std::size_t object, const vexxed::LinkEvent& event, bool isThrown);
vexxed::Prey VexxAsPrey(const vexxed::Vexx& vexx);

vexxed::LevelLinks::Output::Stuns CountStuns(const Scene& scene, std::size_t object) {
  vexxed::LevelLinks::Output::Stuns stuns;
  for (std::size_t i = 0; scene.creatures && i < scene.creatures->shows.size(); ++i) {
    const vexxed::Creature& creature = scene.creatures->all.Get(i);
    stuns.creatures += creature.IsStunned() ? 1 : 0;
    if (scene.creatures->shows[i].object == object)
      stuns.ofThis = creature.StunCount();
  }
  return stuns;
}

std::size_t FindObject(const vexxed::LinkedLevel& level, std::string_view name) {
  const auto found = std::find_if(level.objects.begin(), level.objects.end(), [&](const auto& object) { return vexxed::SameName(object.name, name); });
  return found == level.objects.end() ? vexxed::LinkedLevel::kNone : static_cast<std::size_t>(found - level.objects.begin());
}

// An invisible object that the first Sumo carries along stops Vexx, but not while he is knocked out: CSumo1::EnterKnockoutMode.
void SetSumoBody(Scene& scene, bool isSolid) {
  if (const std::size_t body = FindObject(*scene.links, "sumo_collision"); body != vexxed::LinkedLevel::kNone)
    scene.reactions->SetSolid(body, isSolid);
}

void ChangeLook(Scene& scene, const std::string& model);

// CLinkEventToChangeCamera: what the camera follows and from where, and to which side the stick moves Vexx. The rest is in CameraShots.
void HandleCamera(Scene& scene, std::size_t object, const vexxed::LinkEvent& event) {
  constexpr std::uint32_t kFollow = 0x20, kStop = 0x40, kSteerBy = 0x400, kSteerAsUsual = 0x800;
  scene.shots->Handle(event);
  if (!scene.vexx || !scene.vexxEffects)
    return;
  const vexxed::LinkParameters& values = event.parameters;
  const std::uint32_t actions = values.Bits("do");
  constexpr std::uint32_t kKeep = 1, kRelease = 2, kDistances = 4, kHeights = 8, kStand = 0x4000, kMove = 0x8000, kBehind = 0x10000, kNotBehind = 0x20000;
  vexxed::FollowCamera& camera = scene.vexx->play.Camera();
  const auto number = [&](const char* name, double usual) { return static_cast<float>(values.Number(name, usual)); };
  if ((actions & kKeep) != 0)
    camera.Keep(object, scene.reactions->Links().Get(object).position, values.Number("tgta", 1) != 0);
  else if ((actions & kRelease) != 0)
    camera.Release(object);
  if (const vexxed::FollowCamera::Distances distances = {number("fr1", -1), number("fr2", -1), number("fr3", -1), number("fr4", -1)}; (actions & kDistances) != 0)
    camera.SetDistances(distances);
  if ((actions & kHeights) != 0)
    camera.SetHeights(number("fvl", -1), number("fvu", -1));
  if ((actions & (kStand | kMove)) != 0)
    camera.Stand((actions & kStand) != 0);
  if ((actions & kBehind) != 0)
    camera.StayBehind(vexxed::FollowCamera::Place{{number("fv3x", 0), number("fv3y", 0), number("fv3z", 1)}, number("fv3mb", 0.1), number("fv3mt", 90), number("fv3myo", 0)});
  else if ((actions & kNotBehind) != 0)
    camera.StayBehind(std::nullopt);
  if ((actions & (kFollow | kStop)) != 0) {
    const bool followsOther = (actions & kFollow) != 0 && object != scene.vexxEffects->object;
    scene.cameraFocus = followsOther ? std::optional(object) : std::nullopt;
    if ((actions & kFollow) != 0)
      scene.vexx->play.SetFocus(std::nullopt);
    else
      scene.vexx->play.StopFollowing();
  }
  if ((actions & kSteerBy) != 0)
    scene.steeringObject = object;
  else if ((actions & kSteerAsUsual) != 0)
    scene.steeringObject.reset();
}

// Settings that a link gives him, as in CActor::PublicSettingType
void SetVexx(Scene& scene, const vexxed::LinkParameters& parameters) {
  constexpr std::uint32_t kProtected = 8192;
  const bool on = (parameters.Bits("on") & kProtected) != 0;
  if (scene.vexx && (on || (parameters.Bits("off") & kProtected) != 0))
    scene.vexx->play.Protect(on);
  constexpr std::uint32_t kNeverUpdates = 16384;
  if (const bool stops = (parameters.Bits("on") & kNeverUpdates) != 0; scene.vexx && (stops || (parameters.Bits("off") & kNeverUpdates) != 0))
    scene.vexx->play.Freeze(stops);
}

// The event "MorphExpr". Levels use it only for Vexx.
void ShowExpression(Scene& scene, const vexxed::LinkParameters& values) {
  const auto found = scene.expressionsOfLinks.find(vexxed::CleanFileName(values.Text("n")));
  if (!scene.vexx || !scene.vexx->face || found == scene.expressionsOfLinks.end())
    return;
  const auto number = [&](const char* name) { return static_cast<float>(std::max(values.Number(name), 0.0)); };
  vexxed::FaceClip::Cue cue = found->second;
  cue.strength = number("m");
  cue.fadeIn *= number("a"), cue.hold *= number("s"), cue.fadeOut *= number("r");
  scene.vexx->face->Start(cue, 0);
}

// The event "jfeat": the camera for fights, and small movements while he stands
void ChangeFeatures(Scene& scene, std::uint32_t actions) {
  constexpr std::uint32_t kFight = 1, kNoFight = 2, kTwitch = 4, kNoTwitch = 8;
  if ((actions & (kFight | kNoFight)) != 0)
    scene.hasFightCamera = (actions & kFight) != 0;
  if (scene.vexx && (actions & (kTwitch | kNoTwitch)) != 0)
    scene.vexx->play.LetTwitch((actions & kTwitch) != 0);
}

// ManageBattleCam in PlayerObject.cpp: near enemies, the camera is a little farther away. Also tells it where the things are that links let it show.
void PrepareCamera(Scene& scene) {
  if (!scene.vexx || !scene.reactions)
    return;
  constexpr float kNear = 11.5f, kMargin = 1.5f; // in each direction
  constexpr std::uint32_t kEnemy = 32;
  vexxed::Play& play = scene.vexx->play;
  const auto& links = scene.reactions->Links();
  const vexxed::Vector place = play.Get().position;
  bool isFight = false;
  if (scene.hasFightCamera && scene.creatures && play.Get().health > 0) {
    const auto& [all, shows] = std::tie(scene.creatures->all, scene.creatures->shows);
    for (std::size_t i = 0; i < shows.size() && !isFight; ++i) {
      const auto& object = scene.links->objects[shows[i].object];
      const vexxed::Vector way = vexxed::vector_math::operator-(all.Get(i).position, place);
      isFight = (object.kinds.value_or(object.type ? object.type->kinds : 0) & kEnemy) != 0 && links.Get(shows[i].object).IsActive() && !all.Get(i).IsGone() &&
                std::fabs(way[0]) < kNear && std::fabs(way[1]) < kNear && std::fabs(way[2]) < kNear;
    }
  }
  play.Camera().SetMargin(isFight ? kMargin : 0);
  play.Camera().MoveKept([&](std::size_t object) { return links.Get(object).position; });
}

// The event names a file with "$\\" in front of the folder "data".
std::string PerformanceName(const vexxed::LinkParameters& parameters) {
  std::string name = vexxed::CleanFileName(parameters.Text("name"));
  if (const std::size_t root = name.find("data\\"); root != std::string::npos)
    name.erase(0, root);
  return name;
}

// The recordings that links can start. When they do, the files of the game are closed again.
void LoadPerformances(vexxed::GameFiles& files, Scene& scene) {
  for (const auto& object : scene.links->objects)
    for (const auto& link : object.links.All())
      for (const auto& event : link.events) {
        if (event.kind != vexxed::EventKind::PlayPerformance || event.parameters.Integer("a") != 0)
          continue;
        const std::string name = PerformanceName(event.parameters);
        std::string error;
        const auto file = files.Read(name, error);
        if (auto performance = file ? vexxed::Performance::Parse(*file, error) : std::nullopt)
          scene.performances[name] = std::move(*performance);
        else
          std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
      }
}

// PlayPerformanceGroup and StopPerformanceGroup. The game uses one performance, and in it only Vexx moves: his first way out of the Hall of Heroes.
void Perform(Scene& scene, const vexxed::LinkParameters& parameters) {
  if (!scene.vexx)
    return;
  const auto found = scene.performances.find(PerformanceName(parameters));
  const bool starts = parameters.Integer("a") == 0 && found != scene.performances.end();
  scene.vexx->play.Perform(starts ? std::optional(found->second) : std::nullopt);
}

// Lets the objects of the level react: `objects` and `characters` are their numbers for each model and character. Without
// this, the level can still be shown.
void LoadReactions(vexxed::GameFiles& files, TextureCache& cache, const std::vector<std::vector<std::size_t>>& objects,
                   const std::vector<std::vector<std::size_t>>& characters, const std::vector<PlacedSolid>& solids,
                   const vexxed::LevelLinks::SavedValues& saved, Scene& scene) {
  scene.effects = std::make_unique<vexxed::ParticleEffects>();
  LoadPerformances(files, scene);
  const auto setMode = [&scene](std::size_t character, const vexxed::LinkedLevel::Mode& mode) {
    const auto animation = scene.otherAnimations.find(mode.animation);
    auto& movement = scene.movements[character];
    if (animation == scene.otherAnimations.end() || animation->second.bones != scene.levelCharacters[character].character.bones.size())
      return;
    movement.animation = animation->second;
    movement.speed = mode.speed;
    movement.repeats = mode.repeats;
    movement.carried = mode.carried;
    movement.expressions.reset(); // TODO: those of the new animation
    movement.file = mode.animation;
    movement.started = scene.seconds;
    movement.before = 0;
  };
  scene.reactions = std::make_unique<vexxed::LevelReactions>(vexxed::LevelReactions::Scene{
      *scene.links, scene.level, scene.levelCharacters, scene.solids, *scene.effects, scene.flashes,
      [&scene](std::size_t character) -> const std::vector<vexxed::Matrix>& { return scene.movements[character].bones; }, setMode,
      [&scene](const std::string& level, const std::string& entrance) { scene.door = Scene::Door{level, entrance}; }, saved,
      [&scene](std::size_t object, const vexxed::LinkEvent& event, const vexxed::Matrix& place) { StrikeVexx(scene, object, event, place); },
      [&scene](std::size_t object, const vexxed::LinkEvent& event) { SpawnThing(scene, object, event, false); },
      [&scene](std::size_t object, const vexxed::LinkEvent& event) { SpawnThing(scene, object, event, true); },
      [&scene](std::size_t object, const std::shared_ptr<const vexxed::LinkedLevel::Type>& type) {
        if (scene.creatures)
          scene.creatures->becoming.emplace_back(object, type);
      },
      [&scene](std::size_t object, const std::string& message) {
        if (!scene.vexx)
          return;
        if (message == "MakePlayerRunAI") // to the region that begins the scene; this is its name
          if (const std::size_t goal = FindObject(*scene.links, "Your Mom"); goal != vexxed::LinkedLevel::kNone)
            scene.vexxRuns = Scene::Run{scene.links->objects[goal].position};
        if (scene.smallGame && scene.smallGame->Rules().Referee() == object)
          scene.smallGame->Rules().Hear(message);
        if (!scene.creatures)
          return;
        const vexxed::Prey prey = VexxAsPrey(scene.vexx->play.Get());
        for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i)
          if (scene.creatures->shows[i].object == object)
            scene.creatures->all.Hear(i, message, &prey);
      },
      scene.menus ? scene.menus : scene.menusOnTop,
      [&scene](const vexxed::LevelLinks::Output::VexxOrder& order) {
        using namespace vexxed::vector_math;
        constexpr float kRadians = 3.14159265f / 180;
        if (!scene.vexx)
          return;
        vexxed::Play& play = scene.vexx->play;
        if (order.position || order.degrees)
          play.Put(order.position.value_or(play.Get().position), order.degrees ? *order.degrees * kRadians : play.Get().yaw);
        const vexxed::Vector back = play.Get().Forward() * -1, up{0, 1, 0}, right = Cross(up, back);
        vexxed::Vector speed = play.Get().velocity;
        const vexxed::Vector axes[] = {right, up, back};
        for (std::size_t i = 0; i < 3; ++i)
          if (order.speed[i])
            speed = speed + axes[i] * (*order.speed[i] - Dot(speed, axes[i]));
        for (std::size_t i = 0; i < 3; ++i)
          speed[i] = order.worldSpeed[i].value_or(speed[i]);
        play.SetSpeed(order.isHeld ? vexxed::Vector{} : speed);
        if (order.isHeld)
          play.Stay();
        if (order.isSeated)
          play.StaySeated();
        if (order.passes)
          play.PassThrough();
        if (order.knock)
          play.Knock(scene.vexx->settings, play.Get().position - *order.knock, order.knock);
        else if (order.push != vexxed::Vector{})
          play.Throw(order.push);
        if (order.flight) {
          const float gravity = vexxed::vexx_body::kGravity * scene.vexx->settings.gravity;
          play.Throw(vexxed::SpeedToReach(order.flight->to - play.Get().position, order.flight->seconds, gravity) - play.Get().velocity);
        }
        if (order.carry != vexxed::Vector{})
          play.Push(order.carry);
        if (order.lockTime > 0)
          play.LockAirControl(order.lockTime);
        if (order.health && *order.health <= 0)
          play.Kill(scene.vexx->settings);
        else if (order.health)
          play.SetHealth(std::min(*order.health, vexxed::Vexx::kMostHealth));
      },
      [&scene](std::size_t object, float amount, vexxed::HarmKind kind) {
        return scene.vexx && scene.vexx->play.Harm(scene.vexx->settings, scene.reactions->Links().Get(object).position, amount, kind, [] { return AnyNumber(0, 1); });
      },
      [&scene](std::size_t object, float amount) {
        if (!scene.creatures)
          return;
        const auto& shows = scene.creatures->shows;
        const auto show = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == object; });
        if (show != shows.end())
          scene.creatures->all.Burn(static_cast<std::size_t>(show - shows.begin()), amount);
      },
      [&scene](std::size_t object, const vexxed::Vector& speed) {
        if (!scene.creatures)
          return;
        const auto& shows = scene.creatures->shows;
        const auto show = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == object; });
        if (show != shows.end())
          scene.creatures->all.Push(static_cast<std::size_t>(show - shows.begin()), speed);
      },
      [&scene](float health) {
        if (scene.vexx)
          scene.vexx->play.SetHealth(std::min(scene.vexx->play.Get().health + health, vexxed::Vexx::kMostHealth));
      },
      [&scene](const std::string& mode) {
        if (!scene.vexx)
          return;
        vexxed::Play& play = scene.vexx->play;
        play.ChangePower(mode);
        play.Pose(mode);
        play.Sit(mode);
        if (vexxed::SameName(mode, "activate_shaman"))
          play.Celebrate();
        else if (vexxed::SameName(mode, "pulse_jump")) // through a door above him
          play.JumpHigh(scene.vexx->settings);
        else if (vexxed::SameName(mode, "jump"))
          play.Jump(scene.vexx->settings);
        else if (mode.size() > 8 && vexxed::SameName(mode.substr(0, 8), "sundial_"))
          play.Balance(vexxed::SameName(mode, "sundial_turn_right") ? 1 : vexxed::SameName(mode, "sundial_turn_left") ? -1 : 0);
        else if (vexxed::SameName(mode, "fake_run") || vexxed::SameName(mode, "idle"))
          play.FakeRun(vexxed::SameName(mode, "fake_run"));
      },
      [&scene](std::size_t object, const vexxed::LinkEvent& event) {
        if (event.kind == vexxed::EventKind::TimeWarp)
          scene.time.Start(event.parameters);
        else if (vexxed::PictureEffects::Handles(event.kind))
          scene.pictureEffects.Handle(event);
        else if (event.kind == vexxed::EventKind::Countdown)
          scene.countdowns.Handle(object, event.parameters);
        else if (event.kind == vexxed::EventKind::DisplayMessage)
          scene.texts.Show(event.parameters);
        else if (event.kind == vexxed::EventKind::MorphExpression)
          ShowExpression(scene, event.parameters);
        else if (event.kind == vexxed::EventKind::VexxConstraint) {
          if (scene.vexx)
            scene.vexx->play.Allow(event.parameters.Bits("a"), event.parameters.Bits("d"));
        } else if (event.kind == vexxed::EventKind::VexxAirControlLock) {
          if (scene.vexx)
            scene.vexx->play.LockAirControl(static_cast<float>(event.parameters.Number("time")));
        } else if (event.kind == vexxed::EventKind::VexxTimer) {
          if (scene.vexx && event.parameters.Integer("k") == 1) // nothing in the game uses its second clock
            scene.vexx->play.ChangeAir(event.parameters.Integer("a"), static_cast<float>(event.parameters.Number("t")));
        } else if (event.kind == vexxed::EventKind::VexxFeatures)
          ChangeFeatures(scene, event.parameters.Bits("a"));
        else if (event.kind == vexxed::EventKind::Mesh)
          ChangeLook(scene, event.parameters.Text("fi"));
        else if (event.kind == vexxed::EventKind::Set)
          SetVexx(scene, event.parameters);
        else if (event.kind == vexxed::EventKind::PlayPerformance)
          Perform(scene, event.parameters);
        else if (event.kind == vexxed::EventKind::ScreenShake)
          scene.shakes.Start(event.parameters, scene.reactions->Links().Get(object).position, AnyNumber);
        else if (event.kind == vexxed::EventKind::Rumble)
          scene.rumble.Start(event.parameters, scene.reactions->Links().Get(object).position, scene.vexx->play.Get().position);
        else if (event.kind == vexxed::EventKind::RumbleActivate)
          scene.rumble.Handle(event.parameters);
        else if (event.kind == vexxed::EventKind::Camera && scene.shots)
          HandleCamera(scene, object, event);
        else if (scene.stage)
          scene.stage->Handle(object, event);
      },
      [&scene](std::size_t object) { return CountStuns(scene, object); },
      [&scene](std::size_t owner, const std::string& file, const vexxed::Vector& place) {
        if (scene.creatures)
          scene.births.push_back({owner, file, place});
      }});
  if (scene.firstValues)
    scene.reactions->Links().SetFirstValues(scene.firstValues);
  scene.reactions->Links().SetPassingValues(scene.passingValues);
  scene.reactions->Links().SetLanguage(scene.language);
  for (std::size_t i = 0; i < objects.size(); ++i)
    scene.reactions->AddModels(i, objects[i]);
  for (std::size_t i = 0; i < characters.size(); ++i)
    scene.reactions->AddCharacters(i, characters[i]);
  for (const PlacedSolid& solid : solids)
    scene.reactions->AddSolid(solid.object, solid.number, solid.isGhost);
  scene.reactions->LoadEffects(EffectFiles(files, cache));
}

// The shot of the ground blast, and what it shows where it hits. The port does not follow the links of particles; see player/ground_blast.hpp.
const std::string kBlastShot = vexxed::CleanFileName("data\\particle\\jinx\\ground_blast\\collision_sphere_explosion.par");
constexpr const char* kBlastEffects[] = {"data\\particle\\jinx\\ground_blast\\ekhitground.eff", "data\\particle\\jinx\\ground_blast\\poof_out_blast.eff"};

// Reads the effects of what he does before they are needed, so that the game does not stop for a moment later.
void LoadVexxEffects(vexxed::GameFiles& files, TextureCache& cache, Scene& scene) {
  if (!scene.links || !scene.effects)
    return;
  const auto& objects = scene.links->objects;
  const auto found = std::find_if(objects.begin(), objects.end(), [](const auto& object) {
    return object.type && vexxed::SameFileName(object.type->file, "data/actors/jinx/jinx.atr");
  });
  if (found == objects.end())
    return;
  const auto number = static_cast<std::size_t>(found - objects.begin());
  Scene::VexxEffects out{number, vexxed::LinkRunner(nullptr, &found->type->links), {}, {}};
  const auto reader = EffectFiles(files, cache);
  const auto loadFile = [&](const std::string& file) {
    std::string error;
    const auto [place, isNew] = out.numbers.try_emplace(file, vexxed::ParticleLibrary::kNone);
    if (isNew && (place->second = scene.effects->Load(file, reader, error)) == vexxed::ParticleLibrary::kNone)
      std::fprintf(stderr, "WARNING: The effect %s is missing: %s\n", file.c_str(), error.c_str());
  };
  const auto load = [&](const vexxed::Link& link) {
    for (const auto& event : link.events)
      for (const auto& start : vexxed::MakeEffects(*scene.links, number, event))
        loadFile(start.file);
  };
  for (const char* const file : kBlastEffects)
    loadFile(vexxed::CleanFileName(file));
  for (const auto& clip : scene.vexx->settings.clips) {
    if (const auto* const links = found->type->links.FindAnimation(clip.file))
      std::for_each(links->All().begin(), links->All().end(), load);
  }
  for (const auto& link : found->type->links.links.All()) {
    if (link.cause.kind == vexxed::CauseKind::ModeChange || link.cause.kind == vexxed::CauseKind::Name)
      load(link);
  }
  scene.vexxEffects = std::move(out);

  if (!scene.vexx->face)
    return;
  for (const auto& object : objects)
    for (const auto& link : object.links.All())
      for (const auto& event : link.events) {
        const std::string name = event.kind == vexxed::EventKind::MorphExpression ? vexxed::CleanFileName(event.parameters.Text("n")) : "";
        const auto file = found->type->expressions.find(name);
        if (name.empty() || file == found->type->expressions.end() || scene.expressionsOfLinks.contains(name))
          continue;
        const auto clip = LoadFaceClip(files, *scene.vexx->face, {{}, {{file->second, 0, 1, 1, 1, 1}}});
        if (!clip.cues.empty())
          scene.expressionsOfLinks.emplace(name, clip.cues[0]);
      }
}

// Creatures and objects feel a blow of Vexx.
void StrikeAll(Scene& scene, const vexxed::Blow& blow) {
  if (scene.creatures)
    scene.creatures->all.Strike(blow);
  if (scene.reactions)
    scene.reactions->Feel({blow.from, blow.to, blow.radius, static_cast<int>(blow.kind), blow.number, blow.damage,
                           vexxed::LevelLinks::OtherOf(scene.vexxEffects->object), blow.back, blow.up, scene.vexx->play.Get().Forward(),
                           blow.way == vexxed::Blow::Way::FromPoint});
  if (scene.smallGame)
    scene.smallGame->Rules().Strike(blow);
}

// Starts them at their moments, and lets them move with his bones.
class VexxEffectHost : public vexxed::LinkHost {
public:
  explicit VexxEffectHost(Scene& scene) : m_scene(scene) {}

  void Update(float passed) {
    auto& effects = *m_scene.vexxEffects;
    const auto& [clip, before, now] = m_scene.vexx->animator.GetShown();
    auto& world = m_scene.effects->World();
    const auto& play = m_scene.vexx->play;
    if (!play.Changes().empty()) {
      for (const auto& [start, handle] : effects.playing) {
        if (start.endsWithMode)
          world.End(handle);
      }
    }
    std::erase_if(effects.playing, [&](const auto& playing) { return !world.Exists(playing.handle); });
    for (const auto& [start, handle] : effects.playing)
      world.Move(handle, Place(start));
    effects.lasting.Update(passed, [&](const vexxed::Blow& blow) { StrikeAll(m_scene, blow); });
    effects.runner.Advance(passed, *this);
    if (const int stabs = play.Get().Stabs(); std::exchange(effects.stabs, stabs) != stabs && stabs > 1) { // each is an attack of its own
      ++effects.attack;
      effects.blow.reset();
      effects.lasting.Clear();
    }
    for (const auto& [from, to, onGround] : play.Changes()) {
      ++effects.attack;
      effects.blow.reset();
      effects.lasting.Clear(); // CPlayerObject::SetMode
      vexxed::LinkTrigger change;
      change.kind = vexxed::CauseKind::ModeChange;
      change.previousName = vexxed::ModeName(from);
      change.name = vexxed::ModeName(to);
      effects.runner.Handle(change, *this);
      if (m_scene.reactions)
        m_scene.reactions->ChangeVexxMode(change.previousName, change.name);
    }
    LosePowers();
    // Punch3AltChargeHoldAdvance: once the smash will be strong
    const float charged = effects.charging;
    effects.charging = clip == vexxed::Clip::ChargeHold ? charged + passed : 0;
    const float least = m_scene.vexx->settings.leastCharge;
    if (charged < least && effects.charging >= least)
      Name("Punch3AltFullCharge");
    // The jumps are a pose of only two pictures, over and over. Their effects must not start 30 times a second.
    const bool isPose = m_scene.vexx->animations[static_cast<std::size_t>(clip)].frames <= 2;
    if (!isPose || clip != effects.clip)
      effects.runner.AdvanceAnimation(m_scene.vexx->settings.Get(clip).file, before, std::max(now, before + 0.0001f * isPose), *this);
    effects.clip = clip;
  }

  void Happen(const vexxed::LinkEvent& event, std::uint32_t) override {
    if (event.kind == vexxed::EventKind::Name)
      return Name(event.parameters.Text("name"));
    if (event.kind == vexxed::EventKind::VexxDamage)
      return Strike(event.parameters);
    if (event.kind == vexxed::EventKind::ScreenShake)
      return m_scene.shakes.Start(event.parameters, m_scene.vexx->play.Get().position, AnyNumber);
    if (event.kind == vexxed::EventKind::Rumble)
      return m_scene.rumble.Start(event.parameters, {}, {});
    if (event.kind == vexxed::EventKind::History || event.kind == vexxed::EventKind::Countdown) { // his powers have both
      if (m_scene.reactions)
        m_scene.reactions->HappenToVexx(event);
      return;
    }
    if (event.kind == vexxed::EventKind::ChangeChannel)
      return ScaleSpeed(event.parameters);
    auto& effects = *m_scene.vexxEffects;
    for (const auto& start : vexxed::MakeEffects(*m_scene.links, effects.object, event)) {
      const auto number = effects.numbers.find(start.file);
      if (start.target != effects.object || number == effects.numbers.end() || number->second == vexxed::ParticleLibrary::kNone)
        continue;
      const auto handle = m_scene.effects->Start(number->second, Place(start), start.MustMove(), FindPoint(), effects.object);
      if (start.takesSpeed && m_scene.vexx)
        m_scene.effects->World().Push(handle, m_scene.vexx->play.Get().velocity);
      if (start.file == kBlastShot) {
        const vexxed::Matrix place = Place(start);
        effects.blast.Start({place[0][3], place[1][3], place[2][3]});
        m_scene.effects->World().IgnoreLinks(handle);
      }
      if (start.MustMove())
        effects.playing.push_back({start, handle});
    }
  }
  std::optional<bool> Holds(const vexxed::LinkCondition& condition, std::uint32_t) override {
    const auto& values = condition.parameters;
    if (condition.kind == vexxed::ConditionKind::Mode)
      return vexxed::SameName(values.Text("m"), Mode()) == (values.Integer("c") == 0);
    if (condition.kind == vexxed::ConditionKind::Ground) {
      const vexxed::Vexx& vexx = m_scene.vexx->play.Get();
      const auto isWater = [this](const vexxed::Vector& place) { return m_scene.solids.FindWater(place) != nullptr; };
      return vexxed::LevelLinks::TouchFits(values, vexxed::LevelLinks::Touches(vexx.onGround, vexx.position, isWater));
    }
    return StartsInNewGame({condition}, vexxed::LinkCause::Rule::All);
  }
  std::string_view Mode() const override { return vexxed::ModeName(m_scene.vexx->play.Get().action); }
  float Random(float low, float high) override { return AnyNumber(low, high); }

  // Where his hot point with this name is
  static std::optional<vexxed::Matrix> PlaceNamed(const Scene& scene, std::string_view name) {
    const auto& points = scene.links->objects[scene.vexxEffects->object].type->hotPoints;
    const auto found = std::find_if(points.begin(), points.end(), [&](const auto& point) { return vexxed::SameName(point.name, name); });
    return found == points.end() ? std::nullopt : std::optional(PlacePoint(scene, static_cast<std::size_t>(found - points.begin())));
  }

private:
  // CLinkEventToChangeChannel: he loses a part of his speed over the ground whenever a fall ends. What the other links do to his speed
  // in his attacks is in Vexx.
  void ScaleSpeed(const vexxed::LinkParameters& values) {
    constexpr int kMultiply = 2, kSpeedX = 18; // in the file, channels count from 0
    const int axis = values.Integer("tach") - kSpeedX;
    if (values.Integer("app") != kMultiply || axis < 0 || axis > 2 || values.Number("time") != 0)
      return;
    vexxed::Vector speed = m_scene.vexx->play.Get().velocity;
    speed[static_cast<std::size_t>(axis)] *= static_cast<float>(values.Number("v"));
    m_scene.vexx->play.SetSpeed(speed);
  }
  // CJinxAttackEvent and ApplyPlayerAttack in PlayerAttack.cpp: the blows of one attack follow each other, and what is between
  // them is hit, too.
  void Strike(const vexxed::LinkParameters& values) {
    auto& last = m_scene.vexxEffects->blow;
    const auto number = [&](const char* name) { return static_cast<float>(values.Number(name)); };
    const auto point = static_cast<std::size_t>(std::max(values.Integer("hpx"), 0));
    const auto& points = m_scene.links->objects[m_scene.vexxEffects->object].type->hotPoints;
    // Nearly all blows have a place of their own, measured from him. They stay there for a moment. Only the others go with his hand.
    const vexxed::Vector own = {number("dx"), number("dy"), number("dz")};
    const bool hasPlace = own != vexxed::Vector{};
    const vexxed::Matrix body = PlaceVexx(m_scene), place = !hasPlace && point < points.size() ? PlacePoint(m_scene, point) : body;
    vexxed::Blow blow;
    constexpr int kKinds = static_cast<int>(vexxed::AttackKind::Count) - 1;
    blow.kind = static_cast<vexxed::AttackKind>(std::clamp(values.Integer("type"), 0, kKinds - 1) + 1);
    blow.way = static_cast<vexxed::Blow::Way>(std::clamp(values.Integer("cnd"), 0, 3));
    blow.damage = number("d");
    constexpr float kUsualRadius = 0.5f;
    blow.radius = number("radi") != 0 ? number("radi") : kUsualRadius;
    blow.back = number("cbb");
    blow.up = number("cbu");
    blow.to = hasPlace ? vexxed::Transform(body, own) : vexxed::Vector{place[0][3], place[1][3], place[2][3]};
    blow.from = last && !hasPlace ? last->to : blow.to;
    blow.number = m_scene.vexxEffects->attack;
    StrikeAll(m_scene, blow);
    if (!hasPlace) {
      last = blow;
      return;
    }
    const float wallRadius = number("ocr");
    if (wallRadius > 0)
      HitWalls(blow, wallRadius);
    m_scene.vexxEffects->lasting.Add(blow, number("t"), wallRadius != 0);
  }
  // Walls stop his claws: they throw him back a little, and there are sparks.
  void HitWalls(const vexxed::Blow& blow, float radius) {
    auto& play = m_scene.vexx->play;
    const vexxed::Vector start = m_scene.vexxEffects->lasting.LastWallCheck().value_or(play.Get().position);
    vexxed::Vector way = blow.to;
    for (std::size_t i = 0; i < 3; ++i)
      way[i] -= start[i];
    if (!m_scene.reactions || !m_scene.reactions->StopsBlow(start, way, radius))
      return;
    play.BounceBack({});
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::HitByVexx;
    trigger.number = static_cast<int>(blow.kind);
    constexpr std::uint32_t kNoDamage = 2, kNoCreature = 8, kWall = 16;
    trigger.bits = kNoDamage | kNoCreature | kWall;
    m_scene.reactions->Tell(m_scene.vexxEffects->object, trigger);
  }
  // The saved values 49 to 51 tell the level which power he has. The links that begin a power set them. Those of the modes in which it
  // ends set them back; the port has no such modes, because he can move at once (LoseStonePowerupSetup and the others).
  void LosePowers() {
    using Vexx = vexxed::Vexx;
    struct Kept { int item; Vexx::Power power; Vexx::Action begin; std::string_view end; };
    static constexpr Kept kAll[] = {{49, Vexx::Power::Stone, Vexx::Action::GetStone, "lose_stone_powerup"},
                                    {50, Vexx::Power::Swim, Vexx::Action::GetSwim, "lose_swim_powerup"},
                                    {51, Vexx::Power::Glide, Vexx::Action::GetGlide, "lose_glide_powerup"}};
    const Vexx& vexx = m_scene.vexx->play.Get();
    for (const auto& [item, power, begin, end] : kAll) {
      if (!m_scene.reactions || vexx.power == power || vexx.action == begin || m_scene.reactions->Links().Saved("data\\history\\game.hst", item) == 0)
        continue;
      vexxed::LinkTrigger change;
      change.kind = vexxed::CauseKind::ModeChange;
      change.name = end;
      m_scene.vexxEffects->runner.Handle(change, *this);
    }
  }
  void Name(std::string_view name) {
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::Name;
    trigger.name = name;
    m_scene.vexxEffects->runner.Handle(trigger, *this);
  }
  static vexxed::Matrix PlaceVexx(const Scene& scene) {
    vexxed::Matrix down = vexxed::kNoChange;
    down[1][3] = -scene.links->objects[scene.vexxEffects->object].type->ground; // the hot points are measured from his middle, and Play::Place from the ground
    return vexxed::Multiply(scene.vexx->play.Place(), down);
  }
  static vexxed::Matrix PlacePoint(const Scene& scene, std::size_t hotPoint) {
    return vexxed::PlaceHotPoint(*scene.links->objects[scene.vexxEffects->object].type, hotPoint, PlaceVexx(scene),
                                 &scene.levelCharacters[scene.vexx->number].character, scene.vexxEffects->bones);
  }
  vexxed::Matrix Place(const vexxed::EffectStart& start) const {
    const auto object = PlaceVexx(m_scene);
    if (start.hotPoint < 0)
      return vexxed::PlaceEffect(start, object, nullptr);
    const auto point = PlacePoint(m_scene, static_cast<std::size_t>(start.hotPoint));
    return vexxed::PlaceEffect(start, object, &point);
  }
  // It lives longer than this object, but not longer than the scene.
  vexxed::ParticleWorld::FindPoint FindPoint() const {
    return [&scene = m_scene](const std::string& name) -> std::optional<vexxed::Vector> {
      const auto& points = scene.links->objects[scene.vexxEffects->object].type->hotPoints;
      const auto found = std::find_if(points.begin(), points.end(), [&](const auto& point) { return vexxed::SameName(point.name, name); });
      if (found == points.end())
        return std::nullopt;
      const vexxed::Matrix place = PlacePoint(scene, static_cast<std::size_t>(found - points.begin()));
      return vexxed::Vector{place[0][3], place[1][3], place[2][3]};
    };
  }

  Scene& m_scene;
};

// Without a part of the sky, the level can still be shown.
void LoadSky(vexxed::GameFiles& files, const Options& options, const vexxed::Level& level, TextureCache& cache, Scene& scene) {
  std::string error;
  for (const auto& backdrop : level.backdrops) {
    const auto data = files.Read(backdrop.model, error);
    auto model = data ? vexxed::Model::Parse(*data, error) : std::nullopt;
    if (!model) {
      std::fprintf(stderr, "WARNING: a part of the sky is missing, %s: %s\n", backdrop.model.c_str(), error.c_str());
      continue;
    }
    auto textures = LoadTextures(files, model->textureNames, cache);
    scene.sky.models.push_back({std::move(*model), std::move(textures), {vexxed::kNoChange}});
    scene.sky.models.back().hasFog = backdrop.kind == vexxed::Level::Backdrop::Kind::WithOffset; // clouds
    scene.sky.backdrops.push_back(backdrop);
  }
  scene.sky.daySeconds = options.daySeconds;
  if (options.hour)
    scene.sky.clock.SetFraction(*options.hour / 24.0);
  else if (scene.links)
    vexxed::SetStartTime(*scene.links, [](const vexxed::Link& link) { return StartsInNewGame(link.conditions, link.cause.rule); }, scene.sky.clock);
}

vexxed::Vector CameraPosition(const Mtx view) {
  vexxed::Vector position{};
  for (std::size_t i = 0; i < 3; ++i)
    position[i] = -(view[0][i] * view[0][3] + view[1][i] * view[1][3] + view[2][i] * view[2][3]);
  return position;
}

void DrawSky(Scene::Sky& sky, const Mtx view, float passed) {
  if (sky.daySeconds > 0)
    sky.clock.SetFraction(sky.clock.Fraction() + passed / sky.daySeconds);
  else
    sky.clock.Advance(passed);
  sky.seconds += passed;
  const float day = sky.clock.Fraction();
  const vexxed::Vector camera = CameraPosition(view);
  for (std::size_t i = 0; i < sky.models.size(); ++i) {
    vexxed::PlacedModel& placed = sky.models[i];
    placed.places[0] = vexxed::PlaceBackdrop(sky.backdrops[i], camera, day, sky.seconds);
    if (sky.backdrops[i].kind != vexxed::Level::Backdrop::Kind::ColorSphere || placed.model.materials.empty())
      continue;
    auto& layers = placed.model.materials[0].layers; // the colours of the day, and perhaps the stars
    if (!layers.empty())
      layers[0].moveU = vexxed::SkyColorOffset(day);
    if (layers.size() > 1)
      layers[1].opacity = vexxed::StarStrength(day);
  }
  vexxed::DrawBackdrops(sky.models, view, sky.seconds);
}

// CSun::UpdatePosition: the sun of the links is where one sees it, and takes its glow along.
void MoveSuns(Scene& scene, const Mtx view) {
  for (const auto& backdrop : scene.sky.backdrops) {
    if (backdrop.kind != vexxed::Level::Backdrop::Kind::Sun)
      continue;
    const vexxed::Matrix place = vexxed::PlaceBackdrop(backdrop, CameraPosition(view), scene.sky.clock.Fraction(), scene.sky.seconds);
    scene.reactions->MoveCreature(backdrop.number, {place[0][3], place[1][3], place[2][3]}, {}, 1, false);
  }
}

// The box around the ground. Some levels have an empty ground: then the box around all objects.
void FindLevelBox(Scene& scene) {
  const auto isEmpty = [](const vexxed::Model& model) { return model.strips.empty() && model.triangles.empty(); };
  const bool hasGround = !scene.level.empty() && !isEmpty(scene.level[0].model);
  bool first = true;
  const auto add = [&](const auto& model, const std::vector<vexxed::Matrix>& places) {
    for (const vexxed::Matrix& place : places) {
      for (int corner = 0; corner < 8; ++corner) {
        const auto point = vexxed::Transform(place, {corner & 1 ? model.high[0] : model.low[0],
                                                     corner & 2 ? model.high[1] : model.low[1],
                                                     corner & 4 ? model.high[2] : model.low[2]});
        for (std::size_t i = 0; i < 3; ++i) {
          scene.levelLow[i] = first ? point[i] : std::min(scene.levelLow[i], point[i]);
          scene.levelHigh[i] = first ? point[i] : std::max(scene.levelHigh[i], point[i]);
        }
        first = false;
      }
    }
  };
  for (const auto& placed : scene.level) {
    if (isEmpty(placed.model))
      continue;
    add(placed.model, placed.places);
    if (hasGround)
      return;
  }
  for (const auto& placed : scene.levelCharacters)
    add(placed.character, placed.places);
}

void ShowSolids(Scene& scene, bool show) {
  scene.showsSolids = show;
  if (!show)
    return;
  scene.solidModels.clear(); // some may have moved
  for (const auto& mesh : scene.solids.Meshes()) {
    scene.solidModels.push_back({vexxed::MakeVisible(mesh), {}, {}});
    scene.solidModels.back().lit = vexxed::LitKind::None;
  }
  for (const auto& object : scene.solids.Objects())
    if (object.isSolid)
      scene.solidModels[object.mesh].places.push_back(object.place);
}

// The names are those of the developers' computers, or begin after "data".
std::string LookName(const std::string& model) {
  const std::string clean = vexxed::CleanFileName(model);
  const std::size_t root = clean.find("data\\");
  return root != std::string::npos ? clean.substr(root) : "data\\" + clean;
}

// Lakes have links, too: for the camera that dives, and for rocks that fall into them.
void GiveShapes(vexxed::LevelLinks& links, const std::vector<vexxed::Water>& water) {
  for (const vexxed::Water& one : water) {
    if (one.mesh)
      links.SetRegionMesh(one.object, one.mesh);
    GiveShapes(links, one.added);
    GiveShapes(links, one.removed);
  }
}

// The small game, if this level is one
void LoadSmallGame(vexxed::GameFiles& files, TextureCache& cache, Scene& scene) {
  if (!scene.links || !scene.reactions || !scene.vexx)
    return;
  using vexxed::MiniGame;
  constexpr char kSavedGame[] = "data\\history\\game.hst";
  constexpr int kPlaysSmallGame = 128; // CMiniGameReferee::Begin: the pause menu does not let him warp away then
  scene.reactions->Links().SetSaved(kSavedGame, kPlaysSmallGame, 0);
  const std::string values = MiniGame::kValues;
  const int rounds = scene.reactions->Links().Saved(values, MiniGame::kRounds);
  std::optional<Scene::SmallGame> game;
  if (auto tiles = vexxed::TileGame::Find(*scene.links, rounds))
    game.emplace(Scene::SmallGame{std::move(*tiles)});
  else if (auto rings = vexxed::RingGame::Find(*scene.links, rounds, static_cast<std::uint32_t>(AnyNumber(1, 1e6f))))
    game.emplace(Scene::SmallGame{std::move(*rings)});
  if (!game) {
    scene.reactions->Links().SetSaved(values, MiniGame::kRounds, 0); // a game that he has left begins again
    return;
  }
  std::string error;
  const auto data = files.Read("data\\actors\\jinx\\shadowvexx_model.atf", error);
  auto character = data ? vexxed::Character::Parse(*data, error) : std::nullopt;
  if (!character || character->bones.size() != scene.levelCharacters[scene.vexx->number].character.bones.size()) {
    std::fprintf(stderr, "WARNING: Vexx has nobody to play against: %s\n", error.c_str());
    return;
  }
  scene.smallGame = std::move(game);
  scene.reactions->Links().SetSaved(kSavedGame, kPlaysSmallGame, 1);
  scene.smallGame->animators.resize(scene.smallGame->Rules().CountShadows());
  scene.smallGame->postures.resize(scene.smallGame->animators.size());
  scene.smallGame->first = scene.levelCharacters.size();
  const auto textures = LoadTextures(files, character->textureNames, cache);
  for (std::size_t i = 0; i < scene.smallGame->animators.size(); ++i) {
    scene.levelCharacters.push_back({*character, character->vertices, textures, {}});
    scene.movements.push_back({std::nullopt, 1, true, {}, std::nullopt}); // UpdateSmallGame does it
  }
}

void UpdateRules(Scene& scene, vexxed::TileGame& game, float passed) {
  auto& reactions = *scene.reactions;
  const auto leave = [&](std::size_t tile) {
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::DisembarkedBy;
    trigger.kinds = 9; // as Vexx himself
    reactions.Tell(tile, trigger);
  };
  game.Update(scene.vexx->settings, {scene.solids, [&](std::size_t tile) { return reactions.Links().Get(tile).IsActive(); }, leave}, scene.vexx->play.Get(), passed);
  const auto returning = game.TakeReturningTiles();
  for (const std::size_t tile : returning)
    reactions.Conceal(tile, false);
  if (const std::size_t harm = FindObject(*scene.links, "region"); !returning.empty() && harm != vexxed::LinkedLevel::kNone)
    reactions.Conceal(harm, true); // nothing hurts him any more
}

void UpdateRules(Scene& scene, vexxed::RingGame& game, float passed) {
  auto& reactions = *scene.reactions;
  auto& vexx = *scene.vexx;
  const std::string file = vexxed::LinkedLevel::RingFile(*scene.links->objects[game.Referee()].type);
  const auto appear = [&](const vexxed::Vector& position) { return reactions.Spawn(file, position); };
  const auto move = [&](std::size_t ring, const vexxed::Vector& position) { reactions.MoveCreature(ring, position, {}, 1, false); };
  // Its links make a sound and an effect, and remove it.
  const auto remove = [&](std::size_t ring, vexxed::RingGame::RingEnd end) {
    vexxed::LinkTrigger trigger;
    if (end == vexxed::RingGame::RingEnd::Lost) {
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = "RingExplode";
    } else {
      trigger.kind = vexxed::CauseKind::Collided;
      trigger.kinds = 9; // of Vexx, and of his shadows
      trigger.type = end == vexxed::RingGame::RingEnd::TakenByVexx ? "$/Data/Actors/jinx\\jinx.atr" : "$/Data/Actors/jinx\\MINIGAMESHADOWVEXX\\MinigameShadowVexx.atr";
    }
    reactions.Tell(ring, trigger);
  };
  game.Update(vexx.settings, {scene.solids, appear, move, remove}, vexx.play.Get(), passed);
}

// After MoveVexx
void UpdateSmallGame(Scene& scene, float passed) {
  constexpr float kDeep = -12;
  using vexxed::MiniGame;
  auto& [kind, animators, postures, first, points] = *scene.smallGame;
  auto& vexx = *scene.vexx;
  auto& reactions = *scene.reactions;
  std::visit([&](auto& rules) { UpdateRules(scene, rules, passed); }, kind);
  MiniGame& game = scene.smallGame->Rules();
  if (const auto knock = game.TakeKnock())
    vexx.play.Knock(vexx.settings, knock->source, knock->thrown);
  if (const auto place = game.TakeReturn())
    vexx.play.Put(*place, vexx.play.Get().yaw);
  else if (vexx.play.Get().position[1] < kDeep) // here he waits; he does not lose a life
    vexx.play.Stay();
  for (std::size_t i = 0; i < animators.size(); ++i) {
    const auto& shadow = game.GetShadow(i);
    auto& placed = scene.levelCharacters[first + i];
    const auto& pose = animators[i].Update(vexx.animations, vexx.settings, shadow.body, passed);
    const vexxed::Matrix place = vexxed::PlaceOf(shadow.body);
    postures[i].Update(vexx.settings, shadow.body, animators[i].GetShown().clip, std::nullopt, passed);
    auto bones = postures[i].PoseBones(placed.character, pose, place, scene.solids);
    animators[i].HoldLedge(placed.character, shadow.body, place, bones);
    vexxed::MoveVertices(placed.character, bones, placed.vertices, nullptr);
    placed.places = {place};
  }

  // It would show where he falls.
  if (const std::size_t disc = FindObject(*scene.links, "VEXXCURSOR"); disc != vexxed::LinkedLevel::kNone && reactions.Links().Get(disc).IsActive() != game.ShowsDisc())
    reactions.Conceal(disc, !game.ShowsDisc());

  const std::string file = MiniGame::kValues;
  const auto restart = [&](int rounds) { reactions.Links().SetSaved(file, MiniGame::kRounds, rounds); };
  if (const auto result = game.TakeResult()) {
    std::printf("Round over: %s after %d points\n", result->isBest ? "won" : result->isLast ? "lost" : "not won", game.Points().points);
    std::fflush(stdout);
    restart(result->rounds);
    auto values = reactions.Links().Saved();
    values[{file, result->isBest && result->isLastRound ? MiniGame::kHasWon : MiniGame::kRoundIsOver}] = 1;
    reactions.ShareSaved(values);
    if (result->isLast) {
      vexxed::LinkTrigger trigger;
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = "PlayerLost";
      reactions.Tell(game.Referee(), trigger);
    }
  }
  switch (game.TakeNext()) {
  case MiniGame::Next::Round: scene.door = Scene::Door{}; break; // the same level again
  case MiniGame::Next::Heart:
    restart(0);
    if (const std::size_t heart = FindObject(*scene.links, "wraithheart"); heart != vexxed::LinkedLevel::kNone)
      reactions.Conceal(heart, false);
    break;
  case MiniGame::Next::Nothing: break;
  }
}

// The event "Mesh": Vexx is made of stone, or as usual again.
void ChangeLook(Scene& scene, const std::string& model) {
  if (!scene.vexx)
    return;
  const std::string name = LookName(model);
  const auto found = scene.vexx->looks.find(name);
  if (found == scene.vexx->looks.end() || name == scene.vexx->look)
    return;
  scene.vexx->look = name;
  auto& placed = scene.levelCharacters[scene.vexx->number];
  placed.character = found->second.character;
  placed.vertices = placed.character.vertices;
  placed.textures = found->second.textures;
}

// Reads the models that links can give him, so that the game does not stop for a moment later.
void LoadLooks(vexxed::GameFiles& files, TextureCache& cache, Scene& scene) {
  if (!scene.links)
    return;
  auto& vexx = *scene.vexx;
  const auto& usual = scene.levelCharacters[vexx.number];
  vexx.look = vexxed::CleanFileName(vexx.settings.model);
  vexx.looks.emplace(vexx.look, Scene::Vexx::Look{usual.character, usual.textures});
  for (const auto& object : scene.links->objects)
    for (const auto& link : object.links.All())
      for (const auto& event : link.events) {
        const std::string name = event.kind == vexxed::EventKind::Mesh ? LookName(event.parameters.Text("fi")) : "";
        if (!name.starts_with("data\\actors\\jinx\\") || vexx.looks.contains(name))
          continue;
        std::string error;
        const auto data = files.Read(name, error);
        auto character = data ? vexxed::Character::Parse(*data, error) : std::nullopt;
        if (!character || character->bones.size() != usual.character.bones.size()) {
          std::fprintf(stderr, "WARNING: Vexx cannot look like %s: %s\n", name.c_str(), error.c_str());
          continue;
        }
        auto textures = LoadTextures(files, character->textureNames, cache);
        vexx.looks.emplace(name, Scene::Vexx::Look{std::move(*character), std::move(textures)});
      }
}

// Loads everything that the player needs to move Vexx.
bool LoadVexx(vexxed::GameFiles& files, TextureCache& cache, Scene& scene, std::string& error) {
  constexpr char kSettings[] = "data/actors/jinx/jinx.atr";
  const auto data = files.Read(kSettings, error);
  const auto parts = data ? vexxed::ParseCompiledText(*data, error) : std::nullopt;
  auto settings = parts ? vexxed::VexxSettings::Read(*parts, error) : std::nullopt;
  const auto modelData = settings ? files.Read(settings->model, error) : std::nullopt;
  auto character = modelData ? vexxed::Character::Parse(*modelData, error) : std::nullopt;
  if (!character)
    return false;
  vexxed::VexxAnimator::Animations animations;
  for (std::size_t i = 0; i < animations.size(); ++i) {
    auto& clip = settings->clips[i];
    const auto file = files.Read(clip.file, error);
    auto animation = file ? vexxed::Animation::Parse(*file, error) : std::nullopt;
    if (!animation)
      return false;
    if (animation->bones != character->bones.size()) {
      error = "This animation does not belong to Vexx: " + clip.file;
      return false;
    }
    clip.length = animation->Length();
    animations[i] = std::move(*animation);
  }
  vexxed::SetLedgeMoves(*settings, *character, animations);
  float lowest = scene.levelLow[1];
  for (const auto& object : scene.solids.Objects())
    lowest = std::min(lowest, object.low[1]);
  constexpr float kBelow = 20; // he falls out of the level for a moment before he starts again
  constexpr float kRadians = 3.14159265f / 180;
  auto face = LoadFace(settings->model, *modelData);
  std::array<vexxed::FaceClip, vexxed::kClips> faceClips;
  if (face) {
    LoadBlink(files, *face, settings->blink);
    for (std::size_t i = 0; i < faceClips.size(); ++i)
      faceClips[i] = LoadFaceClip(files, *face, settings->clips[i].expressions);
  }
  scene.hits.looks.Load([&](const std::string& name) { std::string message; return files.Read(name, message); },
                        [&](const std::vector<std::string>& names) { return LoadTextures(files, names, cache); });
  auto textures = LoadTextures(files, character->textureNames, cache);
  auto vertices = character->vertices;
  scene.vexx = Scene::Vexx{std::move(*settings), std::move(animations), {}, {}, std::move(face), std::move(faceClips), scene.levelCharacters.size(),
                           vexxed::Play(scene.start->position, scene.start->degrees * kRadians, lowest - kBelow)};
  scene.levelCharacters.push_back({std::move(*character), std::move(vertices), std::move(textures), {vexxed::kNoChange}});
  scene.movements.push_back({std::nullopt, 1, true, {}, std::nullopt}); // MoveVexx does it
  LoadLooks(files, cache, scene);
  return true;
}

// How a creature of this type behaves, with the lengths and ways of its animations. `files`: null if they all have been read
std::optional<vexxed::CreatureSettings> ReadCreature(vexxed::GameFiles* files, const vexxed::LinkedLevel::Object& object, const vexxed::LinkedLevel::Type& type,
                                                     const vexxed::Vector& scale, std::size_t bones, Scene& scene) {
  auto settings = type.creature ? vexxed::CreatureSettings::Read(*type.creature, object.creature ? &*object.creature : nullptr, scale[1]) : std::nullopt;
  if (!settings)
    return std::nullopt;
  if (settings->species == vexxed::Species::Mummy)
    for (const auto& other : scene.links->objects)
      if (other.type->creature && vexxed::SameFileName(other.type->file, vexxed::Creature::kBallFile))
        settings->ReadBall(*other.type->creature, other.type->scale[1]);
  std::string error;
  const auto readAll = [&](std::vector<vexxed::CreatureSettings::Clip>& clips, std::size_t bones, const vexxed::Vector& scale) {
    std::erase_if(clips, [&](auto& clip) {
      auto found = scene.otherAnimations.find(clip.file);
      if (found == scene.otherAnimations.end()) {
        const auto data = files ? files->Read(clip.file, error) : std::nullopt;
        auto animation = data ? vexxed::Animation::Parse(*data, error) : std::nullopt;
        if (!animation)
          return true;
        found = scene.otherAnimations.emplace(clip.file, std::move(*animation)).first;
      }
      const vexxed::Animation& animation = found->second;
      if (animation.bones != bones || animation.frames < 2)
        return true;
      clip.length = animation.Length();
      for (std::size_t frame = 0; frame < animation.frames; ++frame) {
        vexxed::Vector move = animation.keys[frame * bones].move;
        for (std::size_t axis = 0; axis < 3; ++axis)
          move[axis] = (move[axis] - animation.keys[0].move[axis]) * scale[axis];
        clip.way.push_back(move);
      }
      return false;
    });
  };
  for (auto& clips : settings->clips)
    readAll(clips, bones, scale);
  readAll(settings->approaching, 1, {1, 1, 1});
  return settings;
}

// The size of an object if it had this type
vexxed::Vector ScaleAs(const vexxed::LinkedLevel::Object& object, const vexxed::LinkedLevel::Type& type) {
  vexxed::Vector scale = object.scale;
  for (std::size_t i = 0; i < 3; ++i)
    scale[i] *= type.scale[i] / (object.type->scale[i] != 0 ? object.type->scale[i] : 1);
  return scale;
}

// Reads the creatures that move. `characters`: the objects of each one in `levelCharacters`
void LoadCreatures(vexxed::GameFiles& files, TextureCache& cache, const std::vector<std::vector<std::size_t>>& characters, Scene& scene) {
  if (!scene.links || !scene.reactions || !scene.vexxEffects)
    return;
  Scene::Creatures out;
  std::string error;
  for (std::size_t i = 0; i < characters.size(); ++i) {
    const auto& object = scene.links->objects[characters[i][0]];
    if (characters[i].size() != 1)
      continue;
    auto settings = ReadCreature(&files, object, *object.type, object.scale, scene.levelCharacters[i].character.bones.size(), scene);
    if (!settings)
      continue;
    constexpr float kRadians = 3.14159265f / 180;
    out.all.Add(std::move(*settings), object.position, object.degrees[1] * kRadians);
    Scene::Creatures::Show show;
    show.object = characters[i][0];
    show.character = i;
    show.position = object.position;
    out.shows.push_back(std::move(show));
  }
  std::printf("Creatures: %zu that move\n", out.shows.size());
  if (out.shows.empty())
    return;
  out.all.SetWays(&scene.links->ways);
  // What they can become: read once here, so that the game does not stop for a moment later.
  for (const auto& [name, type] : scene.links->laterTypes) {
    const auto data = files.Read(type->model, error);
    auto character = data ? vexxed::Character::Parse(*data, error) : std::nullopt;
    if (!character) {
      std::fprintf(stderr, "WARNING: %s is missing: %s\n", type->model.c_str(), error.c_str());
      continue;
    }
    ReadCreature(&files, scene.links->objects[0], *type, {1, 1, 1}, character->bones.size(), scene); // only its animations
    auto textures = LoadTextures(files, character->textureNames, cache);
    out.later.emplace(type.get(), Scene::Creatures::Later{std::move(*character), std::move(textures)});
  }
  for (std::size_t i = 0; i < characters.size(); ++i)
    if (const auto& type = scene.links->objects[characters[i][0]].type; scene.links->laterTypes.contains(type->file))
      out.later.try_emplace(type.get(), Scene::Creatures::Later{scene.levelCharacters[i].character, scene.levelCharacters[i].textures});
  out.things = std::make_unique<vexxed::CreatureThings>(*scene.links, scene.level, *scene.effects);
  std::vector<std::size_t> objects;
  for (const auto& show : out.shows)
    objects.push_back(show.object);
  out.things->Load(objects, EffectFiles(files, cache));
  scene.creatures = std::move(out);
}

// A creature gets the looks and the settings of this type. `yaw`: radians. False: it cannot
bool TurnInto(Scene& scene, std::size_t number, const std::shared_ptr<const vexxed::LinkedLevel::Type>& type, float yaw) {
  auto& creatures = *scene.creatures;
  auto& show = creatures.shows[number];
  auto& self = scene.links->objects[show.object];
  const auto later = creatures.later.find(type.get());
  if (later == creatures.later.end())
    return false;
  const auto& [character, textures] = later->second;
  const vexxed::Vector scale = ScaleAs(self, *type);
  auto settings = ReadCreature(nullptr, self, *type, scale, character.bones.size(), scene);
  if (!settings)
    return false;
  self.scale = scale;
  self.type = type;
  creatures.all.Replace(number, std::move(*settings), self.position, yaw);
  auto& placed = scene.levelCharacters[show.character];
  placed.character = character;
  placed.vertices = character.vertices;
  placed.textures = textures;
  return true;
}

// Creatures that a link has changed into another type, mostly because the night begins or ends: they appear again where they began.
void ChangeCreatures(Scene& scene) {
  auto& creatures = *scene.creatures;
  for (const auto& [object, type] : std::exchange(creatures.becoming, {})) {
    const auto show = std::find_if(creatures.shows.begin(), creatures.shows.end(), [&](const auto& one) { return one.object == object; });
    const auto later = creatures.later.find(type.get());
    if (show == creatures.shows.end() || (later == creatures.later.end() && type != scene.links->objects[object].type))
      continue;
    const auto number = static_cast<std::size_t>(show - creatures.shows.begin());
    const auto& self = scene.links->objects[object];
    if (type == self.type) // its links say so when it dies
      show->deadFor = 0;
    if (creatures.all.Get(number).IsHarmless() || type == self.type)
      continue;
    constexpr float kRadians = 3.14159265f / 180;
    if (!TurnInto(scene, number, type, self.degrees[1] * kRadians))
      continue;
    if (self.isSpare)
      creatures.all.LetDieForever(number);
    creatures.things->Drop(object);
    scene.movements[show->character].bones.clear();
    *show = {object, show->character, nullptr, {}, 0, {}, {}, 0, self.position, std::nullopt, show->returned};
    scene.reactions->Renew(object);
  }
}

// Whether the picture may show a part of this ball; also a little beside the picture
bool IsInView(const vexxed::Matrix& view, const vexxed::Vector& place, float radius) {
  const vexxed::Vector seen = vexxed::Transform(view, place);
  const float depth = -seen[2] + radius;
  const float side = std::max(1.5f, std::tan(static_cast<float>(g_graphics.fieldOfView) / 2 * 3.14159265f / 180) * vexxed::PictureShape());
  return depth > 0 && std::fabs(seen[0]) < depth * side + radius && std::fabs(seen[1]) < depth + radius;
}

// Dead creatures come back where they began, after a while and only when nobody looks there.
void BringBackCreatures(Scene& scene, float passed) {
  constexpr float kNearest = 30, kRadians = 3.14159265f / 180;
  auto& creatures = *scene.creatures;
  const vexxed::Matrix view = scene.vexx->play.View();
  const auto isSeen = [&](const vexxed::Vector& place, float radius) {
    const vexxed::Vector seen = vexxed::Transform(view, place);
    return std::hypot(seen[0], seen[2]) < kNearest || IsInView(view, place, radius);
  };
  for (std::size_t i = 0; i < creatures.shows.size(); ++i) {
    auto& show = creatures.shows[i];
    const auto& settings = creatures.all.Get(i).Settings();
    if (!show.deadFor || !creatures.all.Get(i).IsGone() || (settings.returns >= 0 && show.returned >= settings.returns))
      continue;
    *show.deadFor += passed;
    const auto& self = scene.links->objects[show.object];
    if (*show.deadFor < settings.returnsAfter || isSeen(self.position, settings.radius * 2))
      continue;
    creatures.all.Replace(i, vexxed::CreatureSettings(settings), self.position, self.degrees[1] * kRadians);
    creatures.things->Drop(show.object);
    scene.movements[show.character].bones.clear();
    show = {show.object, show.character, nullptr, {}, 0, {}, {}, 0, self.position, std::nullopt, show.returned + 1};
    scene.reactions->Renew(show.object);
  }
}

vexxed::Prey VexxAsPrey(const vexxed::Vexx& vexx) {
  const bool isSneaking = vexx.action == vexxed::Vexx::Action::Move && vexx.averageSpeed < 2;
  vexxed::Prey prey{vexx.position, vexx.yaw, !vexx.SeemsHurt(), !vexx.IsDying(), vexx.IsUnderWater() || vexx.IsAtSurface(), isSneaking, vexx.IsHanging(), vexx.IsFallingDown(), 0};
  prey.isInvincible = vexx.isInvincible;
  prey.passes = vexx.IsFlying();
  return prey;
}

std::optional<vexxed::CreatureThings::Owner> FindOwner(const Scene& scene, std::size_t object) {
  if (!scene.creatures)
    return std::nullopt;
  const auto& shows = scene.creatures->shows;
  const auto show = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == object; });
  if (show == shows.end())
    return std::nullopt;
  const vexxed::Creature& creature = scene.creatures->all.Get(static_cast<std::size_t>(show - shows.begin()));
  if (creature.IsGone())
    return std::nullopt;
  return vexxed::CreatureThings::Owner{object, creature.Settings().species, creature.position, scene.reactions->Links().Get(object).IsDrawn(), creature.IsStriking()};
}

// It takes something into its hand, or spits it. `isThrown`: it throws what it holds.
void SpawnThing(Scene& scene, std::size_t object, const vexxed::LinkEvent& event, bool isThrown) {
  const auto owner = FindOwner(scene, object);
  if (!owner || !scene.vexx)
    return;
  const vexxed::Vector target = scene.vexx->play.Get().position;
  auto& things = *scene.creatures->things;
  if (isThrown)
    things.Throw(*owner, event, target);
  else
    things.Spawn(*owner, event, scene.reactions->PlaceOfHotPoint(object, event.hotPointName), target);
}

bool IsAttack(vexxed::Vexx::Action action) {
  using Action = vexxed::Vexx::Action;
  return (action >= Action::Slash1 && action <= Action::GroundBlast) || action == Action::Dive;
}

vexxed::AttackKind KindOfAttack(vexxed::Vexx::Action action) {
  using Action = vexxed::Vexx::Action;
  switch (action) {
  case Action::Slash1:
  case Action::Stab:
  case Action::LastStab: return vexxed::AttackKind::Slash1;
  case Action::Slash2: return vexxed::AttackKind::Slash2;
  case Action::Slash3: return vexxed::AttackKind::Slash3;
  case Action::Smash:
  case Action::ChargedSmash: return vexxed::AttackKind::Slam;
  case Action::Launch:
  case Action::Uppercut: return vexxed::AttackKind::Uppercut;
  case Action::FlareKick: return vexxed::AttackKind::Kick;
  case Action::GroundBlast: return vexxed::AttackKind::Pound;
  default: return vexxed::AttackKind::None;
  }
}

// The connection between the hot points of the first Sumo and of Vexx, whom he has picked up
void HoldInHands(Scene& scene, std::size_t creature) {
  constexpr float kReaches = 0.1f; // seconds, from his links
  const auto& sumo = scene.creatures->all.Get(creature);
  auto& play = scene.vexx->play;
  const vexxed::Matrix hands = scene.reactions->PlaceOfHotPoint(scene.creatures->shows[creature].object, "PickupPlayer");
  const vexxed::Vector place = play.Get().position;
  vexxed::Vector goal = {hands[0][3], hands[1][3], hands[2][3]};
  if (const auto head = scene.vexxEffects ? VexxEffectHost::PlaceNamed(scene, "stun_head") : std::nullopt)
    for (std::size_t i = 0; i < 3; ++i)
      goal[i] += place[i] - (*head)[i][3];
  const bool isNew = sumo.Mode() == vexxed::CreatureMode::PickUp && sumo.ModeTime() < kReaches;
  for (std::size_t i = 0; isNew && i < 3; ++i)
    goal[i] = place[i] + (goal[i] - place[i]) * (sumo.ModeTime() / kReaches);
  play.Face(sumo.yaw + 3.14159265f);
  play.HangAt(goal, sumo.ShowsPunch() ? vexxed::Vexx::Grip::Punched : vexxed::Vexx::Grip::PickedUp);
}

// What the creatures hold and throw. After PoseCreatures
void UpdateThings(Scene& scene, float passed) {
  auto& play = scene.vexx->play;
  const vexxed::Prey prey = VexxAsPrey(play.Get());
  for (const auto& hit : scene.creatures->things->Update(passed, *scene.reactions, scene.solids, &prey, [&](std::size_t object) { return FindOwner(scene, object); }))
    if (play.Get().CanBeHurt() && !play.Get().IsDying())
      play.Hurt(scene.vexx->settings, hit.source, hit.damage);
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  for (std::size_t i = 0; i < shows.size(); ++i) {
    if (all.Get(i).HasInHands())
      HoldInHands(scene, i);
    if (all.Get(i).IsSeizing()) { // it has him in its mouth, by the head
      constexpr float kHead = 0.45f;
      const vexxed::Matrix mouth = scene.reactions->PlaceOfHotPoint(shows[i].object, "Mouth");
      play.HangAt({mouth[0][3], mouth[1][3] - kHead, mouth[2][3]});
    }
    const bool isYabu = all.Get(i).IsYabu();
    if (all.Get(i).IsHolding() && !all.Get(i).IsGone() && (!isYabu || all.Get(i).Mode() == vexxed::CreatureMode::Inhibit))
      things->Strike(shows[i].object, *scene.reactions, {}, play.Get().position, passed);
    if (constexpr float kFirst = 0.833f; isYabu && all.Get(i).Mode() == vexxed::CreatureMode::Scream && all.Get(i).ClipTime() > kFirst)
      things->Strike(shows[i].object, *scene.reactions, shows[i].object, {}, passed, true);
    if (const std::size_t other = all.PartnerOf(i); other != vexxed::Creatures::kNone)
      things->Strike(shows[i].object, *scene.reactions, shows[other].object, {}, passed);
  }
}

// CPlayerAttack::ApplyCreatureAttack: he is hurt, and the links of the creature make the sparks for that.
void HurtByCreature(Scene& scene, std::size_t object, float damage, const std::optional<vexxed::Vector>& thrown) {
  auto& play = scene.vexx->play;
  const float before = play.Get().health;
  play.Hurt(scene.vexx->settings, scene.reactions->Links().Get(object).position, damage, thrown);
  vexxed::LinkTrigger trigger;
  trigger.kind = vexxed::CauseKind::HitByCreature;
  trigger.other = vexxed::LevelLinks::OtherOf(scene.vexxEffects->object);
  constexpr std::uint32_t kDamage = 1, kNoDamage = 2;
  trigger.bits = play.Get().health < before ? kDamage : kNoDamage;
  trigger.number = 1; // CPlayerAttack::kDefaultAttack
  scene.reactions->Tell(object, trigger);
}

void StrikeVexx(Scene& scene, std::size_t object, const vexxed::LinkEvent& event, const vexxed::Matrix& place) {
  if (!scene.creatures || !scene.vexx)
    return;
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  const auto show = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == object; });
  if (show == shows.end())
    return;
  const auto creature = static_cast<std::size_t>(show - shows.begin());
  const bool isDamage = event.kind == vexxed::EventKind::Damage;
  const float damage = static_cast<float>(event.parameters.Number(isDamage ? "damage" : "d"));
  const float radius = static_cast<float>(event.parameters.Number(isDamage ? "radius" : "radi"));
  const auto& vexx = scene.vexx->play.Get();
  constexpr float kBody = 0.3f, kHalf = 0.3f; // he is as high as three balls
  vexxed::Vector way = vexxed::vector_math::operator-(vexx.position, {place[0][3], place[1][3], place[2][3]});
  way[1] = std::max(std::fabs(way[1]) - kHalf, 0.0f);
  if (damage <= 0 || all.Get(creature).IsHarmless() || !vexx.CanBeHurt() || vexxed::vector_math::Length(way) > radius + kBody)
    return;
  const auto& settings = all.Get(creature).Settings();
  std::optional<vexxed::Vector> thrown;
  if (settings.throwsBack != 0 || settings.throwsUp != 0) {
    const vexxed::Vector from = all.Get(creature).position;
    const float x = vexx.position[0] - from[0], z = vexx.position[2] - from[2], length = std::max(std::hypot(x, z), 0.01f);
    thrown = vexxed::Vector{x / length * settings.throwsBack, settings.throwsUp, z / length * settings.throwsBack};
  }
  HurtByCreature(scene, object, damage, thrown);
  all.HasHit(creature);
}

constexpr char kGameValues[] = "data\\history\\game.hst";
enum GameValue { kLives = 1, kHealth = 2, kShards = 7, kJars = 8, kHearts = 9, kWorld = 52, kSumoRound = 53, kSumoRoundsWon = 54, kSumoRoundsLost = 55, kPower = 96, kMostPower = 97, kClawsBurn = 98, kNewPower = 115 };

// The two later forms of Yabu
constexpr char kMonsterYabu[] = "Bosses: MonsterYabu", kSecondYabu[] = "Bosses: NormalYabu2";

void TellAboutHit(Scene& scene, std::size_t object, const vexxed::Creatures::Event& event) {
  vexxed::LinkTrigger trigger;
  trigger.other = vexxed::LevelLinks::OtherOf(object);
  trigger.number = static_cast<int>(event.attack);
  const float health = scene.creatures->all.Get(event.creature).health;
  trigger.kind = vexxed::CauseKind::HitByVexx;
  constexpr std::uint32_t kDamage = 1, kNoDamage = 2, kCreature = 4;
  trigger.bits = (event.amount > 0 ? kDamage : kNoDamage) | kCreature;
  scene.reactions->Tell(scene.vexxEffects->object, trigger); // CPlayerAttack tells both: the sparks, the sound and the power are his links
  trigger.other = vexxed::LevelLinks::OtherOf(scene.vexxEffects->object);
  scene.reactions->Tell(object, trigger);
  if (event.amount > 0 && health > 0 && event.attack == vexxed::AttackKind::Slash1) // CPlayerObject::HandleCreatureAttacked
    scene.vexx->play.HasStruck(scene.creatures->all.Get(event.creature).position);
  // What feels nothing throws him back. The ground blast and the kick in the air do not have the setting `pbb` for that.
  if (event.amount <= 0 && health > 0 && event.attack != vexxed::AttackKind::Pound && event.attack != vexxed::AttackKind::Kick)
    scene.vexx->play.BounceBack(scene.creatures->all.Get(event.creature).position);
  if (event.amount > 0) {
    trigger.kind = vexxed::CauseKind::Damaged;
    trigger.health = health;
    scene.reactions->Tell(object, trigger);
  }
}

// Yabu knows his places from the start, and the monster that he becomes is not there yet.
void PrepareYabu(Scene& scene, std::size_t creature) {
  auto& all = scene.creatures->all;
  const auto find = [&](const std::string& name) {
    std::array<vexxed::Vector, vexxed::Creature::kYabuPoints> points{};
    for (std::size_t i = 0; i < points.size(); ++i)
      if (const std::size_t point = FindObject(*scene.links, name + std::to_string(i + 1)); point != vexxed::LinkedLevel::kNone)
        points[i] = scene.links->objects[point].position;
    return points;
  };
  if (const std::size_t citadel = FindObject(*scene.links, "CitadelBounds"); citadel != vexxed::LinkedLevel::kNone)
    all.SetRing(creature, {scene.links->objects[citadel].position, scene.links->objects[citadel].scale[0] / 2});
  all.SetPoints(creature, find("ReappearPoint"));
  if (all.Get(creature).IsLastYabu())
    return all.SetPillars(creature, find("PillarPoint"));
  for (std::size_t i = 0; i < scene.links->objects.size(); ++i)
    if (const std::string& code = scene.links->objects[i].type->code; code == kMonsterYabu || code == kSecondYabu)
      scene.reactions->Conceal(i, true);
}

// The Mummy knows its arena, and its ball waits with it.
void PrepareMummy(Scene& scene, Scene::Creatures::Show& show, std::size_t creature) {
  const auto& links = *scene.links;
  if (const std::size_t arena = FindObject(links, "ArenaBounds"); arena != vexxed::LinkedLevel::kNone)
    scene.creatures->all.SetRing(creature, {links.objects[arena].position, links.objects[arena].scale[0] / 2});
  show.ball = scene.reactions->Spawn(std::string(vexxed::Creature::kBallFile), show.position);
}

// Its ball is seen only while it rolls, and a mark on the ground where it will land.
void ShowBall(Scene& scene, const Scene::Creatures::Show& show, const vexxed::Creature& mummy) {
  constexpr float kDegrees = 180 / 3.14159265f;
  auto& reactions = *scene.reactions;
  const auto ball = mummy.Ball();
  const vexxed::Vector place = ball ? ball->place : mummy.position;
  reactions.MoveCreature(show.ball, place, {ball ? ball->angle * kDegrees : 0, mummy.yaw * kDegrees, 0}, 1, !ball);
  if (const std::size_t cursor = reactions.Links().SpawnedBy(show.ball); cursor != vexxed::LinkedLevel::kNone)
    reactions.MoveCreature(cursor, mummy.Cursor().value_or(place), {}, 1, !mummy.Cursor());
}

// This spare has just appeared here, and begins to live if it is a creature. Returns its number in `creatures`, or nothing.
std::optional<std::size_t> BringToLife(Scene& scene, std::size_t object, const vexxed::Vector& place, float yaw) {
  if (!scene.creatures)
    return std::nullopt;
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  const auto show = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == object; });
  if (show == shows.end())
    return std::nullopt;
  const auto number = static_cast<std::size_t>(show - shows.begin());
  all.Replace(number, vexxed::CreatureSettings(all.Get(number).Settings()), place, yaw);
  scene.movements[show->character].bones.clear();
  *show = {object, show->character, nullptr, {}, 0, {}, {}, 0, place, std::nullopt, 0};
  return number;
}

void SummonWraith(Scene& scene, const vexxed::Creatures::Event& event) {
  const std::size_t object = scene.reactions->Spawn(std::string(event.name), event.push);
  if (const auto wraith = BringToLife(scene, object, event.push, event.amount))
    scene.creatures->all.Serve(*wraith, event.creature);
}

// A small Goo Beast, or a big one in its place
void BringGoo(Scene& scene, const std::string& file, const vexxed::Vector& place, float yaw, vexxed::Creatures::Brood brood) {
  auto& all = scene.creatures->all;
  if (const auto goo = BringToLife(scene, scene.reactions->Spawn(file, place), place, yaw))
    all.Raise(*goo, brood);
  else
    all.Lose(brood);
}

// The drops that have fallen to the ground: each looks where it flew.
void BearGoo(Scene& scene) {
  for (const auto& [owner, file, place] : std::exchange(scene.births, {})) {
    const auto& shows = scene.creatures->shows;
    const auto mother = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == owner; });
    if (mother == shows.end())
      continue;
    const auto number = static_cast<std::size_t>(mother - shows.begin());
    const vexxed::Vector from = scene.creatures->all.Get(number).position;
    BringGoo(scene, file, place, std::atan2(from[0] - place[0], from[2] - place[2]), scene.creatures->all.TakeUnborn(number));
  }
}

// CGenerator::Generate
void UpdateGenerators(Scene& scene, float passed) {
  if (!scene.generators || !scene.vexx)
    return;
  const vexxed::Matrix view = scene.vexx->play.View();
  const auto eye = vexxed::Invert(view).value_or(vexxed::kNoChange);
  const vexxed::Generators::Camera camera{{eye[0][3], eye[1][3], eye[2][3]}, [&](const vexxed::Vector& place, float radius) { return IsInView(view, place, radius); }};
  auto& reactions = *scene.reactions;
  if (scene.creatures) // the spares that the night has changed are again as they were, or they would not be found
    for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i) {
      const std::size_t object = scene.creatures->shows[i].object;
      const auto& self = scene.links->objects[object];
      if (self.isSpare && self.spareType && self.type != self.spareType && reactions.Links().Get(object).isRemoved)
        TurnInto(scene, i, self.spareType, 0);
    }
  scene.generators->Update(passed, reactions.Links(), scene.vexx->play.Get().position, camera, [&](std::size_t generator, const std::string& file, const vexxed::Vector& place) {
    const std::size_t object = reactions.Spawn(file, place);
    if (object == vexxed::LinkedLevel::kNone)
      return object;
    // It does not come back after its death. At night it would begin again where it was made.
    scene.links->objects[object].position = place;
    if (const auto creature = BringToLife(scene, object, place, 0))
      scene.creatures->all.LetDieForever(*creature);
    vexxed::LinkTrigger spawned;
    spawned.kind = vexxed::CauseKind::Spawned;
    spawned.other = vexxed::LevelLinks::OtherOf(generator);
    reactions.Tell(generator, spawned);
    return object;
  });
}

// TransformIntoMonsterYabu
void ShowMonster(Scene& scene, std::size_t yabu, const vexxed::Vector& place) {
  constexpr float kHeight = 2.75f, kDegrees = 180 / 3.14159265f;
  const auto& objects = scene.links->objects;
  const auto monster = std::find_if(objects.begin(), objects.end(), [](const auto& object) { return object.type->code == kMonsterYabu; });
  if (monster == objects.end())
    return;
  const auto number = static_cast<std::size_t>(monster - objects.begin());
  const vexxed::Vector out = {place[0], place[1] + kHeight, place[2]};
  scene.reactions->Conceal(number, false);
  const float yaw = std::atan2(out[0], out[2]); // to the middle
  scene.reactions->MoveCreature(number, out, {0, yaw * kDegrees, 0}, 1, false);
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (shows[i].object == number) {
      all.Replace(i, vexxed::CreatureSettings(all.Get(i).Settings()), out, yaw);
      all.SetRing(i, all.Get(yabu).PlaceToFight());
      shows[i].position = out;
    }
}

// The message LaunchFireball: it reaches the place in 0.22 seconds.
void SpitFire(Scene& scene, const vexxed::Creatures::Event& event) {
  using namespace vexxed::vector_math;
  constexpr float kFlight = 0.22f, kAbove = 1;
  const vexxed::Creature& monster = scene.creatures->all.Get(event.creature);
  const vexxed::Matrix mouth = scene.reactions->PlaceOfHotPoint(scene.creatures->shows[event.creature].object, "inhale");
  const vexxed::Vector from = {mouth[0][3], mouth[1][3], mouth[2][3]};
  const vexxed::Vector to = {event.push[0], monster.PlaceToFight().middle[1] + kAbove, event.push[2]};
  scene.reactions->Spawn(std::string(vexxed::Creature::kFireballFile), from, (to - from) * (1 / kFlight));
}

// What Vexx carries goes with his hands. See src/game/carried_things.cpp
void CarryBurden(Scene& scene, float passed) {
  if (!scene.reactions)
    return;
  auto& play = scene.vexx->play;
  const vexxed::Vexx& vexx = play.Get();
  if (!vexx.Carries())
    return scene.reactions->DropBurden(vexx.position, vexx.yaw, vexx.Threw());
  if (!scene.reactions->Links().HasBurden())
    return play.LoseBurden();
  const bool isLifting = vexx.action == vexxed::Vexx::Action::Lift;
  scene.reactions->MoveBurden(vexx.position, vexx.yaw, vexx.ActionTime(), isLifting ? std::nullopt : VexxEffectHost::PlaceNamed(scene, "CarryingObject"), passed);
}

// The shot of the ground blast: what its particle does when it hits something
void BlastGround(Scene& scene, float passed) {
  std::vector<vexxed::GroundBlast::Target> targets;
  if (scene.creatures)
    for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i)
      if (const vexxed::Creature& creature = scene.creatures->all.Get(i);
          !creature.IsHarmless() && !creature.IsHidden() && scene.reactions->Links().Get(scene.creatures->shows[i].object).IsActive())
        targets.push_back({creature.Middle(), creature.Settings().radius});
  auto& effects = *scene.vexxEffects;
  const auto place = effects.blast.Update(passed, scene.solids, targets);
  if (!place)
    return;
  vexxed::Blow blow;
  blow.kind = vexxed::AttackKind::Pound;
  blow.way = vexxed::Blow::Way::FromPoint;
  blow.damage = vexxed::GroundBlast::kDamage;
  blow.radius = vexxed::GroundBlast::kRadius;
  blow.back = vexxed::GroundBlast::kBack;
  blow.up = vexxed::GroundBlast::kUp;
  blow.from = blow.to = *place;
  blow.number = effects.attack;
  StrikeAll(scene, blow);
  vexxed::Matrix there = vexxed::kNoChange;
  for (std::size_t axis = 0; axis < 3; ++axis)
    there[axis][3] = (*place)[axis];
  for (const char* const file : kBlastEffects)
    if (const auto found = effects.numbers.find(vexxed::CleanFileName(file)); found != effects.numbers.end() && found->second != vexxed::ParticleLibrary::kNone)
      scene.effects->Start(found->second, there);
}

// `passed`: seconds since the last frame. After MoveVexx
void UpdateCreatures(Scene& scene, float passed, bool isJumpHeld) {
  const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Movement);
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  auto& play = scene.vexx->play;
  auto& reactions = *scene.reactions;
  const auto& links = reactions.Links();
  for (std::size_t i = 0; i < shows.size(); ++i) // a link may have moved it, such as that of a Podling's attack
    if (const auto& position = links.Get(shows[i].object).position; position != shows[i].position)
      all.Carry(i, vexxed::vector_math::operator-(position, std::exchange(shows[i].position, position)));

  const auto& settings = scene.vexx->settings;
  for (std::size_t i = 0; i < shows.size(); ++i)
    all.SetTool(i, links.Counter(shows[i].object, 1));
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (all.Get(i).IsGhost()) {
      if (all.Get(i).IsHidden())
        reactions.SetOpacity(shows[i].object, 0);
      all.SetOpacity(i, links.Get(shows[i].object).opacity);
    }
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (all.Get(i).Settings().species == vexxed::Species::Sumo)
      if (const std::size_t ring = FindObject(*scene.links, "RingBounds"); ring != vexxed::LinkedLevel::kNone)
        all.SetRing(i, {links.Get(ring).position, links.Get(ring).scale[0] / 2});
  for (std::size_t i = 0; i < shows.size(); ++i)
    if ((all.Get(i).IsYabu() || all.Get(i).IsLastYabu()) && !all.Get(i).HasPoints())
      PrepareYabu(scene, i);
    else if (all.Get(i).IsAwake() && !all.Get(i).IsGone() && !links.Get(shows[i].object).IsActive())
      reactions.Conceal(shows[i].object, false);
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (all.Get(i).IsMummy() && shows[i].ball == vexxed::LinkedLevel::kNone)
      PrepareMummy(scene, shows[i], i);
  play.Guard(false); // the creatures may still hurt him
  vexxed::Prey prey = VexxAsPrey(play.Get());
  const vexxed::Matrix view = play.View();
  prey.view = vexxed::vector_math::Direction({-view[2][0], 0, -view[2][2]}, prey.view);
  prey.breaksFree = play.BreaksFree();
  prey.isStone = play.Get().power == vexxed::Vexx::Power::Stone;
  prey.isStabbing = play.Get().action == vexxed::Vexx::Action::Stab || play.Get().action == vexxed::Vexx::Action::LastStab;
  prey.attack = IsAttack(play.Get().action) ? scene.vexxEffects->attack : 0;
  prey.attackKind = KindOfAttack(play.Get().action);
  using Kind = vexxed::Creature::Event::Kind;
  bool hasBounced = false;
  vexxed::Vector shoved{};
  const auto setBurdens = [&](bool areSolid) {
    for (std::size_t i = 0; i < shows.size(); ++i)
      if (all.Get(i).Settings().species == vexxed::Species::Sumo)
        reactions.SetBurdenSolid(shows[i].object, areSolid);
  };
  setBurdens(false);
  all.SetBrainDead(g_cheats.brainDeadCreatures);
  for (const auto& event : all.Update(passed, scene.solids, &prey, [&](std::size_t i) { return links.Get(shows[i].object).IsActive(); })) {
    const std::size_t object = shows[event.creature].object;
    const vexxed::Creature& creature = all.Get(event.creature);
    vexxed::LinkTrigger trigger;
    trigger.other = vexxed::LevelLinks::OtherOf(scene.vexxEffects->object);
    switch (event.kind) {
    case Kind::ModeChange:
      reactions.SetCreatureMode(object, vexxed::NameOf(event.to));
      if (event.to == vexxed::CreatureMode::FirstKnockout || event.to == vexxed::CreatureMode::SecondKnockout)
        SetSumoBody(scene, false);
      if (shows[event.creature].ball != vexxed::LinkedLevel::kNone)
        reactions.SetCreatureMode(shows[event.creature].ball, creature.Ball() ? vexxed::NameOf(event.to) : "");
      break;
    case Kind::Hit: TellAboutHit(scene, object, event); break;
    case Kind::Burnt:
      trigger.kind = vexxed::CauseKind::Damaged;
      trigger.health = creature.health;
      reactions.Tell(object, trigger);
      break;
    case Kind::Died:
      trigger.kind = vexxed::CauseKind::Died;
      reactions.Tell(object, trigger);
      trigger.kind = vexxed::CauseKind::KilledByVexx;
      reactions.Tell(object, trigger);
      if (constexpr std::uint32_t kUsual = 32, kBoss = 64; (scene.links->objects[object].type->kinds & (kUsual | kBoss)) == kUsual)
        reactions.Spawn(vexxed::LinkedLevel::kHealth, creature.position); // CCreature::HandleDeath
      break;
    case Kind::Gone: reactions.RemoveCreature(object); break;
    case Kind::Splits: // a drop flies out, and it says where the small one comes
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = "SpawnMiniGooBeast";
      reactions.Tell(object, trigger);
      break;
    case Kind::Grows:
      BringGoo(scene, std::string(vexxed::Creature::kGooFile), creature.position, creature.yaw, scene.creatures->all.BroodOf(event.creature));
      break;
    case Kind::Says:
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = event.name;
      if (event.name == "RestoreUserControl") // the first Sumo begins a round
        SetSumoBody(scene, true);
      reactions.Tell(object, trigger);
      break;
    case Kind::BallSays:
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = event.name;
      if (shows[event.creature].ball != vexxed::LinkedLevel::kNone)
        reactions.Tell(shows[event.creature].ball, trigger);
      break;
    case Kind::Shocks: play.Shock(); break;
    case Kind::Seizes: break; // see UpdateThings
    case Kind::Touched: break; // TODO: the cause Collided
    case Kind::Hurt:
      HurtByCreature(scene, object, event.amount, event.isThrown ? std::optional(event.push) : std::nullopt);
      scene.vexx->isSwallowed = creature.Settings().species == vexxed::Species::Rex;
      break;
    case Kind::Bounced:
      if (std::exchange(hasBounced, true))
        break;
      play.Bounce(settings, isJumpHeld);
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = "vexxbounce";
      reactions.Tell(object, trigger);
      break;
    case Kind::Pushed: play.Push(event.push); break;
    case Kind::Shoved: shoved = event.push; break;
    case Kind::Pulled:
      for (std::size_t axis = 0; axis < 3; ++axis)
        shoved[axis] += event.push[axis];
      break;
    case Kind::Loosens: play.DropFromLedge(); break;
    case Kind::Tossed: play.Knock(settings, creature.position, event.push); break;
    case Kind::Scores:
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = event.name;
      if (const std::size_t board = FindObject(*scene.links, "sumo interface history controller"); board != vexxed::LinkedLevel::kNone)
        reactions.Tell(board, trigger);
      break;
    case Kind::Restarts: {
      auto values = links.Saved();
      values[{kGameValues, kSumoRound}] = 1;
      values[{kGameValues, kSumoRoundsWon}] = values[{kGameValues, kSumoRoundsLost}] = 0;
      reactions.ShareSaved(values);
      break;
    }
    case Kind::WonRound:
    case Kind::LostRound: { // EndRound of CSumo
      auto values = links.Saved();
      ++values[{kGameValues, event.kind == Kind::WonRound ? kSumoRoundsLost : kSumoRoundsWon}];
      if (event.amount == 0) // it was not the last one
        ++values[{kGameValues, kSumoRound}];
      reactions.ShareSaved(values);
      break;
    }
    case Kind::Summons: SummonWraith(scene, event); break;
    case Kind::Calls: scene.vexxRuns = Scene::Run{creature.PlaceToFight().middle, event.push}; break;
    case Kind::Becomes: ShowMonster(scene, event.creature, event.push); break;
    case Kind::Spits: SpitFire(scene, event); break;
    case Kind::Raises:
    case Kind::Topples: { // the links of the level do the rest
      const std::string name = "pillar" + std::to_string(static_cast<int>(event.amount) + 1);
      trigger.kind = event.kind == Kind::Raises ? vexxed::CauseKind::Name : vexxed::CauseKind::Died;
      trigger.name = name;
      if (const std::size_t pillar = FindObject(*scene.links, name); pillar != vexxed::LinkedLevel::kNone)
        reactions.Tell(pillar, trigger);
      break;
    }
    case Kind::Bursts:
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = "Explode";
      if (const std::size_t ball = links.SpawnedBy(object); ball != vexxed::LinkedLevel::kNone)
        reactions.Tell(ball, trigger);
      break;
    case Kind::Ended:
      if (creature.Mode() == vexxed::CreatureMode::Knockout) {
        // The links of the Sumo's last fall take the controller away and never give it back. Their scene lasts 5 s.
        // TODO: what does it in the original was not found.
        constexpr float kScene = 5;
        scene.vexxFreeIn = std::max(kScene - creature.ModeTime(), 0.01f);
      }
      trigger.kind = vexxed::CauseKind::AnimationEnded;
      reactions.Tell(object, trigger);
      break;
    }
  }
  if (scene.vexxFreeIn > 0 && (scene.vexxFreeIn -= passed) <= 0) {
    scene.vexxFreeIn = 0;
    reactions.Links().LetVexxListen();
  }
  if (shoved != vexxed::Vector{} && !play.Get().IsDying()) {
    constexpr float kBody = 0.3f;
    const auto hit = scene.solids.FindHit(play.Get().position, shoved, kBody);
    vexxed::Matrix change = vexxed::kNoChange;
    for (std::size_t axis = 0; axis < 3; ++axis)
      change[axis][3] = shoved[axis] * (hit ? hit->fraction : 1);
    play.Carry(change);
  }
  setBurdens(true);
  play.Guard(all.IsAnyGuarding());
  constexpr float kDegrees = 180 / 3.14159265f;
  std::vector<vexxed::LevelLinks::Rider> riders;
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (const auto ground = all.Get(i).Ground(); ground && !all.Get(i).IsGone())
      riders.push_back({shows[i].object, *ground, all.Get(i).position});
  reactions.SetRiders(std::move(riders));
  for (std::size_t i = 0; i < shows.size(); ++i) {
    if (shows[i].ball != vexxed::LinkedLevel::kNone)
      ShowBall(scene, shows[i], all.Get(i));
    if (all.Get(i).IsGone())
      continue;
    // One of the events above has put it somewhere else, such as the end of a round of the Sumo. It goes there with its next step.
    if (const auto& position = links.Get(shows[i].object).position; position != shows[i].position) {
      all.Carry(i, vexxed::vector_math::operator-(position, std::exchange(shows[i].position, position)));
      continue;
    }
    const auto shown = all.Show(i);
    vexxed::Vector degrees = links.Get(shows[i].object).degrees;
    degrees[1] = shown.yaw * kDegrees;
    if (all.Get(i).Pitches())
      degrees[0] = shown.pitch * kDegrees;
    if (all.Get(i).Leans())
      degrees[2] = shown.lean * kDegrees;
    reactions.MoveCreature(shows[i].object, shown.position, degrees, shown.height, all.Get(i).IsHidden());
    constexpr float kReach = 0.05f; // solid things keep its body away
    reactions.TouchByCreature(shows[i].object, all.Get(i).Middle(), all.Get(i).Settings().radius + kReach, passed);
    if (const auto fire = all.Get(i).BallOfFire())
      if (const std::size_t ball = links.SpawnedBy(shows[i].object); ball != vexxed::LinkedLevel::kNone)
        reactions.MoveCreature(ball, *fire, {}, 1, false);
    shows[i].position = shown.position;
  }
}

// HeadTrackCallBack in Sliph.cpp. `from`: where the neck begins, `parent`: the bone before it, `neck`: how far it is bent now
void BendNeck(const vexxed::Character& character, const vexxed::Creature::NeckBend& bend, const vexxed::Vector& from, const vexxed::Matrix& parent,
              float passed, float& neck, vexxed::Matrix& own) {
  constexpr float kPi = 3.14159265f, kMost = kPi / 3, kEachStep = 0.9f; // of the way is left after a step
  const auto up = [](const vexxed::Vector& way) { return std::atan2(way[1], std::hypot(way[0], way[2])); };
  const auto before = static_cast<std::size_t>(character.bones[vexxed::Creature::kNeckBone].parent);
  const float now = up(vexxed::Rotate(vexxed::Multiply(parent, vexxed::RestTurn(character.bones[before])), {0, 0, -1}));
  const float wanted = std::clamp(std::remainder(now - up(vexxed::vector_math::operator-(bend.to, from)), 2 * kPi), -kMost, kMost) + bend.more;
  neck += std::remainder(wanted - neck, 2 * kPi) * (1 - std::pow(kEachStep, passed * 60));
  const vexxed::Matrix bent = vexxed::BendAtRest(character, vexxed::Creature::kNeckBone, neck);
  for (std::size_t i = 0; i < 3; ++i)
    std::copy_n(bent[i].begin(), 3, own[i].begin());
}

// `turned`: from its model into the level
void TurnHead(const vexxed::Character& character, const vexxed::Creature::HeadTurn& head, const vexxed::Vector& from, const vexxed::Matrix& parent,
              const std::function<vexxed::Vector(const vexxed::Vector&)>& turned, float passed, float& down, float& aside, vexxed::Matrix& own) {
  constexpr float kPi = 3.14159265f, kEachStep = 0.9f; // of the way is left after a step
  const auto before = static_cast<std::size_t>(character.bones[head.bone].parent);
  const vexxed::Vector now = turned(vexxed::Rotate(vexxed::Multiply(parent, vexxed::RestTurn(character.bones[before])), {0, 0, -1}));
  const vexxed::Vector way = vexxed::vector_math::operator-(head.to, from);
  const auto rise = [](const vexxed::Vector& to) { return std::atan2(to[1], std::hypot(to[0], to[2])); };
  const auto side = [](const vexxed::Vector& to) { return std::atan2(to[0], to[2]); };
  const auto follow = [&](float& angle, float wanted, float most) {
    wanted = std::clamp(std::remainder(wanted, 2 * kPi), -most, most);
    angle += (wanted - angle) * (1 - std::pow(kEachStep, passed * 60));
  };
  follow(down, rise(now) - rise(way), head.mostUp);
  follow(aside, side(way) - side(now), head.mostAside);
  const vexxed::Matrix bent = vexxed::TurnAtRest(character, head.bone, down, aside, head.axis, head.ownsDown);
  for (std::size_t i = 0; i < 3; ++i)
    std::copy_n(bent[i].begin(), 3, own[i].begin());
}

// How the creatures look at this moment
void PoseCreatures(Scene& scene, float passed) {
  const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Animation);
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  for (std::size_t i = 0; i < shows.size(); ++i) {
    auto& show = shows[i];
    const vexxed::Creature& creature = all.Get(i);
    const auto* const clip = creature.CurrentClip();
    const auto& state = scene.reactions->Links().Get(show.object);
    // From another camera than his, they can be near although he is far away.
    const bool isFar = !scene.path && !scene.isFlying && vexxed::vector_math::Length(vexxed::vector_math::operator-(creature.position, scene.vexx->play.Get().position)) > static_cast<float>(g_graphics.moveDistance);
    if (!clip || !state.IsActive() || (isFar && !show.pose.empty()))
      continue;
    const bool isNew = clip != show.clip;
    if (isNew) {
      const bool isHit = creature.Mode() == vexxed::CreatureMode::Stunned || creature.Mode() == vexxed::CreatureMode::StunnedHigh;
      show.old = isHit ? std::vector<vexxed::Animation::Key>() : std::move(show.pose);
      show.blended = 0;
      show.transition = creature.Settings().transitions.Between(show.clip ? show.clip->mode : "", clip->mode);
      show.clip = clip;
    }
    const vexxed::Animation& animation = scene.otherAnimations.at(clip->file);
    const float time = std::min(creature.ClipTime(), animation.Length() * 0.9999f);
    show.pose = vexxed::TakePose(animation, std::clamp(creature.PoseTime(), 0.0f, animation.Length() * 0.9999f));
    // The class Creature moves it already.
    show.pose[0].move[0] = animation.keys[0].move[0];
    show.pose[0].move[2] = animation.keys[0].move[2];
    if (creature.Settings().flies)
      show.pose[0].move[1] = animation.keys[0].move[1];
    show.blended += passed;
    if (!show.transition.IsOver(show.blended) && !show.old.empty())
      show.pose = vexxed::BlendPoses(show.old, show.pose, show.transition.Amount(show.blended));
    auto& placed = scene.levelCharacters[show.character];
    auto& movement = scene.movements[show.character];
    // Where a point of its model is in the level
    const auto placeOf = [&](vexxed::Vector point) {
      for (std::size_t axis = 0; axis < 3; ++axis)
        point[axis] *= state.scale[axis];
      point[1] += creature.Settings().ground;
      return vexxed::vector_math::operator+(creature.position, creature.Turned(point));
    };
    const auto bend = creature.Neck();
    const auto head = scene.vexx->play.Get().health > 0 ? creature.HeadAim(scene.vexx->play.Get().position) : std::nullopt;
    if (!bend && !head)
      show.neck = show.headAside = 0;
    movement.bones = vexxed::PoseBones(placed.character, show.pose, [&](std::size_t bone, const vexxed::Matrix& parent, vexxed::Matrix& own) {
      if (bend && bone == vexxed::Creature::kNeckBone && placed.character.bones[bone].parent >= 0)
        BendNeck(placed.character, *bend, placeOf({parent[0][3], parent[1][3], parent[2][3]}), parent, passed, show.neck, own);
      if (head && bone == head->bone && placed.character.bones[bone].parent >= 0)
        TurnHead(placed.character, *head, placeOf({parent[0][3], parent[1][3], parent[2][3]}), parent, [&](const auto& way) { return creature.Turned(way); }, passed,
                 show.neck, show.headAside, own);
    });
    vexxed::MoveVertices(placed.character, movement.bones, placed.vertices); // TODO: its face
    if (const auto& parts = creature.Settings().parts; !parts.empty()) {
      std::vector<vexxed::Vector> places;
      for (const auto& part : parts) {
        vexxed::Vector place = part.bone < movement.bones.size() ? vexxed::PlaceOnBone(placed.character, movement.bones, part.bone, part.place) : vexxed::Vector{};
        for (std::size_t axis = 0; axis < 3; ++axis)
          place[axis] *= state.scale[axis];
        place[1] += creature.Settings().ground;
        places.push_back(place);
      }
      all.SetParts(i, std::move(places));
    }
    scene.reactions->Animate(show.character, clip->file, isNew ? 0 : show.before, std::max(time, 0.0001f));
    show.before = time;
  }
}

// CVexxCinemaAI, CVexxJumpingCinemaAI and CVexxYabuCinemaAI: he runs by himself, until he is there
void RunVexx(Scene& scene, vexxed::CameraControls& controls, float passed) {
  constexpr float kNear = 0.5f, kNearToStand = 0.2f, kStands = 18.5f, kCheckEvery = 0.25f, kLeastWay = 0.1f, kJumps = 0.2f;
  using namespace vexxed::vector_math;
  Scene::Run& run = *scene.vexxRuns;
  vexxed::Play& play = scene.vexx->play;
  vexxed::Vector way = run.goal - play.Get().position;
  way[1] = 0;
  controls = {};
  if (play.Get().IsDying() || (run.timeLeft > 0 && (run.timeLeft -= passed) <= 0))
    return scene.vexxRuns.reset();
  if (run.stood > 0 || Length(way) < (run.looksAt ? kNearToStand : kNear)) {
    if (!run.looksAt)
      return scene.vexxRuns.reset();
    const vexxed::Vector look = *run.looksAt - play.Get().position;
    play.Face(vexxed::vexx_body::YawOf(look));
    if ((run.stood += passed) > kStands)
      scene.vexxRuns.reset();
    return;
  }
  if (run.canJump && (run.sinceCheck += passed) > kCheckEvery) { // he jumps over what stops him, and out of a ledge
    const float left = Dot(way, way);
    const bool isStopped = play.Get().IsHanging() || (run.wayLeft >= 0 && std::fabs(run.wayLeft - left) < kLeastWay);
    controls.jump = isStopped;
    run.jumpsFor = isStopped ? kJumps : 0;
    run.sinceCheck = 0;
    run.wayLeft = left;
  }
  controls.jumpHeld = (run.jumpsFor -= passed) > 0;
  way = Direction(way, {});
  const vexxed::Vector ahead = vexxed::vexx_body::ForwardOf(play.SteeringYaw());
  controls.forward = Dot(way, ahead);
  controls.right = Dot(way, {-ahead[2], 0, ahead[0]});
}

// The links of Vexx that belong to his modes make the wings, fix them to him, and take them away. They do what he does.
// With the cheat he has them too. In the original he flies without.
void MoveWings(Scene& scene) {
  constexpr char kWings[] = "data\\actors\\jinx\\powerups\\glidepowerup\\glidepowerup.atr";
  if (!scene.vexxEffects || !scene.reactions)
    return;
  auto& wings = scene.vexx->wings;
  auto& reactions = *scene.reactions;
  const vexxed::Vexx& vexx = scene.vexx->play.Get();
  const auto place = VexxEffectHost::PlaceNamed(scene, "GlideMount");
  const bool hasWings = vexx.IsFlying() || vexx.power == vexxed::Vexx::Power::Glide || vexx.action == vexxed::Vexx::Action::GetGlide;
  if (hasWings && wings == vexxed::LevelLinks::kNone)
    wings = reactions.Spawn(kWings, vexx.position);
  if (wings == vexxed::LevelLinks::kNone || !place)
    return;
  if (!hasWings) {
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::Name;
    trigger.name = "RemoveGlidePowerup";
    reactions.Tell(wings, trigger);
    wings = vexxed::LevelLinks::kNone;
    return;
  }
  reactions.MoveCreature(wings, {(*place)[0][3], (*place)[1][3], (*place)[2][3]}, vexxed::DegreesOf(*place), 1, false);
  const std::string_view mode = vexx.IsFlying() ? "glide" : vexx.IsGliding() ? vexxed::ModeName(vexx.action) : "idle";
  if (!vexxed::SameName(reactions.Links().Get(wings).mode, mode))
    reactions.SetCreatureMode(wings, mode);
}

void LetClawsBurn(Scene& scene, bool burn) {
  auto values = scene.reactions->Links().Saved();
  values[{kGameValues, kClawsBurn}] = burn ? 1 : 0;
  scene.reactions->ShareSaved(values);
}

// AttemptToHandleMightyGauntlets. The other thing that it can do, a great blast, never happens in the original: nothing sets the value that it asks for.
void PressClaws(Scene& scene) {
  if (!scene.reactions || scene.vexx->play.IsFlying())
    return;
  const auto& links = scene.reactions->Links();
  if (links.Saved(kGameValues, kClawsBurn) != 0)
    LetClawsBurn(scene, false);
  else if (links.Saved(kGameValues, kPower) >= links.Saved(kGameValues, kMostPower))
    scene.vexx->play.Ignite();
}

// The balls that he throws, and the power that all this costs. After Play::Update
void UpdateClawFire(Scene& scene, float passed) {
  if (!scene.reactions)
    return;
  using Action = vexxed::Vexx::Action;
  using vexxed::ClawFire;
  constexpr std::uint32_t kUsual = 32; // creatures, but not bosses
  ClawFire& fire = scene.vexx->fire;
  const vexxed::Play& play = scene.vexx->play;
  auto& reactions = *scene.reactions;
  auto& links = reactions.Links();
  std::vector<ClawFire::Target> targets;
  if (scene.creatures)
    for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i) {
      const vexxed::Creature& creature = scene.creatures->all.Get(i);
      const std::size_t object = scene.creatures->shows[i].object;
      if (!creature.IsHarmless() && !creature.IsHidden() && links.Get(object).IsActive() && (scene.links->objects[object].type->kinds & kUsual) != 0)
        targets.push_back({i, creature.position, creature.Middle(), creature.Settings().radius});
    }
  for (const auto& [from, to, onGround] : play.Changes()) {
    if (from == Action::Ignite && !play.Get().IsDying()) { // IgniteGauntletsExit: also if something disturbs him
      fire.Light();
      LetClawsBurn(scene, true);
    }
    // Out of a dive he only makes the movement.
    const bool throws = to == Action::ThrowFire || (to == Action::ThrowFireInAir && from != Action::Dive);
    const int power = links.Saved(kGameValues, kPower);
    if (throws && fire.Throw(power, play.Get().position, play.Get().yaw, targets)) {
      links.SetSaved(kGameValues, kPower, power - ClawFire::kCost);
      fire.Balls().back().object = reactions.Spawn(vexxed::LinkedLevel::kClawFire, fire.Balls().back().position);
    }
  }
  if (links.Saved(kGameValues, kClawsBurn) != 0 && !g_cheats.infinitePower) {
    const int left = fire.Burn(links.Saved(kGameValues, kPower), passed);
    links.SetSaved(kGameValues, kPower, left);
    if (left == 0)
      LetClawsBurn(scene, false);
  }
  const auto move = [&](const ClawFire::Ball& ball) {
    if (ball.object != vexxed::LevelLinks::kNone)
      reactions.MoveCreature(ball.object, ball.position, {}, 1, false);
  };
  for (const auto& [ball, creature, isOver] : fire.Update(passed, scene.solids, targets)) {
    move(ball);
    if (isOver || ball.object == vexxed::LevelLinks::kNone)
      continue; // its own links remove it
    vexxed::LinkTrigger trigger; // they make the explosion, too
    trigger.kind = vexxed::CauseKind::Collided;
    reactions.Tell(ball.object, trigger);
    if (creature != ClawFire::kNone)
      scene.creatures->all.Burn(creature, ClawFire::kDamage);
  }
  for (const auto& ball : fire.Balls())
    move(ball);
}

// Like the wings, his links make the fire on his claws. It goes out by itself when the saved value changes.
void MoveClawFlames(Scene& scene) {
  constexpr char kFlames[] = "data\\actors\\jinx\\powerups\\gauntletcharged\\gauntletcharged.atr";
  constexpr const char* kPoints[] = {"middle_hand_L", "middle_hand_R"};
  if (!scene.vexxEffects || !scene.reactions)
    return;
  auto& reactions = *scene.reactions;
  const bool burn = scene.vexx->play.Get().action == vexxed::Vexx::Action::Ignite || reactions.Links().Saved(kGameValues, kClawsBurn) != 0;
  for (std::size_t i = 0; i < scene.vexx->burning.size(); ++i) {
    std::size_t& flames = scene.vexx->burning[i];
    const auto place = VexxEffectHost::PlaceNamed(scene, kPoints[i]);
    if (!burn)
      flames = vexxed::LevelLinks::kNone;
    if (!burn || !place)
      continue;
    const vexxed::Vector position = {(*place)[0][3], (*place)[1][3], (*place)[2][3]};
    if (flames == vexxed::LevelLinks::kNone)
      flames = reactions.Spawn(kFlames, position);
    if (flames != vexxed::LevelLinks::kNone)
      reactions.MoveCreature(flames, position, vexxed::DegreesOf(*place), 1, false);
  }
}

// `passed`: seconds since the last frame
void MoveVexx(Scene& scene, const vexxed::CameraControls& controls, float passed) {
  auto& [settings, animations, animator, posture, face, faceClips, number, play, isSwallowed, looks, look, wings, fire, burning] = *scene.vexx;
  if (controls.reset)
    play.Restart();
  if (scene.creatures) {
    const auto& all = scene.creatures->all;
    play.Hold(all.IsAnyHolding());
    play.HoldInHands(all.HasAnyPunched());
    play.Stop(all.IsAnyStopping());
    std::vector<vexxed::Vector> targets;
    for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i)
      if (all.Get(i).IsStunned() && !all.Get(i).IsGone())
        targets.push_back(all.Get(i).position);
    play.SetTargets(std::move(targets));
  }
  if (controls.claws && play.May(vexxed::Play::Deed::Claws))
    PressClaws(scene);
  play.SetBurning(scene.reactions && scene.reactions->Links().Saved(kGameValues, kClawsBurn) != 0);
  if (controls.look && scene.PlayerMovesVexx() && !scene.smallGame)
    play.ToggleLook();
  if (controls.goBehind && scene.PlayerMovesVexx())
    play.TurnCameraBehind();
  const bool lifts = !play.IsLooking() && controls.attack && scene.reactions && scene.PlayerMovesVexx() && play.Get().CanLift() && scene.reactions->Lift(play.Get().position, play.Get().yaw);
  if (lifts)
    play.Lift();
  const bool uses = lifts || (controls.attack && scene.reactions && scene.PlayerMovesVexx() && play.Get().CanUse() && scene.reactions->Use(play.Get().position, play.Get().Forward()));
  // Keys are pressed fully or not at all. This is a speed between walking and jogging.
  const float strength = controls.slowly && !play.IsFlying() ? 0.75f : 1;
  // Two keys at once are not more than one.
  const float length = std::max(std::hypot(controls.right, controls.forward), 1.0f) / strength;
  if (g_cheats.infinitePower && scene.reactions) {
    auto& links = scene.reactions->Links();
    if (const int most = links.Saved(kGameValues, kMostPower); most > 0)
      links.SetSaved(kGameValues, kPower, most);
  }
  play.SetInvincible(g_cheats.godMode);
  if (g_cheats.flyMode && controls.flyToggle && scene.PlayerMovesVexx())
    g_cheats.flyNow = !g_cheats.flyNow;
  if (play.IsFlying() != g_cheats.flyNow) {
    play.SetFlying(g_cheats.flyNow);
    g_cheats.flyNow = play.IsFlying();
    if (g_cheats.flyNow && scene.reactions && scene.reactions->Links().Saved(kGameValues, kClawsBurn) != 0) // FlySetup
      LetClawsBurn(scene, false);
  }
  {
    const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Movement);
    play.SetPushes([&](const vexxed::Vector& place) { return scene.reactions ? scene.reactions->Links().PushAt(place) : vexxed::RegionPush{}; });
    play.Update(settings, scene.solids, {controls.right / length, controls.forward / length, controls.jump, controls.jumpHeld,
                controls.crouchHeld, controls.attack && !uses, controls.attackHeld && !uses, controls.swim, controls.flyUp, controls.flyFast, controls.flyByAxes},
                {controls.turnRight, controls.turnUp, controls.degreesRight, controls.degreesUp}, passed);
  }
  const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Animation);
  auto& placed = scene.levelCharacters[number];
  const auto& pose = animator.Update(animations, settings, play.Get(), passed * play.TimeScale());
  if (scene.sounds)
    scene.sounds->vexx.Update(play, animator, vexxed::VexxSounds::Output::To(scene.sounds->player));
  const auto interest = scene.reactions ? vexxed::FindInterest(scene.reactions->Interests(), play.Get().position, play.Get().yaw, scene.solids) : std::nullopt;
  posture.PointAt(fire.Aim(play.Get().position, play.Get().yaw));
  posture.Update(settings, play.Get(), animator.GetShown().clip, interest, passed * play.TimeScale());
  auto bones = posture.PoseBones(placed.character, pose, play.Place(), scene.solids);
  animator.HoldLedge(placed.character, play.Get(), play.Place(), bones);
  if (face) {
    const auto& [clip, before, now] = animator.GetShown();
    face->Update(faceClips[static_cast<std::size_t>(clip)], before, now, settings.Get(clip).length, passed);
  }
  const bool hasFace = face && (look.empty() || look == vexxed::CleanFileName(settings.model));
  vexxed::MoveVertices(placed.character, bones, placed.vertices, hasFace ? &*face : nullptr);
  if (scene.vexxEffects) {
    scene.vexxEffects->bones = std::move(bones);
    VexxEffectHost(scene).Update(passed);
    CarryBurden(scene, passed);
  }
  if (scene.vexxEffects)
    BlastGround(scene, passed);
  UpdateClawFire(scene, passed);
  UpdateGenerators(scene, passed);
  if (scene.creatures) {
    ChangeCreatures(scene);
    BearGoo(scene);
    BringBackCreatures(scene, passed);
    UpdateCreatures(scene, passed, controls.jumpHeld);
  }
  MoveWings(scene);
  MoveClawFlames(scene);
  placed.places.clear();
  if (!play.IsCameraInside())
    placed.places.push_back(play.Place());
}

// After MoveVexx: what it means for the saved values and the level if he has died, or has taken a heart
void UpdateLife(Scene& scene) {
  auto& play = scene.vexx->play;
  auto& links = scene.reactions->Links();
  play.SetLastLife(scene.hasGameOver && links.Saved(kGameValues, kLives) == 1);
  const bool hasDied = play.TakeDeath(), isDead = hasDied || play.Get().IsDying();
  // CPlayerObject::HandleDeath, at the start of his death. His links take his power, and set back what is neither saved nor lasting: the shards
  // and soul jars that he has, and which of them he has taken from the level.
  if (isDead && !std::exchange(scene.knowsDeath, true) && scene.vexxEffects) {
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::Died;
    scene.reactions->Tell(scene.vexxEffects->object, trigger);
  }
  scene.knowsDeath = isDead;
  if (hasDied) {
    const auto first = scene.firstValues ? scene.firstValues->find({kGameValues, kLives}) : vexxed::LevelLinks::SavedValues::const_iterator();
    const int lives = links.Saved(kGameValues, kLives), full = scene.firstValues && first != scene.firstValues->end() ? first->second : 5;
    scene.isGameOver = lives == 1 && scene.hasGameOver;
    links.SetSaved(kGameValues, kLives, lives > 1 ? lives - 1 : scene.isGameOver ? 0 : full);
    if (!scene.isGameOver)
      scene.door = Scene::Door{"", "", true}; // the same level again, or see Hub::LevelAfterDeath
  }
  links.SetSaved(kGameValues, kHealth, static_cast<int>(hasDied && !scene.isGameOver ? vexxed::Vexx::kMostHealth : play.Get().health));
  if (play.Get().action != vexxed::Vexx::Action::Celebrate && links.TakeSaveWish())
    scene.saving = Scene::Saving::Wanted;
}

// Saves the game with the game's own menu; without menus, only the running game knows the heart. The original then goes to the hub,
// so the links leave the picture black.
void KeepHeart(Scene& scene, vexxed::Menus* menus) {
  if (scene.saving == Scene::Saving::No || (menus && menus->IsOpen()))
    return;
  if (menus && std::exchange(scene.saving, Scene::Saving::Now) == Scene::Saving::Wanted)
    return menus->Open(kSaveMenu);
  scene.saving = Scene::Saving::No;
  if (!vexxed::Hub::AskWithHeart(scene.reactions->Links())) // the links of the heart ask too, if the menu could save
    return; // a power
  scene.reactions->LeaveHeart(scene.vexxEffects->object);
  scene.reactions->Links().LetVexxListen();
  if (scene.stage)
    scene.stage->RemoveBars();
  if (scene.shots)
    scene.shots.emplace(*scene.links); // the camera is as usual again
  scene.shakes = {};
  scene.flashes = {};
  scene.flashes.Start({{}, 1, 0, 0, 1});
}

// The ways to other levels that are no doors: the rifts, and what leads to the hub
void FindWay(Scene& scene) {
  auto& links = scene.reactions->Links();
  const bool goesToHub = scene.hub.Update(links, [&](const auto& values) { scene.reactions->ShareSaved(values); });
  scene.opening = scene.portals ? scene.portals->FindOpening(links, scene.vexx->play.Get().position) : std::nullopt;
  if (scene.door || scene.saving != Scene::Saving::No)
    return;
  if (goesToHub)
    scene.door = Scene::Door{vexxed::Hub::kLevel, ""};
  else if (const auto way = scene.portals ? scene.portals->Update(links, scene.vexx->play.Get().position) : std::nullopt)
    scene.door = Scene::Door{way->level, way->entrance};
}

vexxed::Matrix ToMatrix(const Mtx view);
void UpdateReactions(Scene& scene, float passed, const Mtx& view) {
  const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Movement);
  std::optional<vexxed::LevelReactions::Vexx> vexx;
  if (scene.vexx && scene.vexxEffects)
    vexx.emplace(vexxed::LevelReactions::Vexx{scene.vexx->play.Get(), scene.vexx->play.Place(), scene.vexxEffects->object,
                                               &scene.levelCharacters[scene.vexx->number].character, &scene.vexxEffects->bones, vexxed::Invert(ToMatrix(view)).value_or(vexxed::kNoChange)});
  scene.reactions->Update(passed, vexx ? &*vexx : nullptr, scene.sky.clock.Fraction());
  if (const auto day = scene.reactions->Links().TakeDay()) // Vexx turns a sundial
    scene.sky.clock.SetFraction(*day);
  if (scene.reactions->Carried() && vexx) {
    scene.vexx->play.Carry(*scene.reactions->Carried());
    for (auto& place : scene.levelCharacters[scene.vexx->number].places) // MoveVexx was before
      place = scene.vexx->play.Place();
  }
  if (scene.vexx && scene.reactions->Shoves().empty())
    scene.vexx->play.EndShove();
  for (const auto& [object, way] : scene.reactions->Shoves())
    if (scene.vexx->play.Shove(scene.solids, way) && scene.links->objects[object].crushes) // HandleBeingCrushed
      scene.vexx->play.Harm(scene.vexx->settings, scene.vexx->play.Get().position, 1, vexxed::HarmKind::Crushed, [] { return AnyNumber(0, 1); });
  // Where the camera is, or Vexx: GetListenerPosition in sounds_tail.cpp
  scene.reactions->UpdateSounds({vexx ? vexx->body.position : CameraPosition(view), {view[0][0], view[0][1], view[0][2]}});
}

void LoadSpots(vexxed::GameFiles& files, TextureCache& cache, Scene& scene) {
  vexxed::SpotShadows all(*scene.links);
  if (all.IsEmpty())
    return;
  std::string error;
  const auto data = files.Read(vexxed::SpotShadows::kModel, error);
  auto model = data ? vexxed::Model::Parse(*data, error) : std::nullopt;
  if (!model) {
    std::fprintf(stderr, "WARNING: The shadows of objects are missing: %s\n", error.c_str());
    return;
  }
  auto textures = LoadTextures(files, model->textureNames, cache);
  scene.spots = Scene::Spots{std::move(all), scene.level.size()};
  scene.level.push_back({std::move(*model), std::move(textures), {}});
}

// The game's lists of saved values
std::map<std::string, vexxed::SavedValueList> ReadSavedValueLists(vexxed::GameFiles& files) {
  std::map<std::string, vexxed::SavedValueList> lists;
  std::string error;
  for (const auto& [name, entry] : files.Names()) {
    if (!name.starts_with("data\\history\\") || !name.ends_with(".hst"))
      continue;
    if (const auto file = files.Read(name, error))
      lists.emplace(name, vexxed::ParseSavedValues(*file));
    else
      std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
  }
  return lists;
}

void UpdateHud(Scene& scene, float passed) {
  const auto& vexx = scene.vexx->play.Get();
  vexxed::HudValues values;
  values.hasMessage = scene.stage && scene.stage->HasMessage();
  if (scene.reactions) {
    const auto saved = [&](int item) { return scene.reactions->Links().Saved(kGameValues, item); };
    std::tie(values.hearts, values.jars, values.shards, values.lives) = std::tuple(saved(kHearts), saved(kJars), saved(kShards), saved(kLives));
  }
  if (scene.reactions) {
    // CPowerBar::Update. The points of a combo add up for as long as a creature cannot move because of his blows.
    auto& links = scene.reactions->Links();
    values.mostPower = links.Saved(kGameValues, kMostPower);
    const int collected = links.Saved(kGameValues, kNewPower);
    values.newPower = std::max(collected - std::exchange(scene.collectedPower, collected), 0);
    values.power = std::min(links.Saved(kGameValues, kPower) + values.newPower, values.mostPower);
    links.SetSaved(kGameValues, kPower, values.power);
    if (collected > 0 && CountStuns(scene, vexxed::LinkedLevel::kNone).creatures == 0) {
      links.SetSaved(kGameValues, kNewPower, 0);
      scene.collectedPower = 0;
    }
  }
  values.health = vexx.health;
  if (const auto air = vexx.AirLeft())
    values.air = {(*air)[0], (*air)[1]};
  values.isHidden = scene.stage && scene.stage->HasBars();
  scene.hud->Update(values, passed);
  scene.hud->Draw();

  for (const auto& [owner, name] : scene.countdowns.Update(passed)) {
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::Countdown;
    trigger.name = name;
    if (scene.reactions)
      scene.reactions->Tell(owner, trigger);
  }
  if (scene.countdowns.TakeTick() && scene.sounds && !scene.hasSilentClock)
    scene.sounds->player.Play(kTick);
  scene.hud->Draw(scene.countdowns.Get());
  scene.texts.Update(passed);
  scene.hud->Draw(scene.texts.Get());
  if (scene.smallGame)
    scene.hud->Draw(scene.smallGame->points);
}

// `characterObjects`: the numbers of the objects that look like each character
void FindPaintings(const std::vector<std::vector<std::size_t>>& characterObjects, Scene& scene) {
  for (std::size_t character = 0; character < characterObjects.size(); ++character) {
    if (characterObjects[character].size() != 1)
      continue;
    const auto& object = scene.links->objects[characterObjects[character][0]];
    if (!object.type->portal)
      continue;
    const auto number = [&](const char* name) {
      const vexxed::TextPart* const part = object.portal ? object.portal->Find(name) : nullptr;
      return part && std::isfinite(part->Number()) ? static_cast<float>(part->Number()) : 0;
    };
    if (const float wide = number("xfov"), high = number("yfov"); number("snapshot") != 0 && wide > 0 && high > 0 && wide < 170 && high < 170) {
      for (vexxed::Film& film : scene.levelCharacters[character].textures)
        film = vexxed::MakeLivePicture();
      scene.paintings.push_back({characterObjects[character][0], character, wide, high});
    }
  }
}

// `saved`: from the levels before; empty: a new game
// The water is only where there is ground below it.
void MakeWater(Scene& scene, std::size_t number, const vexxed::Level::Object::Water& settings) {
  vexxed::PlacedModel& model = scene.level[number];
  if (model.places.empty())
    return;
  const vexxed::Matrix& place = model.places[0];
  const auto size = [&](std::size_t axis) { return std::hypot(place[0][axis], place[1][axis], place[2][axis]); };
  const auto isWater = [&](const vexxed::Vector& middle) {
    const auto hit = scene.solids.FindHit(vexxed::Transform(place, middle), {0, -10000, 0}, 0);
    return hit && (hit->kinds & vexxed::CollisionMesh::Face::kClimbable) == 0;
  };
  std::minstd_rand random(static_cast<unsigned int>(number) + 1);
  scene.waters.push_back({number, vexxed::WaterSurface({settings.tesselation, settings.viscosity, settings.height}, size(0), size(2), isWater, random)});
  scene.waters.back().surface.Build(model.model);
}

bool LoadLevel(vexxed::GameFiles& files, const Options& options, const vexxed::LevelLinks::SavedValues& saved, Scene& scene, std::string& error) {
  const auto read = [&](const std::string& name, std::string& message) { return files.Read(name, message); };
  const auto level = vexxed::Level::Load(options.level, read, error, options.entrance);
  if (!level)
    return false;
  scene.links = vexxed::LinkedLevel::Load(options.level, read, error);
  if (!scene.links)
    std::fprintf(stderr, "WARNING: Nothing in the level reacts: %s\n", error.c_str());
  const auto shownLater = scene.links ? vexxed::LevelLinks::FindShownLater(*scene.links) : std::vector<bool>(level->laterObjects.size());
  const auto modeChanges = scene.links ? vexxed::LevelLinks::FindModeChanges(*scene.links) : std::vector<bool>();
  struct Group { // objects that look the same
    const vexxed::Level::Object* object;
    std::vector<vexxed::Matrix> places;
    std::vector<std::size_t> numbers;
  };
  std::vector<Group> groups; // the ground first
  std::map<std::tuple<std::string, std::string, std::size_t>, std::size_t> numbers;
  const auto add = [&](const vexxed::Level::Object& object, bool isLater) {
    if (object.isVexx && (options.inside || options.play)) // the camera is where his eyes are, or LoadVexx adds him
      return;
    const bool isCreature = options.play && scene.links && scene.links->objects[object.number].type->creature &&
                            vexxed::CreatureSettings::FindSpecies(scene.links->objects[object.number].type->code);
    const bool isAlone = isCreature || (object.number < modeChanges.size() && modeChanges[object.number] && !object.animation.empty());
    const auto [found, isNew] = numbers.try_emplace({object.model, object.animation, isAlone ? object.number : 0}, groups.size());
    if (isNew)
      groups.push_back({&object, {}, {}});
    if (!isLater)
      groups[found->second].places.push_back(object.place);
    groups[found->second].numbers.push_back(object.number);
    if (!isAlone || isCreature)
      return;
    for (const auto& mode : scene.links->objects[object.number].type->modes) {
      if (mode.animation.empty() || scene.otherAnimations.contains(mode.animation))
        continue;
      const auto file = files.Read(mode.animation, error);
      if (auto animation = file ? vexxed::Animation::Parse(*file, error) : std::nullopt)
        scene.otherAnimations.emplace(mode.animation, std::move(*animation));
    }
  };
  for (const auto& object : level->objects)
    add(object, false);
  for (const auto& object : level->laterObjects)
    if (scene.links && shownLater[object.number])
      add(object, true);
  const auto spares = scene.links && options.play ? scene.links->Spares() : std::vector<vexxed::Level::Object>();
  for (const auto& object : spares)
    add(object, true);
  std::vector<std::vector<std::size_t>> modelObjects, characterObjects; // the numbers of those in `scene`
  TextureCache cache;
  std::size_t objects = 0, characters = 0;
  std::vector<std::pair<std::size_t, vexxed::Level::Object::Water>> waters;
  for (Group& group : groups) {
    const std::string& name = group.object->model;
    const auto data = files.Read(name, error);
    if (data && vexxed::Model::HasSkeleton(*data)) {
      auto character = vexxed::Character::Parse(*data, error);
      if (!character) {
        std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
        continue;
      }
      characters += group.places.size();
      AddCharacter(files, *group.object, *data, std::move(*character), std::move(group.places), cache, scene);
      characterObjects.push_back(std::move(group.numbers));
      continue;
    }
    auto model = data ? vexxed::Model::Parse(*data, error) : std::nullopt;
    if (!model) {
      std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
      continue;
    }
    auto textures = LoadTextures(files, model->textureNames, cache);
    objects += group.places.size();
    if (group.object->water)
      waters.emplace_back(scene.level.size(), *group.object->water);
    scene.level.push_back({std::move(*model), std::move(textures), std::move(group.places)});
    // The ground is always the first object.
    if (group.object->number == 0 || (scene.links && scene.links->objects[group.object->number].type->isWorld))
      scene.level.back().lit = vexxed::LitKind::World;
    modelObjects.push_back(std::move(group.numbers));
  }
  if (scene.level.empty() && scene.levelCharacters.empty()) {
    error = "This level has nothing to show.";
    return false;
  }
  FindLevelBox(scene);
  const auto solids = LoadSolids(files, *level, [&](const vexxed::Level::Solid& solid) {
    return scene.links && (solid.isGhost ? vexxed::LevelLinks::FeelsTouch(scene.links->objects[solid.number]) : shownLater[solid.number]);
  }, scene.solids);
  for (const auto& [number, settings] : waters)
    MakeWater(scene, number, settings);
  ShowSolids(scene, options.collision);
  scene.start = level->start;
  scene.hasSilentClock = options.level.find("inside_ghost_ship") != std::string::npos; // CCountdownDisplay::Setup
  if (scene.links && !options.entrance.empty())
    if (const auto exit = vexxed::Portals::FindExit(*scene.links, options.entrance, scene.solids))
      scene.start = exit;
  if (options.from) {
    scene.start = options.from;
    scene.start->position[1] += vexxed::Vexx::kSole; // from his feet to his middle
  }
  if ((options.inside || options.play) && !scene.start) {
    error = "This level has no starting point, so it can only be shown from outside.";
    return false;
  }
  if (!scene.firstValues) { // the menus are not there, which know them otherwise
    static const vexxed::SavedGames kGames(ReadSavedValueLists(files), {});
    static const auto kFirstValues = kGames.FirstValues(), kPassingValues = kGames.PassingValues();
    scene.firstValues = &kFirstValues;
    scene.passingValues = &kPassingValues;
  }
  if (scene.links) {
    auto values = saved.empty() ? *scene.firstValues : saved;
    if (saved.empty())
      for (const auto& [key, value] : options.values)
        values[key] = value;
    if (options.play) {
      scene.hub.Prepare(options.level, values);
      scene.portals.emplace(*scene.links);
      scene.portals->TakeShapes(*scene.links, [&](const std::string& name) {
        std::string message;
        const auto data = files.Read(name, message);
        return data && vexxed::Model::IsModel(*data) ? vexxed::Model::Parse(*data, message) : std::nullopt;
      });
    }
    LoadReactions(files, cache, modelObjects, characterObjects, solids, values, scene);
    if (scene.reactions)
      scene.reactions->Links().SetLeftBehind(&g_leftBehind[vexxed::CleanFileName(options.level)]);
  }
  if (scene.links)
    FindPaintings(characterObjects, scene);
  LoadSky(files, options, *level, cache, scene);
  if (scene.reactions)
    LoadSpots(files, cache, scene);
  if (options.play && scene.links) {
    scene.solids.SetPoles(vexxed::FindPoles(*scene.links, read));
    if (scene.reactions) // links may have changed them already
      for (const vexxed::Pole pole : std::vector(scene.solids.Poles())) {
        const auto& state = scene.reactions->Links().Get(pole.object);
        scene.solids.MovePole(pole.object, state.place);
        scene.solids.SetPole(pole.object, state.IsActive());
      }
    auto water = vexxed::FindWater(*scene.links, read);
    if (scene.reactions)
      GiveShapes(scene.reactions->Links(), water);
    if (scene.reactions)
      scene.reactions->Links().SetWaterTest([&scene](const vexxed::Vector& place) { return scene.solids.FindWater(place) != nullptr; });
    scene.solids.SetWater(std::move(water));
  }
  if (options.play && !LoadVexx(files, cache, scene, error))
    return false;
  if (options.play) {
    LoadVexxEffects(files, cache, scene);
    LoadCreatures(files, cache, characterObjects, scene);
    if (scene.reactions)
      scene.generators.emplace(*scene.links);
    LoadSmallGame(files, cache, scene);
  }
  if (options.play && !options.isBackground) {
    if (scene.reactions && (scene.widgets = vexxed::MenuScreen::ForLevel(*scene.links, *scene.reactions, files)))
      scene.reactions->SetWidgets(&scene.widgets->ForLinks());
    if (scene.reactions) // those that he had when he left the level before
      scene.vexx->play.SetHealth(std::clamp(static_cast<float>(scene.reactions->Links().Saved(kGameValues, kHealth)), 1.0f, vexxed::Vexx::kMostHealth));
    if (!(scene.hud = vexxed::Hud::Load(files, error)))
      std::fprintf(stderr, "WARNING: The health is not shown: %s\n", error.c_str());
    if (scene.links)
      scene.shots.emplace(*scene.links);
    if (scene.reactions && !(scene.stage = vexxed::Stage::Load(files, vexxed::LevelLinks::FindTextFiles(*scene.links), scene.reactions->Links().Language(), error)))
      std::fprintf(stderr, "WARNING: The texts of scenes are missing: %s\n", error.c_str());
    if (scene.stage && options.noBars)
      scene.stage->HideBars();
  }
  std::printf("Level: %zu objects with %zu different models, %zu characters of %zu kinds. Not shown: %zu hidden objects\n",
              objects, scene.level.size(), characters, scene.levelCharacters.size(), level->hidden);
  return true;
}

// Finds the sound of the option --sound, or the music of the level when Vexx plays in it.
bool LoadSounds(vexxed::GameFiles& files, std::shared_ptr<vexxed::GameDisc> disc, const Options& options, Scene& scene, std::string& error) {
  auto soundFiles = vexxed::SoundFiles::Open(files.Main(), error);
  if (!soundFiles)
    return false;
  auto sounds = std::make_unique<Scene::Sounds>(std::move(disc), std::move(*soundFiles));
  sounds->player.SetLanguage(scene.language);
  if (!options.sound.empty()) {
    const auto& names = sounds->files.Names();
    const auto found = names.find(options.sound);
    const bool isNumber = options.sound.find_first_not_of("0123456789") == std::string::npos;
    const long number = found != names.end() ? found->second : isNumber ? std::strtol(options.sound.c_str(), nullptr, 10) : -1;
    if (number < 0 || number > 9999999 || !sounds->files.Has(static_cast<int>(number))) {
      error = "The game has no sound " + options.sound;
      return false;
    }
    sounds->first = static_cast<int>(number);
  } else if (options.HasMusic()) {
    sounds->player.Load(kTick);
    sounds->first = vexxed::FindLevelMusic(
        options.level, [&](const std::string& name, std::string& message) { return files.Read(name, message); },
        [&](int number) { return sounds->files.ReadInfo(number, error); }, false);
    if (!sounds->first)
      std::printf("Music: this level does not start any by itself\n");
  }
  if (scene.vexx) {
    for (const int number : vexxed::VexxSounds::Numbers(scene.vexx->settings))
      sounds->player.Load(number);
  }
  if (scene.reactions && options.sound.empty()) {
    for (const int number : scene.reactions->SoundNumbers()) {
      if (sounds->player.CategoryOf(number) != vexxed::SoundInfo::Category::Music)
        sounds->player.Load(number);
    }
    if (scene.menus)
      sounds->level.PlayMusic();
    sounds->level.SetGround([&scene](std::size_t object) -> std::optional<std::uint32_t> {
      if (scene.creatures)
        for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i)
          if (scene.creatures->shows[i].object == object) {
            const vexxed::Creature& creature = scene.creatures->all.Get(i);
            return creature.onGround ? std::optional(creature.groundTypes) : std::nullopt;
          }
      return 0;
    });
    scene.reactions->SetSounds(&sounds->level);
  }
  scene.sounds = std::move(sounds);
  return true;
}

bool LoadPicture(vexxed::GameFiles& files, const Options& options, const vexxed::LevelLinks::SavedValues& saved, Scene& scene, std::string& error) {
  if (!options.model.empty())
    return LoadModel(files, options, scene, error);
  if (!options.effect.empty())
    return LoadEffect(files, options, scene, error);
  if (!options.level.empty())
    return LoadLevel(files, options, saved, scene, error);
  if (!options.text.empty())
    return LoadText(files, options, scene, error);
  scene.picture = LoadTexture(files, options.texture.empty() ? kSplashScreen : options.texture, error);
  return scene.picture.has_value();
}

bool LoadMovie(const Options& options, std::shared_ptr<vexxed::GameDisc> disc, Scene& scene, std::string& error) {
  auto movie = std::make_unique<Scene::Movie>();
  movie->disc = std::move(disc);
  movie->player = vexxed::OpenMovie(*movie->disc, options.movie, options.language.value_or(vexxed::Language::English), options.HasSound() ? &movie->mixer : nullptr, 1, error,
                                    options.time);
  if (!movie->player)
    return false;
  scene.movie = std::move(movie);
  return true;
}

std::filesystem::path SaveFolder(const Options& options);

void AttachMods(const Options& options, vexxed::GameFiles& files, bool log) {
  if (options.noMods || options.benchmark)
    return;
  if (const std::filesystem::path folder = SaveFolder(options); !folder.empty()) {
    for (const vexxed::ModInfo& mod : vexxed::DiscoverMods(folder.parent_path() / "mods")) {
      files.AddModFolder(mod.root);
      if (log)
        std::printf("Loaded mod: %s (%s)\n", mod.name.c_str(), mod.root.string().c_str());
    }
  }
  for (const std::string& path : options.mods) {
    const vexxed::ModInfo mod = vexxed::ReadModInfo(path);
    if (!mod.enabled)
      continue;
    files.AddModFolder(mod.root);
    if (log)
      std::printf("Loaded mod: %s (%s)\n", mod.name.c_str(), mod.root.string().c_str());
  }
}

// `saved`: from the levels before
bool LoadScene(const Options& options, const vexxed::LevelLinks::SavedValues& saved, Scene& scene, std::string& error) {
  auto disc = OpenDisc(options.disc, error);
  if (disc && !options.movie.empty())
    return LoadMovie(options, std::move(disc), scene, error);
  auto archive = disc ? disc->OpenArchive(error) : std::nullopt;
  if (!archive)
    return false;
  vexxed::GameFiles files(std::move(*archive));
  static bool loggedMods = false;
  AttachMods(options, files, !loggedMods);
  loggedMods = true;
  if (!LoadPicture(files, options, saved, scene, error))
    return false;
  if (!options.HasSound() || (options.sound.empty() && !options.HasMusic() && !scene.menus) || LoadSounds(files, std::move(disc), options, scene, error))
    return true;
  if (!options.sound.empty())
    return false;
  std::fprintf(stderr, "WARNING: There is no sound: %s\n", error.c_str()); // the level can be played without it
  return true;
}

float LevelSize(const Scene& scene) {
  float size = 0;
  for (std::size_t i = 0; i < 3; ++i)
    size = std::max(size, scene.levelHigh[i] - scene.levelLow[i]);
  return size;
}

float FarthestView(const Scene& scene) { return std::max(LevelSize(scene) * 8, 2000.0f); }

void SetUpMenuCamera(const Scene& scene, Mtx view);

// The camera turns slowly by itself until the player moves it. `passed`: seconds since the last frame.
void SetUpLevelCamera(const Options& options, Scene& scene, float degrees, const vexxed::CameraControls& controls,
                      float passed, Mtx view) {
  if (controls.reset)
    scene.flying.reset();
  if (!scene.flying) {
    std::optional<vexxed::FlyingCamera> camera;
    if (options.inside) {
      constexpr float kEyes = 1.5f; // a little higher than Vexx
      const auto& [x, y, z] = scene.start->position;
      camera = vexxed::FlyingCamera{{x, y + kEyes, z}, scene.start->degrees + 180 + degrees};
    } else {
      vexxed::SetUpCamera(scene.levelLow, scene.levelHigh, degrees, view, 10);
      if (!controls.IsActive())
        return;
      vexxed::Matrix matrix;
      for (std::size_t row = 0; row < 3; ++row)
        std::copy_n(view[row], 4, matrix[row].data());
      camera = vexxed::FlyingCamera::FromView(matrix, std::max(LevelSize(scene) / 6, 10.0f));
    }
    if (controls.IsActive())
      scene.flying = camera;
    else
      vexxed::SetUpInnerCamera(camera->View(), FarthestView(scene), view);
  }
  if (scene.flying) {
    constexpr float kRadius = 0.3f; // that of Vexx's head; also farther than the nearest thing the camera shows
    const auto before = scene.flying->eye;
    scene.flying->Move(controls, passed);
    if (scene.wallsStopCamera) {
      const auto& after = scene.flying->eye;
      scene.flying->eye = scene.solids.Slide(before, {after[0] - before[0], after[1] - before[1], after[2] - before[2]}, kRadius);
    }
    vexxed::SetUpInnerCamera(scene.flying->View(), FarthestView(scene), view);
  }
}

// autospawnadministrator.atr: "LetterBoxOn" and "LetterBoxOff". The bars take the controller away from Vexx.
void FollowBars(Scene& scene, bool hasBars) {
  constexpr float kUntilListens = 0.5f;
  scene.vexx->play.LetTwitch(!hasBars);
  scene.listensIn = hasBars ? 0 : kUntilListens;
  if (hasBars && scene.reactions)
    scene.reactions->Links().LetVexxListen(false);
}

// The camera, texts and buttons of scenes, after the links. `view`: changed if a scene has the camera
// `real` is the time for the player, who reads the texts at the usual speed when the level is slow.
void UpdateStage(Scene& scene, const vexxed::CameraControls& controls, float passed, float real, Mtx view) {
  using namespace vexxed;
  const vexxed::Vexx& body = scene.vexx->play.Get();
  if (scene.stage) {
    namespace Button = MenuButton;
    const std::uint32_t pressed = controls.menu & ~scene.heldButtons;
    const int choice = (pressed & Button::kY) != 0 ? 1 : (pressed & Button::kX) != 0 ? 2 : (pressed & Button::kA) != 0 ? 3 : (pressed & Button::kB) != 0 ? 4 : 0;
    const bool hadController = scene.stage->HasController();
    if (scene.reactions) {
      const int world = scene.reactions->Links().Saved(kGameValues, kWorld);
      scene.stage->SetWorld(world);
      scene.vexx->play.SetWorld(world);
    }
    if (const bool hasBars = scene.stage->WantsBars(); std::exchange(scene.hadBars, hasBars) != hasBars)
      FollowBars(scene, hasBars);
    if (scene.listensIn > 0 && (scene.listensIn -= passed) <= 0 && scene.reactions)
      scene.reactions->Links().LetVexxListen();
    for (const Messages::Told& told : scene.stage->Update(real, {(controls.menu & Button::kA) != 0, (pressed & Button::kA) != 0, choice})) {
      LinkTrigger trigger;
      trigger.kind = CauseKind::Message;
      trigger.number = told.answer;
      if (told.object)
        scene.reactions->Tell(*told.object, trigger);
      else
        scene.reactions->TellAll(trigger);
    }
    if (hadController && !scene.stage->HasController() && !scene.stage->WantsBars())
      scene.reactions->Links().LetVexxListen(); // also if a scene had taken the controller away before the text
  }
  scene.heldButtons = controls.menu;
  scene.vexx->isSwallowed = scene.vexx->isSwallowed && scene.vexx->play.Get().IsDying();
  if (scene.HidesVexx() || scene.vexx->isSwallowed)
    scene.levelCharacters[scene.vexx->number].places.clear();
  if (!scene.shots)
    return;
  using namespace vector_math;
  const Matrix usual = scene.vexx->play.View();
  const Vector ahead{-usual[2][0], -usual[2][1], -usual[2][2]};
  const Vector eye = FlyingCamera::FromView(usual, 1).eye;
  const CameraShots::Shot own{eye, eye + ahead * Length(body.position - eye), 0, static_cast<float>(g_graphics.fieldOfView)};
  const Vector followed = scene.cameraFocus ? scene.reactions->Links().Get(*scene.cameraFocus).position : body.position;
  auto shot = scene.shots->Update(scene.time.ForCameras(), scene.reactions->Links(), own, {followed, &scene.solids});
  if (const auto end = scene.shots->TakeEnd())
    scene.vexx->play.Camera().GoOnFrom(*end);
  PrepareCamera(scene);
  if (scene.cameraFocus)
    scene.vexx->play.SetFocus(scene.reactions->Links().Get(*scene.cameraFocus).position);
  if (scene.steeringObject) {
    const vexxed::Matrix& place = scene.reactions->Links().Get(*scene.steeringObject).place;
    scene.vexx->play.SetSceneYaw(std::atan2(-place[0][2], -place[2][2])); // cameras look the other way than Vexx
  } else {
    scene.vexx->play.SetSceneYaw(shot ? std::optional(std::atan2(shot->eye[0] - shot->lookAt[0], shot->eye[2] - shot->lookAt[2])) : std::nullopt);
  }
  if (!scene.shakes.IsEmpty()) {
    if (!shot)
      shot = own;
    const Matrix now = shot->View();
    const auto [right, up] = scene.shakes.Update(passed, shot->eye, AnyNumber);
    const float strength = static_cast<float>(g_graphics.shake) / 100;
    shot->lookAt = shot->lookAt + (Vector{now[0][0], now[0][1], now[0][2]} * right + Vector{now[1][0], now[1][1], now[1][2]} * up) * strength;
  }
  if (shot)
    SetUpInnerCamera(shot->View(), FarthestView(scene), view, shot->fieldOfView);
}

// Vexx's own shadow, and the spots below others
void DrawShadows(Scene& scene, const Mtx view) {
  vexxed::HideShadow();
  if (!scene.reactions || scene.showsSolids)
    return;
  vexxed::Matrix place = vexxed::kNoChange;
  if (scene.vexx)
    place = scene.vexx->play.Place();
  const vexxed::Vector middle = vexxed::Transform(place, {0, vexxed::Vexx::kSole, 0});
  if (scene.spots) {
    std::optional<vexxed::SpotShadows::Vexx> vexx;
    if (scene.vexx && scene.vexxEffects)
      vexx = {scene.vexxEffects->object, middle};
    vexxed::PlacedModel& model = scene.level[scene.spots->model];
    model.places.clear();
    model.opacities.clear();
    for (const auto& spot : scene.spots->all.Find(scene.reactions->Links(), scene.solids, CameraPosition(view), vexx)) {
      model.places.push_back(spot.place);
      model.opacities.push_back(spot.opacity);
    }
  }
  if (!scene.vexx || scene.HidesVexx())
    return;
  const vexxed::PlacedCharacter& shown = scene.levelCharacters[scene.vexx->number];
  const auto& [low, high] = std::tie(shown.character.low, shown.character.high);
  const float size = std::max({high[0] - low[0], high[1] - low[1], high[2] - low[2]});
  if (scene.vexx->play.Get().IsClimbing()) // the light is behind him, so that the shadow is on the wall
    vexxed::DrawShadow(shown, vexxed::AimShadow(vexxed::Transform(place, {0, 20, 500}), middle, size, true), view);
  else if (const auto light = scene.reactions->Links().Lights().ShadowSource(middle))
    vexxed::DrawShadow(shown, vexxed::AimShadow(*light, middle, size), view);
}

vexxed::Matrix ToMatrix(const Mtx view) {
  vexxed::Matrix out;
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(view[row], 4, out[row].data());
  return out;
}

// CMiniGameReferee::RenderTextOverActor: where the points of each player are on the screen. While the camera of the level is set
void PlacePoints(Scene& scene, const Mtx view) {
  auto& points = scene.smallGame->points;
  const vexxed::MiniGame& game = scene.smallGame->Rules();
  points.clear();
  if (!game.ShowsPoints())
    return;
  constexpr float kAbove = 1.25f, kNearest = 0.5f;
  std::array<f32, 7> projection;
  GXGetProjectionv(projection.data());
  const vexxed::Matrix camera = ToMatrix(view);
  const auto add = [&](const vexxed::MiniGame::Player& player, const vexxed::Vector& position) {
    const vexxed::Vector seen = vexxed::Transform(camera, {position[0], position[1] + kAbove, position[2]});
    if (player.outFor >= 0 || seen[2] > -kNearest)
      return;
    const float middle = vexxed::kScreenWidth / 2;
    points.push_back({player.points, middle + projection[1] * seen[0] / -seen[2] * (middle + vexxed::SideWidth()),
                      vexxed::kScreenHeight / 2 * (1 - projection[3] * seen[1] / -seen[2])});
  };
  add(game.Points(), scene.vexx->play.Get().position);
  for (std::size_t i = 0; i < game.CountShadows(); ++i)
    add(game.GetShadow(i), game.GetShadow(i).body.position);
}

// What the paintings show, before the level is drawn. The usual camera must be set up again after it.
bool DrawPaintings(Scene& scene, const vexxed::Matrix& camera, float seconds) {
  constexpr float kFar = 60; // from here on it is too small to see anything in it
  bool any = false;
  for (const auto& [object, character, wide, high] : scene.paintings) {
    const auto& links = scene.reactions->Links();
    const auto& state = links.Get(object);
    const std::size_t from = state.isOn && state.IsDrawn() ? links.FingerOf(object) : vexxed::LinkedLevel::kNone;
    const vexxed::Vector place = vexxed::Transform(camera, state.position);
    if (from == vexxed::LinkedLevel::kNone || place[2] > 0 || place[2] < -kFar)
      continue;
    constexpr vexxed::Matrix kTurn{{{-1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, -1, 0}}}; // cameras look the other way than Vexx
    const auto eye = vexxed::Invert(vexxed::Multiply(links.Get(from).place, kTurn));
    if (!eye)
      continue;
    Mtx view;
    vexxed::BeginLivePicture(*eye, wide, high, view);
    vexxed::SetFog(vexxed::LevelFog());
    vexxed::UseFog(vexxed::FogUse::None);
    vexxed::HideShadow();
    vexxed::SetLights(links.Lights(), view);
    auto& painting = scene.levelCharacters[character];
    auto places = std::exchange(painting.places, {});
    vexxed::DrawModels(scene.level, scene.levelCharacters, view, seconds);
    painting.places = std::move(places);
    if (scene.effects)
      scene.effects->Draw(view, seconds, false);
    vexxed::EndLivePicture(painting.textures);
    any = true;
  }
  return any;
}

// Before the level itself, but after its shadows
void DrawBehind(Scene& scene, Mtx view, float seconds) {
  if (!scene.opening || !scene.behind || !scene.behind->scene || !scene.behind->through)
    return;
  if (scene.cameFrom) // the camera is still behind the rift, which can only be looked through from the front
    return;
  std::array<f32, 7> projection;
  GXGetProjectionv(projection.data());
  const float fieldOfView = 2 * std::atan(1 / projection[3]) * (180 / 3.14159265f);
  const vexxed::Matrix camera = ToMatrix(view);
  // The same where he begins in front of a rift: the camera has no room but behind its surface.
  using namespace vexxed::vector_math;
  const vexxed::Vector& corner = scene.opening->corners[0];
  const vexxed::Vector seen = vexxed::Transform(camera, corner);
  if (Dot(vexxed::Transform(camera, corner + scene.opening->front) - seen, seen) >= 0)
    return;
  Scene& other = *scene.behind->scene;
  vexxed::RiftView rift;
  Mtx there;
  if (!rift.Begin(scene.opening->corners, *scene.behind->through, camera, FarthestView(other), fieldOfView, there))
    return;
  MoveCharacters(other, seconds);
  vexxed::SetFog(other.reactions ? other.reactions->Links().Fog() : vexxed::LevelFog());
  if (other.reactions)
    vexxed::SetLights(other.reactions->Links().Lights(), there);
  DrawSky(other.sky, there, 0);
  vexxed::UseFog(vexxed::FogUse::Usual);
  if (other.vexx)
    other.levelCharacters[other.vexx->number].places.clear(); // he is still here
  if (std::exchange(scene.behind->isNew, false)) { // prepares all materials, but in a corner of the screen
    std::array<u32, 4> scissor;
    GXGetScissor(&scissor[0], &scissor[1], &scissor[2], &scissor[3]);
    GXSetScissor(0, 0, 1, 1);
    vexxed::DrawModels(other.level, other.levelCharacters, there, seconds, true);
    GXSetScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
  }
  scene.behind->cut.Swap(other.level);
  vexxed::DrawModels(other.level, other.levelCharacters, there, seconds);
  scene.behind->cut.Swap(other.level);
  vexxed::UseFog(vexxed::FogUse::None);
  rift.End(FarthestView(scene));
  vexxed::SetUpInnerCamera(camera, FarthestView(scene), view, fieldOfView);
}

// The level from which he has come, around the picture of this one. It stands still.
void DrawLeft(Scene& scene, Mtx view, float seconds) {
  using namespace vexxed::vector_math;
  std::array<f32, 7> projection;
  GXGetProjectionv(projection.data());
  const float fieldOfView = 2 * std::atan(1 / projection[3]) * (180 / 3.14159265f);
  auto& [other, opening, through, cut] = *scene.left;
  const vexxed::Matrix here = ToMatrix(view), camera = vexxed::Multiply(here, through);
  std::vector<vexxed::Vector> corners = opening.corners;
  for (vexxed::Vector& corner : corners)
    corner = vexxed::Transform(camera, corner);
  // So near, the opening is all around the picture, but its surface would be cut off by what the camera leaves out.
  constexpr float kNearest = 0.4f;
  if (std::fabs(Dot(Direction(Cross(corners[1] - corners[0], corners[2] - corners[0]), {0, 0, 1}), corners[0])) < kNearest)
    return;
  vexxed::KeepOpening(corners, FarthestView(*other), fieldOfView);
  Mtx there;
  vexxed::SetUpInnerCamera(camera, FarthestView(*other), there, fieldOfView);
  vexxed::HideShadow();
  if (other->reactions) {
    vexxed::SetFog(other->reactions->Links().Fog());
    vexxed::SetLights(other->reactions->Links().Lights(), there);
  }
  vexxed::UseFog(vexxed::FogUse::Usual);
  if (other->vexx)
    other->levelCharacters[other->vexx->number].places.clear(); // he is here
  cut.Swap(other->level);
  vexxed::DrawModels(other->level, other->levelCharacters, there, other->seconds);
  cut.Swap(other->level);
  if (other->effects)
    other->effects->Draw(there, seconds, false);
  vexxed::UseFog(vexxed::FogUse::None);
  vexxed::SetUpInnerCamera(here, FarthestView(scene), view, fieldOfView);
}

// Vexx and the creatures flash after a hit.
void ShowHits(Scene& scene, float passed) {
  auto& [looks, vexxFlash, flashes] = scene.hits;
  if (scene.vexx && vexxFlash.Update(passed, scene.vexx->play.Get().UnhurtableFor(), scene.vexx->settings.unhurtableTime))
    looks.Show(scene.levelCharacters, scene.vexx->number, vexxed::HitLooks::Who::Vexx);
  if (!scene.creatures)
    return;
  const auto& [all, shows, things, later, becoming] = *scene.creatures;
  flashes.resize(shows.size());
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (flashes[i].Update(passed, all.Get(i).health))
      looks.Show(scene.levelCharacters, shows[i].character, vexxed::HitLooks::Who::Creature);
}

void DrawScene(const Options& options, Scene& scene, long frame, float seconds, const vexxed::CameraControls& controls,
               float passed) {
  if (scene.movie) {
    if (controls.confirm)
      scene.movie->player->Skip();
    scene.movie->player->Update(options.screenshot.empty() ? passed : 0);
    vexxed::DrawMovie(*scene.movie->player);
    return;
  }
  const float real = passed;
  passed = scene.time.Advance(real);
  seconds -= scene.time.Lost();
  const float degrees = options.turn + std::fmod(static_cast<float>(frame) / 60 * options.turnSpeed, 360.0f);
  if (scene.model)
    vexxed::DrawModel(*scene.model, scene.modelTextures, degrees, seconds);
  if (!scene.level.empty() || !scene.levelCharacters.empty()) {
    if (controls.changeWalls && (!scene.vexx || scene.isFlying)) { // while playing, this button attacks
      scene.wallsStopCamera = !scene.wallsStopCamera;
      std::printf("Walls %s the camera\n", scene.wallsStopCamera ? "stop" : "do not stop");
      std::fflush(stdout);
    }
    if (controls.changeTimes)
      scene.showsTimes = !scene.showsTimes;
    if (controls.changeView || (controls.look && (!scene.vexx || scene.isFlying)))
      ShowSolids(scene, !scene.showsSolids);
    if (controls.changePlaying && scene.vexx) {
      scene.isFlying = !scene.isFlying;
      if (scene.isFlying)
        scene.flying = vexxed::FlyingCamera::FromView(scene.vexx->play.View(), 10);
    }
    Mtx view;
    if (scene.vexx && !scene.isFlying) {
      vexxed::CameraControls own = scene.PlayerMovesVexx() ? controls : vexxed::CameraControls{};
      if (scene.shots && scene.shots->IsActive())
        own.turnRight = own.turnUp = own.degreesRight = own.degreesUp = 0;
      if (scene.shots)
        scene.shots->SetPlayerTurns(own.turnRight != 0 || own.degreesRight != 0);
      if (scene.reactions) {
        // The keys that move Vexx are a stick for the links, too, for example on a sundial.
        constexpr float kPushed = 0.5f;
        const std::uint32_t buttons = controls.menu | (controls.right > kPushed ? vexxed::MenuButton::kStickRight : controls.right < -kPushed ? vexxed::MenuButton::kStickLeft : 0) |
                                      (controls.attackHeld ? vexxed::MenuButton::kB | vexxed::MenuButton::kAny : 0); // it attacks on the console
        scene.reactions->Links().SetButtons({buttons & ~scene.linkButtons, scene.linkButtons & ~buttons, buttons});
        scene.linkButtons = buttons;
        scene.reactions->Links().SetStick(controls.right, controls.forward);
      }
      if (scene.vexxRuns)
        RunVexx(scene, own, passed);
      MoveVexx(scene, own, passed);
      vexxed::SetUpInnerCamera(scene.vexx->play.View(), FarthestView(scene), view, static_cast<float>(g_graphics.fieldOfView));
    } else {
      SetUpLevelCamera(options, scene, degrees, controls, passed, view);
    }
    if (scene.menus && scene.reactions)
      SetUpMenuCamera(scene, view);
    if (scene.path)
      vexxed::SetUpInnerCamera(scene.path->At(seconds).View(), FarthestView(scene), view);
    MoveCharacters(scene, seconds);
    for (const Scene::Water& water : scene.waters)
      water.surface.Move(scene.level[water.model].model, seconds);
    if (scene.creatures)
      PoseCreatures(scene, passed);
    if (scene.smallGame && !scene.isFlying)
      UpdateSmallGame(scene, passed);
    if (scene.reactions && scene.vexx && !scene.menus && !scene.isFlying)
      UpdateLife(scene);
    if (scene.reactions) {
      MoveSuns(scene, view);
      UpdateReactions(scene, passed, view);
    }
    if (scene.reactions && scene.vexx && !scene.menus)
      FindWay(scene);
    if (scene.creatures)
      UpdateThings(scene, passed);
    if (scene.reactions && scene.vexx && !scene.menus && !scene.isFlying && !scene.path)
      UpdateStage(scene, controls, passed, real, view);
    {
      const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Drawing);
      if (!scene.showsSolids && !scene.paintings.empty() && scene.reactions) {
        std::array<f32, 7> projection;
        GXGetProjectionv(projection.data());
        const float fieldOfView = 2 * std::atan(1 / projection[3]) * (180 / 3.14159265f);
        const vexxed::Matrix camera = ToMatrix(view);
        if (DrawPaintings(scene, camera, seconds))
          vexxed::SetUpInnerCamera(camera, FarthestView(scene), view, fieldOfView);
      }
      if (!scene.showsSolids)
        DrawBehind(scene, view, seconds);
      vexxed::SetFog(scene.reactions ? scene.reactions->Links().Fog() : scene.links ? scene.links->fog : vexxed::LevelFog());
      if (scene.reactions)
        vexxed::SetLights(scene.reactions->Links().Lights(), view);
      if (scene.smallGame)
        PlacePoints(scene, view);
      DrawShadows(scene, view);
      if (!scene.showsSolids) {
        DrawSky(scene.sky, view, passed);
        vexxed::UseFog(vexxed::FogUse::Usual);
      }
      if (scene.cameFrom && !vexxed::LimitToFront(*scene.cameFrom, ToMatrix(view)))
        scene.cameFrom.reset();
      if (!scene.cameFrom)
        scene.left.reset();
      if (scene.cameFrom)
        scene.cut.Swap(scene.level);
      ShowHits(scene, passed);
      vexxed::DrawModels(scene.showsSolids ? scene.solidModels : scene.level, scene.levelCharacters, view, seconds, frame == 0 && !scene.cameFrom);
      scene.hits.looks.Restore(scene.levelCharacters);
      vexxed::LimitDrawing(std::nullopt);
      if (scene.cameFrom)
        scene.cut.Swap(scene.level);
    }
    if (scene.effects) {
      const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Effects);
      scene.effects->Update(passed, view);
      if (!scene.showsSolids)
        scene.effects->Draw(view, seconds, frame == 0);
    }
    vexxed::UseFog(vexxed::FogUse::None);
    if (scene.left && !scene.showsSolids)
      DrawLeft(scene, view, seconds);
    scene.pictureEffects.Update(passed);
    if (!scene.showsSolids)
      vexxed::DrawPictureEffects(scene.pictureEffects, real, g_graphics.hasBlur, g_graphics.bloom);
    if (scene.hud && !scene.isFlying && !scene.path)
      UpdateHud(scene, real);
    if (scene.widgets && !scene.isFlying && !scene.path && !scene.showsSolids)
      scene.widgets->Draw(real, false);
    for (const vexxed::ScreenFlash& flash : scene.flashes.Get())
      vexxed::DrawColor(flash.color, flash.StrengthFrom(CameraPosition(view)));
    scene.flashes.Update(real);
    if (scene.reactions && !scene.showsSolids)
      vexxed::Brighten(scene.reactions->Links().Lights().Tuning().Factor());
    if (scene.stage && !scene.isFlying && !scene.path)
      scene.stage->Draw();
  }
  if (scene.character) {
    if (scene.animation)
      vexxed::MoveVertices(*scene.character, vexxed::PoseBones(*scene.character, *scene.animation, seconds),
                           scene.characterVertices,
                           MoveFace(scene.expressions, *scene.animation, vexxed::TimeIn(*scene.animation, seconds), seconds));
    // Turned by 180 degrees, because they face away from the camera
    vexxed::DrawCharacter(*scene.character, scene.characterVertices, scene.modelTextures, degrees + 180, seconds);
  }
  if (scene.effect) {
    auto& [number, handle, low, high] = *scene.effect;
    if (!scene.effects->World().Exists(handle)) // again and again
      handle = scene.effects->Start(number, vexxed::kNoChange);
    Mtx view;
    vexxed::SetUpCamera(low, high, degrees, view, 10);
    scene.effects->Update(passed, view);
    scene.effects->Draw(view, seconds, frame == 0);
  }
  if (scene.picture) {
    // The splash screen is stored as a square and fills the whole screen.
    const vexxed::Rectangle screen{0, 0, vexxed::kScreenWidth, vexxed::kScreenHeight};
    vexxed::DrawPicture(*scene.picture, options.texture.empty() ? screen : vexxed::FitOnScreen(*scene.picture));
  }
  if (scene.font) {
    constexpr float kMargin = 24;
    vexxed::TextStyle style;
    style.scale = 0.8f;
    const std::string wrapped = scene.font->Wrap(scene.text, (vexxed::kScreenWidth - 2 * kMargin) / style.scale);
    vexxed::PrintText(*scene.font, *scene.fontTexture, wrapped, kMargin, kMargin, style);
  }
}

// Where saved games are. Pictures, clips and tests must not change those of the player, so they save nothing unless --saves says where.
std::filesystem::path SaveFolder(const Options& options) {
  if (!options.saves.empty())
    return options.saves;
  if (!options.screenshot.empty() || !options.record.empty() || !options.input.empty() || options.frames != 0)
    return {};
  char* folder = SDL_GetPrefPath("Vexxed", "Vexxed");
  const std::filesystem::path place = folder ? std::filesystem::path(folder) / "saves" : std::filesystem::path();
  SDL_free(folder);
  return place;
}

// Keeps what the player has chosen for the port in a file, and tells Aurora and the parts that draw what has changed.
class SettingsKeeper {
public:
  // Before Aurora starts. What the command line says counts for this time only.
  explicit SettingsKeeper(const Options& options) {
    if (const std::filesystem::path folder = options.benchmark ? std::filesystem::path() : SaveFolder(options); !folder.empty())
      m_file = folder.parent_path() / "settings.txt";
    else
      m_forcesWindow = true; // pictures and measurements always have the same size
    if (!m_file.empty())
      m_saved = vexxed::Settings::Load(m_file);
    language = m_saved.language;
    g_graphics = m_saved.graphics;
    g_controls = m_saved.controls;
    m_forcesWindow = m_forcesWindow || options.window;
    if (m_forcesWindow) {
      const auto [width, height] = options.window.value_or(std::array<std::uint32_t, 2>{1024, 768});
      g_graphics.windowWidth = static_cast<int>(width);
      g_graphics.windowHeight = static_cast<int>(height);
      g_graphics.isFullscreen = false;
    }
    m_forcesLines = options.height > 0;
    if (m_forcesLines)
      g_graphics.lines = options.height;
    m_forcesEdges = g_graphics.edgeSamples != 1 && (!options.screenshot.empty() || !options.record.empty());
    if (m_forcesEdges) {
      std::fprintf(stderr, "WARNING: Pictures and clips have no smooth edges: Aurora cannot read them back with anti-aliasing\n");
      g_graphics.edgeSamples = 1;
    }
    m_first = g_graphics;
  }

  bool HasFile() const { return !m_file.empty(); }

  void Prepare(AuroraConfig& config) const {
    config.vsync = config.vsync && g_graphics.waitsForScreen;
    config.windowWidth = static_cast<std::uint32_t>(g_graphics.windowWidth);
    config.windowHeight = static_cast<std::uint32_t>(g_graphics.windowHeight);
    config.startFullscreen = g_graphics.isFullscreen;
    config.msaa = static_cast<std::uint32_t>(g_graphics.edgeSamples);
    config.maxTextureAnisotropy = 16; // each texture says how much of it, see SetTextureSamples
    for (const auto& [backend, name] : kSystems)
      if (g_graphics.system == name)
        config.desiredBackend = backend;
  }

  // After Aurora has started
  static vexxed::GraphicsPage::Choices FindChoices(SDL_Window* window) {
    vexxed::GraphicsPage::Choices choices;
    SDL_Rect room{};
    if (window && SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &room))
      for (const std::array<int, 2>& size : std::initializer_list<std::array<int, 2>>{{640, 480}, {960, 720}, {1024, 768}, {1280, 720}, {1280, 960}, {1600, 900}, {1600, 1200}, {1920, 1080}, {2560, 1080}, {2560, 1440}, {3440, 1440}, {3840, 2160}})
        if (size[0] <= room.w && size[1] <= room.h)
          choices.windows.push_back(size);
    std::size_t count = 0;
    const AuroraBackend* const found = aurora_get_available_backends(&count);
    for (const auto& [backend, name] : kSystems)
      if (std::find(found, found + count, backend) != found + count)
        choices.systems.emplace_back(name);
    if (choices.systems.size() > 1)
      choices.systems.insert(choices.systems.begin(), "");
    return choices;
  }

  // Each frame, before it begins. `choosing`: the page is open, so nothing is written yet
  void Update(bool choosing) {
    const vexxed::GraphicsSettings& now = g_graphics;
    const auto isNew = [&](auto setting) { return !m_shown || (*m_shown).*setting != now.*setting; };
    using Settings = vexxed::GraphicsSettings;
    FollowWindow();
    if (m_shown && isNew(&Settings::waitsForScreen))
      aurora_enable_vsync(now.waitsForScreen);
    if (m_shown && isNew(&Settings::isFullscreen)) {
      VISetWindowFullscreen(now.isFullscreen);
      m_windowChanged = std::chrono::steady_clock::now();
    }
    if (m_shown && !now.isFullscreen && (isNew(&Settings::windowWidth) || isNew(&Settings::windowHeight) || isNew(&Settings::isFullscreen))) {
      VISetWindowSize(static_cast<std::uint32_t>(now.windowWidth), static_cast<std::uint32_t>(now.windowHeight));
      VICenterWindow();
      m_windowChanged = std::chrono::steady_clock::now();
    }
    if (isNew(&Settings::lines))
      VISetFrameBufferScale(static_cast<float>(now.lines) / vexxed::kScreenHeight); // 0: as the window
    aurora_set_resampler(static_cast<std::uint32_t>(now.lines) > aurora_get_window_size().native_fb_height ? SAMPLER_AREA : SAMPLER_BILINEAR);
    vexxed::AllowWidePicture(now.isWide);
    vexxed::SetTextureSamples(now.textureSamples);
    vexxed::SetShadowLines(now.shadowLines);
    m_shown = now;
    if ((std::exchange(m_wasChoosing, choosing) && !choosing) || language != m_saved.language)
      Save();
  }

  // At the end, too: the player may have changed the size of the window with the mouse.
  void Save() {
    vexxed::Settings settings{language, g_graphics, g_controls};
    vexxed::GraphicsSettings& wanted = settings.graphics;
    const vexxed::GraphicsSettings& before = m_saved.graphics;
    // What only the command line has said does not stay, unless the player has changed it since.
    if (m_forcesWindow && wanted.windowWidth == m_first.windowWidth && wanted.windowHeight == m_first.windowHeight && !wanted.isFullscreen) {
      wanted.windowWidth = before.windowWidth;
      wanted.windowHeight = before.windowHeight;
      wanted.isFullscreen = before.isFullscreen;
    }
    if (m_forcesLines && wanted.lines == m_first.lines)
      wanted.lines = before.lines;
    if (m_forcesEdges && wanted.edgeSamples == m_first.edgeSamples)
      wanted.edgeSamples = before.edgeSamples;
    if (settings == m_saved)
      return;
    m_saved = settings; // also if it fails, so it tries only once
    if (!m_file.empty() && !settings.Save(m_file))
      std::fprintf(stderr, "WARNING: The settings cannot be saved in %s\n", m_file.string().c_str());
  }

  // After each frame. Sleeping is not exact, so the last moment is spent awake.
  void WaitForNextFrame() {
    using Clock = std::chrono::steady_clock;
    if (g_graphics.mostFrames == 0)
      return;
    const auto length = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / g_graphics.mostFrames));
    m_nextFrame = std::max(m_nextFrame + length, Clock::now() - length); // after a slow frame, there is no hurry to catch up
    std::this_thread::sleep_until(m_nextFrame - std::chrono::milliseconds(2));
    while (Clock::now() < m_nextFrame)
      std::this_thread::yield();
  }

  int language = 0; // see Menus::chosenLanguage

private:
  static constexpr std::pair<AuroraBackend, const char*> kSystems[] = {{BACKEND_D3D12, "d3d12"}, {BACKEND_D3D11, "d3d11"}, {BACKEND_METAL, "metal"},
                                                                       {BACKEND_VULKAN, "vulkan"}, {BACKEND_OPENGL, "opengl"}, {BACKEND_OPENGLES, "opengles"}};

  // The player can also use the buttons and edges of the window. It needs a moment to do what it is told.
  void FollowWindow() {
    if (!m_shown || !(*m_shown == g_graphics) || std::chrono::steady_clock::now() - m_windowChanged < std::chrono::seconds(2))
      return;
    const AuroraWindowSize size = aurora_get_window_size();
    g_graphics.isFullscreen = VIGetWindowFullscreen();
    if (!g_graphics.isFullscreen && size.width >= 320 && size.height >= 240) {
      g_graphics.windowWidth = static_cast<int>(size.width);
      g_graphics.windowHeight = static_cast<int>(size.height);
    }
    m_shown = g_graphics;
  }

  std::filesystem::path m_file; // empty: nothing is kept
  vexxed::Settings m_saved;          // what is in the file
  vexxed::GraphicsSettings m_first;  // what counted at the start
  std::optional<vexxed::GraphicsSettings> m_shown; // what everybody has been told
  std::chrono::steady_clock::time_point m_windowChanged = std::chrono::steady_clock::now(), m_nextFrame{};
  bool m_wasChoosing = false;
  bool m_forcesWindow = false, m_forcesLines = false, m_forcesEdges = false; // for this time only, see the constructor
};

// That of the computer, if the game has it: see LevelLinks::Language
int SystemLanguage() {
  constexpr std::pair<std::string_view, int> kLanguages[] = {{"en", 2}, {"fr", 3}, {"de", 4}, {"es", 6}, {"it", 7}};
  int out = 2;
  if (SDL_Locale** const locales = SDL_GetPreferredLocales(nullptr)) {
    for (const auto& [name, number] : kLanguages)
      if (locales[0] && locales[0]->language && name == locales[0]->language)
        out = number;
    SDL_free(locales);
  }
  return out;
}

// The menus of the game, with their own files and sounds: they outlive the levels.
struct MenuPart {
  vexxed::GameFiles files;
  TextureCache cache;
  std::unique_ptr<Scene::Sounds> sounds; // null: silent
  std::unique_ptr<vexxed::Menus> menus;
  std::unique_ptr<vexxed::MoviePlayer> movie; // null: none plays
  std::uint32_t held = 0; // buttons in the last frame

  explicit MenuPart(vexxed::GameFiles opened) : files(std::move(opened)) {}

  static std::unique_ptr<MenuPart> Open(const Options& options, std::string& error) {
    auto disc = OpenDisc(options.disc, error);
    auto archive = disc ? disc->OpenArchive(error) : std::nullopt;
    if (!archive)
      return nullptr;
    auto part = std::make_unique<MenuPart>(vexxed::GameFiles(std::move(*archive)));
    AttachMods(options, part->files, false);
    if (options.HasSound()) {
      if (auto files = vexxed::SoundFiles::Open(part->files.Main(), error))
        part->sounds = std::make_unique<Scene::Sounds>(nullptr, std::move(*files));
      else
        std::fprintf(stderr, "WARNING: The menus are silent: %s\n", error.c_str());
    }
    part->disc = std::move(disc);
    part->menus = std::make_unique<vexxed::Menus>(part->files, EffectFiles(part->files, part->cache), part->sounds ? &part->sounds->player : nullptr,
                                                  vexxed::SavedGames(ReadSavedValueLists(part->files), SaveFolder(options)),
                                                  vexxed::Menus::Program{[owner = part.get()](const std::string& name, float volume) { owner->PlayMovie(name, volume); }});
    if (const std::filesystem::path folder = SaveFolder(options); !folder.empty())
      part->menus->KeepWordsIn(folder.parent_path() / "words");
    return part;
  }

  void PlayMovie(const std::string& name, float volume) { // an empty name stops it
    movie.reset();
    if (name.empty())
      return;
    std::string error;
    movie = vexxed::OpenMovie(*disc, name, static_cast<vexxed::Language>(menus->language), sounds ? &sounds->mixer : nullptr, volume, error);
    if (movie)
      return;
    std::fprintf(stderr, "WARNING: The movie %s is left out: %s\n", name.c_str(), error.c_str());
    menus->EndMovie();
  }

  void Update(float seconds, std::uint32_t buttons) {
    menus->Update(seconds, {buttons & ~held, held & ~buttons, buttons});
    held = buttons;
    if (!movie)
      return;
    movie->Update(seconds);
    if (movie->Now() != vexxed::MoviePlayer::State::Playing) {
      if (!movie->Error().empty())
        std::fprintf(stderr, "WARNING: The movie ends early: %s\n", movie->Error().c_str());
      movie.reset();
      menus->EndMovie();
    }
  }

private:
  std::shared_ptr<vexxed::GameDisc> disc;
};

// What the player has chosen in the options. The event "Snd" of that menu does the same in the original.
void SetVolumes(const vexxed::LevelLinks::SavedValues& saved, vexxed::Mixer& mixer) {
  using Category = vexxed::SoundInfo::Category;
  constexpr float kFull = 2600;
  constexpr std::pair<Category, int> kItems[] = {{Category::Effects, 7}, {Category::Boundary, 7}, {Category::Music, 8}, {Category::Speech, 11}};
  for (const auto& [category, item] : kItems)
    if (const auto found = saved.find({"data\\history\\options.hst", item}); found != saved.end())
      mixer.SetVolume(category, static_cast<float>(found->second) / kFull);
  const auto mode = saved.find({"data\\history\\options.hst", 15}); // 0 mono, 1 stereo, 2 surround: here the same as stereo
  mixer.SetMono(mode != saved.end() && mode->second == 0);
}

bool AllowsRumble(const vexxed::LevelLinks::SavedValues& saved) {
  const auto isOff = saved.find({"data\\history\\options.hst", 17}); // menuscreenone.atr
  return isOff == saved.end() || isOff->second == 0;
}

// The camera behind the main menu: it stands where one attractor is, and looks at another one.
void SetUpMenuCamera(const Scene& scene, Mtx view) {
  const auto find = [&](std::string_view name) -> std::optional<vexxed::Vector> {
    const auto& objects = scene.links->objects;
    const auto found = std::find_if(objects.begin(), objects.end(), [&](const auto& object) { return vexxed::SameName(object.name, std::string(name)); });
    return found == objects.end() ? std::nullopt
                                  : std::optional(scene.reactions->Links().Get(static_cast<std::size_t>(found - objects.begin())).position);
  };
  const auto eye = find("Vexx_position"), target = find("Vexx_target");
  if (!eye || !target)
    return;
  const auto way = vexxed::vector_math::operator-(*target, *eye);
  constexpr float kDegrees = 57.29578f;
  const vexxed::FlyingCamera camera{*eye, std::atan2(way[0], way[2]) * kDegrees, std::atan2(way[1], std::hypot(way[0], way[2])) * kDegrees};
  vexxed::SetUpInnerCamera(camera.View(), FarthestView(scene), view);
}

// Only how many pictures a second
void DrawRate(const FrameTimes& times) {
  const auto summary = times.Summarize(60);
  ImGui::SetNextWindowPos({10, 10});
  ImGui::SetNextWindowBgAlpha(0.6f);
  if (ImGui::Begin("Frame rate", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing))
    ImGui::Text("%.0f FPS", summary.whole.average > 0 ? 1000 / summary.whole.average : 0);
  ImGui::End();
}

// What each part of a frame costs, on top of the picture.
void DrawTimes(const FrameTimes& times) {
  const auto summary = times.Summarize(60);
  const AuroraStats& stats = *aurora_get_stats();
  ImGui::SetNextWindowPos({10, 10});
  ImGui::SetNextWindowBgAlpha(0.7f);
  if (ImGui::Begin("Frame times", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing)) {
    ImGui::TextUnformatted(FrameTimes::Table(summary).c_str());
    ImGui::Text("%.0f frames a second, %u drawing calls", summary.whole.average > 0 ? 1000 / summary.whole.average : 0,
                stats.drawCallCount);
  }
  ImGui::End();
}

// The benchmark: Vexx always runs the same way, so that two measurements can be compared.
constexpr long kBenchmarkStart = 120; // the first frames load textures and are not measured
constexpr float kBenchmarkStep = 1 / 60.0f;

vexxed::CameraControls BenchmarkControls(long frame) {
  vexxed::CameraControls controls;
  controls.forward = 1;
  controls.turnRight = frame / 150 % 2 == 0 ? 0.4f : -0.4f;
  controls.jump = frame % 90 == 45;
  controls.jumpHeld = frame % 90 >= 45 && frame % 90 < 60;
  return controls;
}

// Loads the level behind a door, and changes the options to it. Returns nothing, and a message in `error`, if that fails.
std::unique_ptr<Scene> GoThrough(const Scene::Door& door, Options& options, Scene& before, std::string& error) {
  if (before.reactions)
    before.reactions->Leave(vexxed::LevelLinks::kLeaves);
  Options changed = options;
  if (!door.level.empty()) {
    changed.level = door.level;
    changed.entrance = door.entrance;
    changed.from.reset();
  }
  auto scene = std::make_unique<Scene>();
  scene->firstValues = before.firstValues;
  scene->passingValues = before.passingValues;
  scene->language = before.language;
  scene->menusOnTop = before.menusOnTop;
  if (!LoadScene(changed, before.reactions ? before.reactions->Links().Saved() : vexxed::LevelLinks::SavedValues{}, *scene, error))
    return nullptr;
  std::printf("Vexx goes to %s, entrance \"%s\"\n", changed.level.c_str(), changed.entrance.c_str());
  std::fflush(stdout);
  scene->flashes.Start({{}, 1, 0, 0, 1}); // CJinxedLevel::Setup: the picture comes out of the dark
  scene->showsTimes = before.showsTimes;
  scene->wallsStopCamera = before.wallsStopCamera;
  options = std::move(changed);
  return scene;
}

// Reads the picture for the time in which levels load. Null: without it, the game stands still for that moment.
std::unique_ptr<vexxed::LoadingScreen> ReadLoadingScreen(const Options& options, MenuPart* menuPart) {
  std::string error;
  std::unique_ptr<vexxed::LoadingScreen> screen;
  if (menuPart) {
    screen = vexxed::LoadingScreen::Read(menuPart->files, error);
  } else if (const auto disc = OpenDisc(options.disc, error)) {
    if (auto archive = disc->OpenArchive(error)) {
      vexxed::GameFiles files(std::move(*archive));
      screen = vexxed::LoadingScreen::Read(files, error);
    }
  }
  if (!screen)
    std::fprintf(stderr, "WARNING: There is no picture while levels load: %s\n", error.c_str());
  return screen;
}

// Loads the level behind an open rift while the game goes on. `waits`: at once, so that a recording is always the same
void OpenRift(Scene& scene, const Options& options, bool waits) {
  auto& behind = scene.behind;
  const bool isLoading = behind && behind->loading.valid();
  if (isLoading && (waits || behind->loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
    behind->scene = behind->loading.get();
    if (!behind->scene)
      std::fprintf(stderr, "WARNING: Nothing is behind the rift, %s cannot be opened: %s\n", behind->way.level.c_str(), behind->error.c_str());
  } else if (isLoading) {
    return;
  }
  if (!scene.opening || !scene.reactions)
    return;
  const auto& way = scene.opening->way;
  if (!behind || behind->way.level != way.level || behind->way.entrance != way.entrance) {
    behind = std::make_unique<Scene::Behind>();
    behind->way = way;
    behind->options = std::make_unique<Options>(options);
    behind->options->level = way.level;
    behind->options->entrance = way.entrance;
    behind->options->from.reset();
    auto next = std::make_unique<Scene>();
    next->firstValues = scene.firstValues;
    next->passingValues = scene.passingValues;
    next->language = scene.language;
    next->menusOnTop = scene.menusOnTop;
    behind->loading = std::async(std::launch::async, [next = std::move(next), &to = *behind->options, &error = behind->error,
                                                      saved = scene.reactions->Links().Saved()]() mutable {
      return LoadScene(to, saved, *next, error) ? std::move(next) : nullptr;
    });
    if (waits)
      return OpenRift(scene, options, true);
  }
  if (std::exchange(behind->object, scene.opening->object) != scene.opening->object)
    behind->through.reset();
  if (behind->through || !behind->scene || !behind->scene->links || !(behind->through = vexxed::Portals::Through(*scene.opening, *behind->scene->links)))
    return;
  using namespace vexxed::vector_math;
  const vexxed::Vector middle = scene.opening->corners[0], back = scene.opening->front * -1; // any point of its surface
  const vexxed::Vector there = vexxed::Transform(*behind->through, middle), front = Direction(vexxed::Transform(*behind->through, middle + back) - there, {0, 0, 1});
  behind->surface = vexxed::RiftSurface{there, front};
  const vexxed::Matrix& place = scene.opening->place;
  behind->place = vexxed::Transform(*behind->through, {place[0][3], place[1][3], place[2][3]});
  behind->cut = vexxed::RiftCut(behind->scene->level, *behind->surface);
  behind->cutHere = vexxed::RiftCut(scene.level, {middle, back * -1});
}

// Goes through the rift without a break. Returns nothing if it must be done like a door.
std::unique_ptr<Scene> GoThroughRift(const Scene::Door& door, Options& options, Scene& before) {
  using namespace vexxed;
  using namespace vector_math;
  if (!before.behind || before.behind->way.level != door.level || before.behind->way.entrance != door.entrance)
    return nullptr;
  if (before.behind->loading.valid())
    OpenRift(before, options, true);
  Scene::Behind& behind = *before.behind;
  if (!behind.scene || !behind.scene->vexx || !behind.scene->reactions || !behind.through)
    return nullptr;
  auto next = std::move(behind.scene);
  options = std::move(*behind.options);

  before.reactions->Leave(LevelLinks::kLeavesThroughRift);
  next->reactions->Links().ComeOutOfRift();
  auto values = before.reactions->Links().Saved(); // they may have changed since it was loaded
  next->hub.Prepare(options.level, values);
  for (const auto& [key, value] : values)
    next->reactions->Links().SetSaved(key.first, key.second, value);
  next->vexx->play.GoThrough(before.vexx->play, *behind.through, behind.place, behind.surface->front);
  // He walks on by himself, out of the way of the rift.
  const bool isDeep = options.level.find("ac2_exterior_dry") != std::string::npos || options.level.find("minaret_portal") != std::string::npos;
  Scene::Run run{behind.place + behind.surface->front * (isDeep ? 5.2f : 3.5f)};
  run.timeLeft = 4;
  run.canJump = false;
  next->vexxRuns = run;
  next->cameFrom = behind.surface;
  next->cut = std::move(behind.cut);
  if (before.opening && before.opening->way.level == door.level)
    next->left = Scene::Left{&before, *before.opening, *behind.through, std::move(behind.cutHere)};
  next->hud = std::move(before.hud); // it does not move in again
  std::printf("Vexx goes through a rift to %s\n", options.level.c_str());
  std::fflush(stdout);
  next->showsTimes = before.showsTimes;
  next->wallsStopCamera = before.wallsStopCamera;
  return next;
}

} // namespace

int main(int argc, char* argv[]) {
  Options options;
  if (!ReadOptions(argc, argv, options)) {
    std::fprintf(stderr, "Usage: vexxed [disc image or game folder] [--texture NAME | --text NAME [--line N] | --model NAME [--turn DEGREES] |\n"
                         "              --effect NAME | --movie NAME [--language NAME] [--time SECONDS]]\n"
                         "              [--animation NAME [--expression NAME] [--time SECONDS]] | --level NAME [--play | --inside] [--collision]\n"
                         "              [--turn DEGREES] [--hour H] | --level NAME --benchmark] [--times]\n"
                         "              [--sound NAME] [--silent] [--no-bars] [--screenshot FILE.bmp] [--frames N]\n"
                         "  Without a disc image or folder, the installed game is used, if there is one.\n"
                         "  --texture     show this texture instead of the splash screen\n"
                         "  --text        show the texts of this file, in the game's font\n"
                         "  --line        start with text number N\n"
                         "  --model       show this 3D model, turning slowly\n"
                         "  --effect      show this particle effect (.eff), again and again\n"
                         "  --movie       play this movie, for example Cine1; Enter, Space or Start skips it\n"
                         "  --language    of the menus, and of the speech in a movie: English, French, German, Italian or Spanish\n"
                         "  --level       show this level (.atr), turning slowly\n"
                         "  --collision   show what is solid in the level instead\n"
                         "  --play        move Vexx through the level\n"
                         "  --benchmark   let Vexx run a fixed way as fast as possible, and print what each part of a frame costs\n"
                         "  --times       show what each part of a frame costs, like the key F\n"
                         "  --inside      look around from where Vexx stands\n"
                         "  --animation   move the model like this\n"
                         "  --expression  move its face like this\n"
                         "  --time        start the movements at this moment\n"
                         "  --turn        start with the model or level turned this far\n"
                         "  --turn-speed  turn it by this many degrees per second, normally 30\n"
                         "  --day         a whole day passes in this many seconds\n"
                         "  --hour        the time of day in the level, from 0 to 24\n"
                         "  --sound       play this sound, by its name or number, instead of the level's music\n"
                         "  --silent      play no sound; also without it, a benchmark and a screenshot are silent\n"
                         "  --no-bars     do not show the dark bars of scenes, for a video\n"
                         "  --screenshot  save the picture to a file, then close\n"
                         "  --frames      close after N frames\n"
                         "  --window      WIDTH,HEIGHT of the window; a wide one, such as 1280,720, shows more at the sides\n"
                         "  --height      draw with this many lines, for example 2160, whatever the size of the window\n"
                         "  --from        start with his feet at X,Y,Z, turned by DEGREES, instead of the start of the level\n"
                         "  --entrance    start at the object with this name, as if he came from another level\n"
                         "  --path        fly the camera along the points of this file, see src/video/camera_path.hpp\n"
                         "  --menu        open this menu (.atr) instead of the beginning of the game; - opens none, and with none the pause menu still works\n"
                         "  --value       NAME,ITEM,VALUE: start with this saved value, for example game,9,1 for one heart; may be given several times\n"
                         "  --saves       keep the saved games in this folder\n"
                         "  --mod         add a loose-file mod overlay folder (repeatable)\n"
                         "  --no-mods     do not load any mods for this run\n"
                         "  --god         start with God mode enabled\n"
                         "  --fly         start with Fly mode unlocked (press L+R or N)\n"
                         "  --input       read the input from this file, see src/input/input_script.hpp\n"
                         "  --record      write each frame to a file or named pipe, and the sound to FILE.wav, see src/video/screenshot.hpp\n");
    return 2;
  }

  auto level = std::make_unique<Scene>(); // its parts point to each other, so it never moves
  level->showsTimes = options.times;
  std::string error;
  std::unique_ptr<MenuPart> menuPart; // null: the program shows only what the options say
  if (!options.menu.empty() && !(menuPart = MenuPart::Open(options, error))) {
    std::fprintf(stderr, "ERROR: %s\n", error.c_str());
    return 1;
  }
  vexxed::Menus* menus = menuPart ? menuPart->menus.get() : nullptr;
  SettingsKeeper settings(options);
  g_cheats.godMode = options.god;
  g_cheats.flyMode = options.fly;
  if (menus) {
    menus->chosenLanguage = settings.language;
    if (options.language)
      menus->language = static_cast<int>(*options.language);
    else if (settings.language != 0)
      menus->language = settings.language;
    else if (settings.HasFile())
      menus->language = SystemLanguage();
  }
  if (menus)
    for (const auto& [key, value] : options.values)
      menus->saved[key] = value;
  if (menus && options.menu == kFirstMenu && settings.HasFile() && settings.language == 0 && !options.language)
    menus->AskLanguage(vexxed::CleanFileName(kFirstMenu)); // the first start
  else if (menus && options.menu != "none")
    menus->Open(options.menu);
  if (menus)
    level->menusOnTop = &menus->ForPlay();
  if (!options.disc.empty() && (!menus || !options.level.empty()) && !LoadScene(options, menus ? menus->saved : vexxed::LevelLinks::SavedValues{}, *level, error)) {
    std::fprintf(stderr, "ERROR: %s\n", error.c_str());
    return 1;
  }

  // Reads a text file, and lets `parse` make something of it.
  const auto read = [&](const std::string& name, auto&& parse) {
    std::ifstream file(name);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    if (name.empty() || (file && parse(text)))
      return true;
    std::fprintf(stderr, "ERROR: %s: %s\n", name.c_str(), file ? error.c_str() : "cannot be read");
    return false;
  };
  std::optional<vexxed::InputScript> script;
  if (!read(options.input, [&](const std::string& text) { return (script = vexxed::InputScript::Parse(text, error)).has_value(); }) ||
      !read(options.path, [&](const std::string& text) { return (level->path = vexxed::CameraPath::Parse(text, error)).has_value(); }))
    return 1;

  AuroraConfig config{};
  config.appName = "Vexxed";
  config.vsync = !options.benchmark && options.record.empty() && options.screenshot.empty(); // the screen would limit the speed
  settings.Prepare(config);
  config.logCallback = LogMessage;
  config.logLevel = LOG_INFO;

  const AuroraInfo info = aurora_initialize(argc, argv, &config);
  std::printf("Vexxed %s: window %ux%u, graphics backend %d\n", VEXXED_VERSION, info.windowSize.width,
              info.windowSize.height, static_cast<int>(info.backend));

  // The GameCube's graphics commands go through this memory
  static constexpr u32 kFifoSize = 256 * 1024;
  std::vector<std::uint8_t> fifo(kFifoSize + 32);
  void* fifoStart = fifo.data();
  std::size_t fifoSpace = fifo.size();
  GXInit(std::align(32, kFifoSize, fifoStart, fifoSpace), kFifoSize);

  if (menus)
    menus->OfferGraphics(g_graphics, SettingsKeeper::FindChoices(info.window), &g_controls, &g_cheats);
  if (!options.screenshot.empty() || !options.record.empty() || options.benchmark)
    AuroraSetDrawsBlocking(true); // otherwise the first frames can be empty

  std::unique_ptr<vexxed::SoundOutput> output;
  const auto startSound = [&](Scene& scene) {
    output.reset();
    vexxed::Mixer* const mixer = options.HasSound() ? scene.FindMixer() : nullptr;
    if (!mixer)
      return;
    if (options.record.empty() && !(output = vexxed::SoundOutput::Open(*mixer, error))) {
      std::fprintf(stderr, "WARNING: There is no sound: %s\n", error.c_str());
      scene.sounds.reset();
    } else if (scene.sounds && scene.sounds->first) {
      const bool plays = scene.sounds->player.Play(*scene.sounds->first) != 0;
      std::printf("Sound %d%s\n", *scene.sounds->first, plays ? "" : " cannot be played");
    }
  };
  startSound(*level);
  std::unique_ptr<vexxed::SoundOutput> menuOutput;
  if (menuPart && menuPart->sounds && options.record.empty() && !(menuOutput = vexxed::SoundOutput::Open(menuPart->sounds->mixer, error)))
    std::fprintf(stderr, "WARNING: The menus are silent: %s\n", error.c_str());

  std::optional<vexxed::Recorder> recorder;
  std::vector<float> recordedSound(vexxed::SoundOutput::kRate / vexxed::Recorder::kFramesPerSecond * 2), menuSound(recordedSound.size());
  if (!options.record.empty())
    recorder.emplace(options.record, vexxed::SoundOutput::kRate);

  vexxed::Screenshot screenshot;
  bool screenshotDone = options.screenshot.empty();
  bool paused = false;
  long frames = 0;
  std::uint64_t drawingCalls = 0; // of all frames that the benchmark measures
  const auto start = std::chrono::steady_clock::now();
  float lastSeconds = 0;
  auto lastFrame = start;
  // Not for pictures, recordings and tests: they do not listen to the player.
  const bool isPlayed = (!options.level.empty() || menus) && options.screenshot.empty() && !options.benchmark && !script && !recorder && options.frames == 0;
  vexxed::CameraInput input(isPlayed);
  if (options.play)
    input.CatchMouse(true);
  if (options.play)
    std::printf("Hit test: %s\n", vexxed::SolidWorld::kHitTest);
  if (menus && options.screenshot.empty())
    std::printf("%s", vexxed::CameraInput::MenuHelp());
  if (!options.level.empty() && options.screenshot.empty())
    std::printf("%s", options.play ? vexxed::CameraInput::PlayHelp() : vexxed::CameraInput::Help());
  std::fflush(stdout);
  std::unique_ptr<Scene> levelBefore; // the graphics may still need it for a moment
  constexpr long kFramesInFlight = 4;
  long levelFrames = 0;               // since the start of the level, like `levelStart`
  long framesAlone = 0;               // since the level before was drawn for the last time
  float levelStart = 0;
  // Shows this level from now on. Loading it is not a slow frame.
  const auto enter = [&](std::unique_ptr<Scene> next) {
    startSound(*next);
    // A menu may still be open. Without this, it would give the new level the values from before, which Hub::Prepare has just changed.
    if (menus && next->reactions && next->vexx && !next->menus)
      menus->saved = next->reactions->Links().Saved();
    levelBefore = std::exchange(level, std::move(next));
    framesAlone = 0;
    levelFrames = 0;
    const std::chrono::duration<float> passed = std::chrono::steady_clock::now() - start;
    levelStart = recorder ? static_cast<float>(frames) / vexxed::Recorder::kFramesPerSecond : passed.count();
    lastSeconds = passed.count();
    lastFrame = std::chrono::steady_clock::now();
  };
  // Not for pictures and recordings: these are the same every time.
  const auto loadingScreen = isPlayed ? ReadLoadingScreen(options, menuPart.get()) : nullptr;
  bool isClosed = false; // while a level was loading
  // Does this work, which loads a level, and shows the picture for it in the meantime. CJinxedGame::RenderLoadingScreen
  const auto waitFor = [&](int language, const auto& work) {
    if (!loadingScreen)
      return work();
    auto result = std::async(std::launch::async, work);
    loadingScreen->Start();
    auto next = std::chrono::steady_clock::now();
    while (result.wait_for(std::chrono::milliseconds(5)) != std::future_status::ready) {
      isClosed = !HandleEvents(paused, input) || isClosed;
      if (isClosed || paused || std::chrono::steady_clock::now() < next)
        continue;
      next = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>(vexxed::LoadingScreen::kStep));
      vexxed::FitToWindow();
      if (!aurora_begin_frame())
        continue;
      GXSetCopyClear({0, 0, 0, 255}, GX_MAX_Z24);
      vexxed::DrawColor({0, 0, 0}, 1);
      loadingScreen->Draw(language);
      vexxed::Brighten(static_cast<float>(g_graphics.brightness) / 100);
      aurora_end_frame();
    }
    input.Read(); // what the player did in this time does not count
    return result.get();
  };
  while (!isClosed && HandleEvents(paused, input)) {
    Scene& scene = *level;
    if (vexxed::Mixer* const mixer = scene.FindMixer())
      mixer->SetPaused(paused);
    if (paused) {
      lastFrame = std::chrono::steady_clock::now(); // a pause is not a slow frame
      continue;
    }
    {
      const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Waiting);
      settings.Update(menus && menus->ShowsGraphics());
      vexxed::FitToWindow();
      if (!aurora_begin_frame())
        continue;
    }
    const bool isBlack = menus && (!scene.vexx || scene.menus); // behind the menus of the original
    GXSetCopyClear(isBlack ? GXColor{0, 0, 0, 255} : GXColor{16, 24, 64, 255}, GX_MAX_Z24); // dark blue
    // A screenshot shows exactly the moment that --time says.
    const std::chrono::duration<float> passed = std::chrono::steady_clock::now() - start;
    const bool isStill = !options.screenshot.empty() && !menus; // menus must run until that moment
    const bool hasFixedStep = recorder || (menus && !options.screenshot.empty());
    // After a pause, the camera must not jump.
    constexpr float kRecordedStep = 1.0f / vexxed::Recorder::kFramesPerSecond;
    const float step = isStill ? (frames == 0 ? options.time : 0) : hasFixedStep ? kRecordedStep : std::min(passed.count() - lastSeconds, 0.1f);
    const float now = hasFixedStep ? static_cast<float>(frames) * kRecordedStep : passed.count();
    bool isUsed = false; // the player does something
    const auto controls = [&] {
      input.SetSettings(g_controls);
      const auto read = isStill ? vexxed::CameraControls{} : script ? script->At(frames == 0 ? -1 : now - step, now) : input.Read();
      if (read.toggleFullscreen && !options.benchmark)
        g_graphics.isFullscreen = !g_graphics.isFullscreen;
      isUsed = read.IsActive() || read.menu != 0;
      return read;
    };
    lastSeconds = passed.count();
    if (scene.sounds)
      scene.sounds->player.Update(step);
    if (menuPart && menuPart->sounds) {
      menuPart->sounds->mixer.SetPaused(false);
      menuPart->sounds->player.Update(step);
    }
    if (menus) {
      vexxed::CameraControls input = controls();
      const bool wasOpen = menus->IsOpen();
      const std::uint32_t pressed = input.menu & ~menuPart->held;
      menuPart->Update(step, input.menu);
      settings.language = menus->chosenLanguage;
      if (vexxed::Mixer* const mixer = scene.FindMixer())
        SetVolumes(menus->saved, *mixer);
      if (menuPart->sounds)
        SetVolumes(menus->saved, menuPart->sounds->mixer);
      if (!wasOpen && scene.vexx && !scene.menus && scene.PlayerMovesVexx() && (pressed & (vexxed::MenuButton::kStart | vexxed::MenuButton::kPause)) != 0)
        menus->Open(kPauseMenu);
      KeepHeart(scene, menus);
      scene.hasGameOver = true;
      if (std::exchange(scene.isGameOver, false))
        menus->Open(kGameOver);
      if (wasOpen || menus->IsOpen())
        input = {};
      input.changePlaying = false;
      if (scene.reactions && (scene.menus || (scene.vexx && wasOpen))) // what the menus have changed
        scene.reactions->ShareSaved(menus->saved);
      DrawScene(options, scene, levelFrames, now - levelStart, input, menus->StopsWorld() ? 0 : step);
      if (scene.reactions && (!menus->IsOpen() || (scene.vexx && !scene.menus)))
        menus->saved = scene.reactions->Links().Saved();
      if (menuPart->movie)
        vexxed::DrawMovie(*menuPart->movie); // the menus lie over it
      menus->Draw(step, levelFrames == 0);
    } else if (options.benchmark)
      DrawScene(options, scene, levelFrames, static_cast<float>(frames) * kBenchmarkStep, BenchmarkControls(frames), kBenchmarkStep);
    else
      DrawScene(options, scene, levelFrames, options.time + (isStill ? 0 : now - levelStart), controls(), step);
    if (!menus)
      KeepHeart(scene, nullptr);
    scene.rumble.Watch(isUsed, step);
    input.Rumble((!menus || (!menus->IsOpen() && AllowsRumble(menus->saved))) && scene.rumble.Update(step));
    const float brightness = static_cast<float>(g_graphics.brightness) / 100;
    vexxed::Brighten(brightness);
    if (brightness < 1)
      vexxed::DrawColor({0, 0, 0}, 1 - brightness);
    if ((scene.showsTimes || g_graphics.shownNumbers == 2) && !(menus && menus->ShowsGraphics())) // the table would cover the page
      DrawTimes(scene.times);
    else if (g_graphics.shownNumbers != 0)
      DrawRate(scene.times);
    ++frames;
    ++levelFrames;
    if (scene.left)
      framesAlone = 0;
    else if (++framesAlone > kFramesInFlight)
      levelBefore.reset();
    if (recorder) {
      if (frames > 2) // the first frame has not been cleared yet
        recorder->AddFrame();
      if (vexxed::Mixer* const mixer = scene.FindMixer())
        mixer->Mix(recordedSound.data(), recordedSound.size() / 2);
      else
        std::fill(recordedSound.begin(), recordedSound.end(), 0.0f);
      if (menuPart && menuPart->sounds) {
        menuPart->sounds->mixer.Mix(menuSound.data(), menuSound.size() / 2);
        for (std::size_t i = 0; i < recordedSound.size(); ++i)
          recordedSound[i] = std::clamp(recordedSound[i] + menuSound[i], -1.0f, 1.0f);
      }
      if (frames > 2)
        recorder->AddSound(recordedSound);
      recorder->Update();
    }
    if (!screenshotDone) {
      if (screenshot.Requested())
        screenshotDone = screenshot.Finish(options.screenshot);
      else if (frames > 2 && (!menus || now >= options.time)) // the first frame has not been cleared yet
        screenshot.Request();
    }
    {
      const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Graphics);
      aurora_end_frame();
    }
    {
      const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Waiting);
      settings.WaitForNextFrame();
    }
    const auto end = std::chrono::steady_clock::now();
    scene.times.EndFrame(end - lastFrame);
    lastFrame = end;
    drawingCalls += aurora_get_stats()->drawCallCount;
    if (options.benchmark && frames == kBenchmarkStart) {
      scene.times.Clear();
      drawingCalls = 0;
    }
    if (options.benchmark && frames == kBenchmarkStart + static_cast<long>(FrameTimes::kKept))
      break;
    if (scene.vexx && !options.benchmark && !isStill)
      OpenRift(scene, options, hasFixedStep);
    if (scene.door && scene.vexx && !options.benchmark) {
      Scene::Door door = *std::exchange(scene.door, std::nullopt);
      if (door.isDeath)
        door.level = vexxed::Hub::LevelAfterDeath(options.level);
      if (menus && door.level.find("\\frontend\\") != std::string::npos) {
        menus->LeaveWorldFor(door.level);
      } else if (auto next = GoThroughRift(door, options, scene)) {
        enter(std::move(next));
      } else if ((next = waitFor(menus ? menus->language : scene.language, [&] { return GoThrough(door, options, scene, error); }))) {
        enter(std::move(next));
      } else {
        std::fprintf(stderr, "WARNING: Vexx stays here, %s cannot be opened: %s\n", door.level.c_str(), error.c_str());
      }
    }
    if (const auto world = menus ? menus->TakeWorld() : std::nullopt) {
      if (scene.reactions && scene.vexx && !scene.menus) {
        scene.reactions->ShareSaved(menus->saved);
        scene.reactions->Leave(vexxed::LevelLinks::kLeaves);
        menus->saved = scene.reactions->Links().Saved();
      }
      const bool isPlace = !world->level.empty(), isBackground = world->level.find("\\frontend\\") != std::string::npos;
      if (isBackground) // the main menu: another game comes next. The old level still points to its list.
        for (auto& [level, left] : g_leftBehind)
          left.clear();
      Options changed = options;
      changed.level = world->level;
      changed.entrance = world->entrance;
      changed.from.reset();
      changed.play = isPlace;
      changed.isBackground = isBackground;
      auto next = std::make_unique<Scene>();
      next->firstValues = &menus->FirstValues();
      next->passingValues = &menus->PassingValues();
      next->language = menus->language;
      if (isBackground)
        next->menus = &menus->ForWorld();
      else
        next->menusOnTop = &menus->ForPlay();
      if (isPlace && !waitFor(menus->language, [&] { return LoadScene(changed, menus->saved, *next, error); })) {
        std::fprintf(stderr, "WARNING: %s cannot be opened: %s\n", world->level.c_str(), error.c_str());
      } else {
        std::printf("%s %s\n", isPlace ? "Level" : "No level", world->level.c_str());
        std::fflush(stdout);
        options = std::move(changed);
        const bool isGame = options.play && !options.isBackground;
        if (isGame)
          next->flashes.Start({{}, 1, 0, 0, 1}); // as in GoThrough
        input.AllowCatching(isPlayed && isGame);
        input.CatchMouse(isGame);
        enter(std::move(next));
      }
    }
    if (scene.movie && scene.movie->player->Now() != vexxed::MoviePlayer::State::Playing) {
      std::printf("The movie was %s after %.2f seconds. %s\n", scene.movie->player->Now() == vexxed::MoviePlayer::State::Skipped ? "skipped" : "shown",
                  static_cast<double>(scene.movie->player->Seconds()), scene.movie->player->Error().c_str());
      break;
    }
    if (frames == options.frames || (screenshotDone && !options.screenshot.empty()))
      break;
  }

  if (options.benchmark) {
    const auto summary = level->times.Summarize(FrameTimes::kKept);
    std::printf("\nBenchmark: %zu frames, %.0f drawing calls in each\n%s\n", summary.frames,
                static_cast<double>(drawingCalls) / static_cast<double>(std::max<std::size_t>(summary.frames, 1)),
                FrameTimes::Table(summary).c_str());
  }
  bool isRecorded = true;
  if (recorder) {
    while (recorder->Update() && aurora_begin_frame()) { // the last pictures are still on their way
      aurora_end_frame();
      aurora_update();
    }
    isRecorded = recorder->Close();
  }
  settings.Save();
  menuOutput.reset();
  output.reset(); // before Aurora closes SDL, and before its mixer is gone
  input.Rumble(false);
  std::printf("Closed after %ld frames\n", frames);
  aurora_shutdown();
  if (!options.screenshot.empty() && !screenshot.Saved()) {
    std::fprintf(stderr, "ERROR: The screenshot could not be saved\n");
    return 1;
  }
  if (!isRecorded) {
    std::fprintf(stderr, "ERROR: The clip could not be saved\n");
    return 1;
  }
  return 0;
}
