#include "app/program.hpp"

#include "app/frame_overlay.hpp"
#include "app/level_change.hpp"
#include "app/menu_part.hpp"
#include "app/options.hpp"
#include "app/settings_keeper.hpp"
#include "audio/sound_output.hpp"
#include "files/game_files.hpp"
#include "input/camera_input.hpp"
#include "input/input_script.hpp"
#include "app/disc_change.hpp"
#include "menu/menus.hpp"
#include "movies/movie_screen.hpp"
#include "scene/assets.hpp"
#include "scene/characters.hpp"
#include "scene/creature_looks.hpp"
#include "scene/creature_things_part.hpp"
#include "scene/draw_scene.hpp"
#include "scene/game_values.hpp"
#include "scene/reactions_part.hpp"
#include "scene/scene.hpp"
#include "scene/sky_part.hpp"
#include "scene/small_game_part.hpp"
#include "scene/stage_part.hpp"
#include "scene/vexx_part.hpp"
#include "scene/water_part.hpp"
#include "video/app_icon.hpp"
#include "video/camera.hpp"
#include "video/camera_path.hpp"
#include "video/draw_budget.hpp"
#include "video/fog.hpp"
#include "video/frame_times.hpp"
#include "video/lights.hpp"
#include "video/model.hpp"
#include "video/picture.hpp"
#include "video/picture_effects.hpp"
#include "video/screenshot.hpp"
#include "video/text.hpp"

#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/gfx.h>
#include <aurora/imgui.h>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {
namespace {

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
bool HandleEvents(bool& paused, vexxed::CameraInput& input, MenuPart* menus) {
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
      if (menus && event->sdl.type == SDL_EVENT_DROP_FILE && event->sdl.drop.data)
        menus->Drop(event->sdl.drop.data);
      break;
    default:
      break;
    }
  }
  return true;
}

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

float DrawScene(const Options& options, Scene& scene, long frame, float seconds, const vexxed::CameraControls& controls,
                float passed) {
  if (scene.movie) {
    if (controls.confirm)
      scene.movie->player->Skip();
    scene.movie->player->Update(options.screenshot.empty() ? passed : 0);
    vexxed::DrawMovie(*scene.movie->player);
    return 1.0f;
  }
  const float real = passed;
  passed = scene.time.Advance(real);
  seconds -= scene.time.Lost();
  const float degrees = options.turn + std::fmod(static_cast<float>(frame) / 60 * options.turnSpeed, 360.0f);
  if (scene.model)
    vexxed::DrawModel(*scene.model, scene.modelTextures, degrees, seconds);
  float tuneBrightness = scene.picture || scene.model || scene.character || scene.effect ? 1.0f : vexxed::LevelTuning{}.Factor();
  if (!scene.level.empty() || !scene.levelCharacters.empty()) {
    if (controls.changeWalls && (!scene.vexx || scene.isFlying)) { // while playing, this button attacks
      scene.wallsStopCamera = !scene.wallsStopCamera;
      std::printf("Walls %s the camera\n", scene.wallsStopCamera ? "stop" : "do not stop");
      std::fflush(stdout);
    }
    if (controls.changeModel && scene.vexx && scene.cheats) { // also while a scene has the controller
      scene.cheats->movieModel = !scene.cheats->movieModel;
      std::printf("Vexx has %s model\n", scene.cheats->movieModel ? "the movies'" : "his usual");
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
      vexxed::SetUpInnerCamera(scene.vexx->play.View(), FarthestView(scene), view, static_cast<float>(scene.Graphics().fieldOfView));
    } else {
      SetUpLevelCamera(options, scene, degrees, controls, passed, view);
    }
    if (scene.menus && scene.reactions)
      SetUpMenuCamera(scene, view);
    if (scene.path)
      vexxed::SetUpInnerCamera(scene.path->At(seconds).View(), FarthestView(scene), view);
    MoveCharacters(scene, seconds);
    scene.water.Update(scene.level, seconds);
    if (scene.creatures)
      PoseCreatures(scene, passed);
    if (scene.smallGame.Active() && !scene.isFlying)
      scene.smallGame.Update(scene, passed);
    if (scene.reactions && scene.vexx && !scene.menus && !scene.isFlying)
      UpdateLife(scene);
    if (scene.reactions) {
      scene.sky.MoveSuns(*scene.reactions, view);
      UpdateReactions(scene, passed, view);
    }
    if (scene.reactions && scene.vexx && !scene.menus)
      FindWay(scene);
    if (scene.creatures)
      UpdateThings(scene, passed);
    if (scene.reactions && scene.vexx && !scene.menus && !scene.isFlying && !scene.path)
      UpdateStage(scene, controls, passed, real, view);
    KeepDrawnCamera(scene, view);
    std::optional<vexxed::LevelLights> lights; // of this frame
    {
      const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Drawing);
      if (!scene.showsSolids && !scene.paintings.Empty() && scene.reactions) {
        std::array<f32, 7> projection;
        GXGetProjectionv(projection.data());
        const float fieldOfView = 2 * std::atan(1 / projection[3]) * (180 / 3.14159265f);
        const vexxed::Matrix camera = ToMatrix(view);
        if (scene.paintings.Draw(scene.reactions->Links(), scene.level, scene.levelCharacters, scene.effects.get(), camera, seconds))
          vexxed::SetUpInnerCamera(camera, FarthestView(scene), view, fieldOfView);
      }
      if (!scene.showsSolids)
        DrawBehind(scene, view, seconds);
      vexxed::SetFog(scene.reactions ? scene.reactions->Links().Fog() : scene.links ? scene.links->fog : vexxed::LevelFog());
      if (scene.reactions)
        vexxed::SetLights(*(lights = scene.reactions->Links().Lights()), view);
      if (scene.smallGame.Active() && scene.vexx)
        scene.smallGame.PlacePoints(scene.vexx->play.Get().position, view);
      DrawShadows(scene, lights ? &*lights : nullptr, view, seconds);
      if (!scene.showsSolids) {
        scene.sky.Draw(view, passed);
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
      scene.hits.Restore(scene.levelCharacters);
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
      vexxed::DrawPictureEffects(scene.pictureEffects, real, scene.Graphics().hasBlur, scene.Graphics().bloom);
    if (scene.hud && !scene.isFlying && !scene.path)
      UpdateHud(scene, real);
    if (scene.widgets && !scene.isFlying && !scene.path && !scene.showsSolids)
      scene.widgets->Draw(real, false);
    for (const vexxed::ScreenFlash& flash : scene.flashes.Get())
      vexxed::DrawColor(flash.color, flash.StrengthFrom(CameraPosition(view)));
    scene.flashes.Update(real);
    if (scene.stage && !scene.isFlying && !scene.path)
      scene.stage->Draw();
    tuneBrightness = !scene.showsSolids ? (lights ? lights->Tuning().Factor() : vexxed::LevelTuning{}.Factor()) : 1.0f;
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
    tuneBrightness = vexxed::LevelTuning{}.Factor();
  }
  return tuneBrightness;
}

} // namespace

int RunProgram(int argc, char* argv[]) {
  Options options;
  if (!ReadOptions(argc, argv, options)) {
    std::fprintf(stderr, "Usage: vexxed [disc image or game folder] [--texture NAME | --text NAME [--line N] | --model NAME [--turn DEGREES] |\n"
                         "              --effect NAME | --movie NAME [--language NAME] [--time SECONDS]]\n"
                         "              [--animation NAME [--expression NAME] [--time SECONDS]] | --level NAME [--play | --inside] [--collision]\n"
                         "              [--turn DEGREES] [--hour H] | --level NAME --benchmark] [--times]\n"
                         "              [--sound NAME] [--silent] [--no-bars] [--screenshot FILE.bmp] [--frames N]\n"
                         "  Without a path, use the installed game or set it up from your disc image.\n"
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
                         "  --headless    open no window and play no sound; use it with --screenshot or --frames\n"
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

  if (!vexxed::FindGame(options))
    return 0;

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
  level->graphics = &settings.graphics;
  level->cheats = &settings.cheats;
  level->leftBehind = &settings.leftBehind;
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
  if (info.window)
    vexxed::SetAppIcon(info.window);
  std::printf("Vexxed %s: window %ux%u, graphics backend %d\n", VEXXED_VERSION, info.windowSize.width,
              info.windowSize.height, static_cast<int>(info.backend));

  // The GameCube's graphics commands go through this memory
  static constexpr u32 kFifoSize = 256 * 1024;
  std::vector<std::uint8_t> fifo(kFifoSize + 32);
  void* fifoStart = fifo.data();
  std::size_t fifoSpace = fifo.size();
  GXInit(std::align(32, kFifoSize, fifoStart, fifoSpace), kFifoSize);

  if (menus)
    menus->OfferGraphics(settings.graphics, SettingsKeeper::FindChoices(info.window), &settings.controls, &settings.cheats);
  if (!options.screenshot.empty() || !options.record.empty() || options.benchmark)
    AuroraSetDrawsBlocking(true); // otherwise the first frames can be empty
  // ShowSplashScreen: display the front-end splash image on interactive startup before menus draw.
  if (menus && options.screenshot.empty() && !options.benchmark && !script && options.record.empty() && options.frames == 0) {
    std::string splashErr;
    if (const auto splash = LoadTexture(menuPart->files, kSplashScreen, splashErr)) {
      for (int i = 0; i < 2; ++i) {
        vexxed::FitToWindow();
        if (!aurora_begin_frame()) break;
        GXSetCopyClear({0, 0, 0, 255}, GX_MAX_Z24);
        vexxed::SetUpFlatDrawing();
        vexxed::DrawPicture(*splash, vexxed::FitOnScreen(*splash));
        aurora_end_frame();
      }
    }
  }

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
      const auto playing = scene.sounds->player.Play(*scene.sounds->first);
      if (playing != 0 && scene.sounds->player.CategoryOf(*scene.sounds->first) == vexxed::SoundInfo::Category::Music)
        scene.sounds->level.SetInitialMusic(*scene.sounds->first, playing, scene.sounds->firstFollowUp.value_or(0));
      std::printf("Sound %d%s\n", *scene.sounds->first, playing != 0 ? "" : " cannot be played");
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
  bool paused = false, controllerBanner = false;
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
    if (menus)
      menus->ClosePopup();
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
      isClosed = !HandleEvents(paused, input, menuPart.get()) || isClosed;
      if (isClosed || paused || std::chrono::steady_clock::now() < next)
        continue;
      next = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>(vexxed::LoadingScreen::kStep));
      vexxed::FitToWindow();
      if (!aurora_begin_frame())
        continue;
      GXSetCopyClear({0, 0, 0, 255}, GX_MAX_Z24);
      vexxed::DrawColor({0, 0, 0}, 1);
      loadingScreen->Draw(language);
      vexxed::Brighten(vexxed::LevelTuning{}.Factor());
      vexxed::Brighten(static_cast<float>(settings.graphics.brightness) / 100);
      aurora_end_frame();
    }
    input.Read(); // what the player did in this time does not count
    return result.get();
  };
  while (!isClosed && HandleEvents(paused, input, menuPart.get())) {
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
      vexxed::StartDrawBudget();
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
    bool isUsed = false, unpluggedNow = false; // the player does something
    const auto controls = [&] {
      input.SetSettings(settings.controls);
      const auto read = isStill ? vexxed::CameraControls{} : script ? script->At(frames == 0 ? -1 : now - step, now) : input.Read();
      if (read.toggleFullscreen && !options.benchmark)
        settings.graphics.isFullscreen = !settings.graphics.isFullscreen;
      unpluggedNow = unpluggedNow || read.controllerUnplugged;
      isUsed = read.IsActive() || (read.menu & ~vexxed::MenuButton::kPause) != 0 || (!read.controllerUnplugged && read.menu != 0);
      return read;
    };
    lastSeconds = passed.count();
    if (scene.sounds)
      scene.sounds->player.Update(step);
    if (menuPart && menuPart->sounds) {
      menuPart->sounds->mixer.SetPaused(false);
      menuPart->sounds->player.Update(step);
    }
    float tuneBrightness = 1.0f;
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
        menus->Open(kPauseMenuPath);
      KeepHeart(scene, menus);
      scene.hasGameOver = true;
      if (std::exchange(scene.isGameOver, false))
        menus->Open(kGameOver);
      if (wasOpen || menus->IsOpen())
        input = {};
      input.changePlaying = false;
      if (scene.reactions && (scene.menus || (scene.vexx && wasOpen))) // what the menus have changed
        scene.reactions->ShareSaved(menus->saved);
      if (scene.vexx && !scene.menus && !menus->StopsWorld())
        menus->AddPlayedTime(step);
      tuneBrightness = DrawScene(options, scene, levelFrames, now - levelStart, input, menus->StopsWorld() ? 0 : step);
      if (scene.reactions && (!menus->IsOpen() || (scene.vexx && !scene.menus)))
        menus->saved = scene.reactions->Links().Saved();
      if (menuPart->movie) {
        vexxed::DrawMovie(*menuPart->movie); // the menus lie over it
        tuneBrightness = 1.0f;
      }
      menus->Draw(step, levelFrames == 0);
    } else if (options.benchmark)
      tuneBrightness = DrawScene(options, scene, levelFrames, static_cast<float>(frames) * kBenchmarkStep, BenchmarkControls(frames), kBenchmarkStep);
    else
      tuneBrightness = DrawScene(options, scene, levelFrames, options.time + (isStill ? 0 : now - levelStart), controls(), step);
    if (!menus)
      KeepHeart(scene, nullptr);
    scene.rumble.Watch(isUsed, step);
    input.Rumble((!menus || (!menus->IsOpen() && AllowsRumble(menus->saved))) && scene.rumble.Update(step));
    if (tuneBrightness > 1)
      vexxed::Brighten(tuneBrightness);
    const float brightness = static_cast<float>(settings.graphics.brightness) / 100;
    vexxed::Brighten(brightness);
    if (brightness < 1)
      vexxed::DrawColor({0, 0, 0}, 1 - brightness);
    if ((scene.showsTimes || settings.graphics.shownNumbers == 2) && !(menus && menus->ShowsGraphics())) // the table would cover the page
      DrawTimes(scene.times);
    else if (settings.graphics.shownNumbers != 0)
      DrawRate(scene.times);
    if (input.ShowsPosition() && scene.vexx) DrawPosition(scene.vexx->play.Get(), scene.levelFile);
    DrawControllerUnplugged(controllerBanner, unpluggedNow, input.HasController(), isUsed, menus ? menus->language : static_cast<int>(options.language.value_or(vexxed::Language::English)));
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
    if (!settings.cheats.warpLevel.empty() && !options.benchmark) {
      std::string warp = std::exchange(settings.cheats.warpLevel, {});
      if (menus)
        menus->WarpTo(std::move(warp));
      else
        scene.door = Scene::Door{std::move(warp), ""};
    }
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
      scene.behind.reset(); // waits for a level that still loads and uses the lists
      if (isBackground) // the main menu: another game comes next. The old level still points to its list.
        for (auto& [level, left] : settings.leftBehind)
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
      next->graphics = &settings.graphics;
      next->cheats = &settings.cheats;
      next->leftBehind = &settings.leftBehind;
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
  // A level behind a rift may still load. It uses the settings, which would be gone before it.
  level->behind.reset();
  levelBefore.reset();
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

} // namespace vexxed
