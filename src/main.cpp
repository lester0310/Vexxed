// Vexxed: program entry. Opens a window through Aurora and shows a picture from the player's disc.
#include "animation/pose.hpp"
#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/font.hpp"
#include "files/game_disc.hpp"
#include "files/game_files.hpp"
#include "files/game_text.hpp"
#include "files/level.hpp"
#include "files/model.hpp"
#include "files/texture.hpp"
#include "video/camera.hpp"
#include "video/character.hpp"
#include "video/material.hpp"
#include "video/model.hpp"
#include "video/picture.hpp"
#include "video/screenshot.hpp"
#include "video/text.hpp"

#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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
bool HandleEvents(bool& paused) {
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
    default:
      break;
    }
  }
  return true;
}

constexpr char kSplashScreen[] = "data/textures/frontend/splashscreen.tgax";
constexpr char kFont[] = "data/fonts/jinx24font.fnt"; // the default font: the first one in the game's fontindex.txt

struct Options {
  std::string disc;
  std::string texture;    // empty: the splash screen
  std::string text;       // a text file to show instead of a picture
  std::string model;      // a model to show instead of a picture
  std::string animation;  // moves the model
  std::string level;      // a level to show instead of a picture
  bool inside = false;    // look at the level from where Vexx starts
  float time = 0;         // where the animation starts, in seconds
  float turn = 0;         // degrees that the model is turned at the start
  long line = 1;          // number of its first text to show
  std::string screenshot; // empty: none
  long frames = 0;        // 0: until the window is closed
};

bool ReadOptions(int argc, char* argv[], Options& options) {
  for (int i = 1; i < argc; ++i) {
    const std::string name = argv[i];
    const char* value = i + 1 < argc ? argv[i + 1] : nullptr;
    if (name.rfind("--", 0) != 0) {
      options.disc = name;
      continue;
    }
    if (name == "--inside") { // the only one without a value
      options.inside = true;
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
    else if (name == "--animation")
      options.animation = value;
    else if (name == "--time")
      options.time = std::strtof(value, nullptr);
    else if (name == "--turn")
      options.turn = std::strtof(value, nullptr);
    else if (name == "--line")
      options.line = std::strtol(value, nullptr, 10);
    else if (name == "--screenshot")
      options.screenshot = value;
    else
      return false;
    ++i;
  }
  return !options.disc.empty() || (options.texture.empty() && options.text.empty() && options.model.empty() &&
                                    options.level.empty());
}

// What the window shows.
struct Scene {
  std::optional<vexxed::Texture> picture;
  std::optional<vexxed::Font> font;
  std::optional<vexxed::Texture> fontTexture;
  std::string text;
  std::optional<vexxed::Model> model;
  std::optional<vexxed::Character> character;
  std::vector<vexxed::Character::Vertex> characterVertices; // as they are at this moment
  std::optional<vexxed::Animation> animation;
  std::vector<vexxed::Texture> modelTextures;
  std::vector<vexxed::PlacedModel> level; // the ground first
  std::optional<vexxed::Level::Start> start;
  std::array<float, 3> levelLow{}, levelHigh{}; // corners of the box that the camera shows
};

std::optional<vexxed::Texture> LoadTexture(vexxed::GameFiles& files, const std::string& name, std::string& error) {
  const auto data = files.Read(name, error);
  return data ? vexxed::Texture::Parse(*data, error) : std::nullopt;
}

// Several models of a level use the same texture.
using TextureCache = std::map<std::string, vexxed::Texture>;

std::vector<vexxed::Texture> LoadTextures(vexxed::GameFiles& files, const std::vector<std::string>& names, TextureCache& cache) {
  std::vector<vexxed::Texture> textures;
  for (const std::string& name : names) {
    auto found = cache.find(name);
    if (found == cache.end()) {
      std::string error;
      auto texture = LoadTexture(files, name, error);
      if (!texture) {
        std::fprintf(stderr, "WARNING: %s is drawn white: %s\n", name.c_str(), error.c_str());
        texture = vexxed::WhiteTexture();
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
    // The camera shows this box.
    vexxed::FindBox(*scene.character, *scene.animation, scene.character->low, scene.character->high);
  }
  TextureCache cache;
  scene.modelTextures = LoadTextures(files, scene.model ? scene.model->textureNames : scene.character->textureNames, cache);
  return true;
}

// The box around the ground. Some levels have an empty ground: then the box around all objects.
void FindLevelBox(Scene& scene) {
  const auto isEmpty = [](const vexxed::Model& model) { return model.strips.empty() && model.triangles.empty(); };
  const bool hasGround = !isEmpty(scene.level[0].model);
  bool first = true;
  for (const auto& [model, textures, places] : scene.level) {
    if (isEmpty(model))
      continue;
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
    if (hasGround)
      return;
  }
}

bool LoadLevel(vexxed::GameFiles& files, const Options& options, Scene& scene, std::string& error) {
  const auto read = [&](const std::string& name, std::string& message) { return files.Read(name, message); };
  const auto level = vexxed::Level::Load(options.level, read, error);
  if (!level)
    return false;
  std::vector<std::string> names; // of the different models, the ground first
  std::map<std::string, std::vector<vexxed::Matrix>> places;
  for (const auto& object : level->objects) {
    auto& list = places[object.model];
    if (list.empty())
      names.push_back(object.model);
    list.push_back(object.place);
  }
  TextureCache cache;
  std::size_t characters = 0;
  for (const std::string& name : names) {
    const auto data = files.Read(name, error);
    if (data && vexxed::Model::HasSkeleton(*data)) {
      characters += places[name].size();
      continue;
    }
    auto model = data ? vexxed::Model::Parse(*data, error) : std::nullopt;
    if (!model) {
      std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
      continue;
    }
    auto textures = LoadTextures(files, model->textureNames, cache);
    scene.level.push_back({std::move(*model), std::move(textures), std::move(places[name])});
  }
  if (scene.level.empty()) {
    error = "This level has nothing to show.";
    return false;
  }
  FindLevelBox(scene);
  scene.start = level->start;
  if (options.inside && !scene.start) {
    error = "This level has no starting point, so it can only be shown from outside.";
    return false;
  }
  std::printf("Level: %zu objects with %zu different models. Not shown: %zu hidden objects, %zu characters\n",
              level->objects.size() - characters, scene.level.size(), level->hidden, characters);
  return true;
}

bool LoadScene(const Options& options, Scene& scene, std::string& error) {
  const auto disc = vexxed::GameDisc::Open(options.disc, error);
  auto archive = disc ? disc->OpenArchive(error) : std::nullopt;
  if (!archive)
    return false;
  vexxed::GameFiles files(std::move(*archive));
  if (!options.model.empty())
    return LoadModel(files, options, scene, error);
  if (!options.level.empty())
    return LoadLevel(files, options, scene, error);
  if (!options.text.empty())
    return LoadText(files, options, scene, error);
  scene.picture = LoadTexture(files, options.texture.empty() ? kSplashScreen : options.texture, error);
  return scene.picture.has_value();
}

void DrawScene(const Options& options, Scene& scene, long frame, float seconds) {
  const float degrees = options.turn + static_cast<float>(frame % 720) * 0.5f;
  if (scene.model)
    vexxed::DrawModel(*scene.model, scene.modelTextures, degrees);
  if (!scene.level.empty()) {
    Mtx view;
    if (options.inside) {
      constexpr float kEyes = 1.5f; // a little higher than Vexx
      const auto& [x, y, z] = scene.start->position;
      vexxed::SetUpStandingCamera({x, y + kEyes, z}, scene.start->degrees + 180 + degrees, view);
    } else {
      vexxed::SetUpCamera(scene.levelLow, scene.levelHigh, degrees, view, 10);
    }
    vexxed::DrawModels(scene.level, view);
  }
  if (scene.character) {
    if (scene.animation)
      vexxed::MoveVertices(*scene.character, vexxed::PoseBones(*scene.character, *scene.animation, seconds),
                           scene.characterVertices);
    // Turned by 180 degrees, because they face away from the camera
    vexxed::DrawCharacter(*scene.character, scene.characterVertices, scene.modelTextures, degrees + 180);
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

} // namespace

int main(int argc, char* argv[]) {
  Options options;
  if (!ReadOptions(argc, argv, options)) {
    std::fprintf(stderr, "Usage: vexxed [disc image] [--texture NAME | --text NAME [--line N] | --model NAME [--turn DEGREES]\n"
                         "              [--animation NAME [--time SECONDS]] | --level NAME [--inside] [--turn DEGREES]]\n"
                         "              [--screenshot FILE.bmp] [--frames N]\n"
                         "  --texture     show this texture instead of the splash screen\n"
                         "  --text        show the texts of this file, in the game's font\n"
                         "  --line        start with text number N\n"
                         "  --model       show this 3D model, turning slowly\n"
                         "  --level       show this level (.atr), turning slowly\n"
                         "  --inside      look around from where Vexx starts\n"
                         "  --animation   move the model like this\n"
                         "  --time        start the animation at this moment\n"
                         "  --turn        start with the model or level turned this far\n"
                         "  --screenshot  save the picture to a file, then close\n"
                         "  --frames      close after N frames\n");
    return 2;
  }

  Scene scene;
  std::string error;
  if (!options.disc.empty() && !LoadScene(options, scene, error)) {
    std::fprintf(stderr, "ERROR: %s\n", error.c_str());
    return 1;
  }

  AuroraConfig config{};
  config.appName = "Vexxed";
  config.vsync = true;
  config.windowWidth = 1024; // 4:3, and small enough for a laptop screen
  config.windowHeight = 768;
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

  if (!options.screenshot.empty())
    AuroraSetDrawsBlocking(true); // otherwise the first frames can be empty

  vexxed::Screenshot screenshot;
  bool screenshotDone = options.screenshot.empty();
  bool paused = false;
  long frames = 0;
  const auto start = std::chrono::steady_clock::now();
  while (HandleEvents(paused)) {
    if (paused || !aurora_begin_frame())
      continue;
    GXSetCopyClear(GXColor{16, 24, 64, 255}, GX_MAX_Z24); // dark blue
    // A screenshot shows exactly the moment that --time says.
    const std::chrono::duration<float> passed = std::chrono::steady_clock::now() - start;
    DrawScene(options, scene, frames, options.time + (options.screenshot.empty() ? passed.count() : 0));
    ++frames;
    if (!screenshotDone) {
      if (screenshot.Requested())
        screenshotDone = screenshot.Finish(options.screenshot);
      else if (frames > 2) // the first frame has not been cleared yet
        screenshot.Request();
    }
    aurora_end_frame();
    if (frames == options.frames || (screenshotDone && !options.screenshot.empty()))
      break;
  }

  std::printf("Closed after %ld frames\n", frames);
  aurora_shutdown();
  if (!options.screenshot.empty() && !screenshot.Saved()) {
    std::fprintf(stderr, "ERROR: The screenshot could not be saved\n");
    return 1;
  }
  return 0;
}
