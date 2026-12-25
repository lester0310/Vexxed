// Vexxed: program entry. Opens a window through Aurora and shows a picture from the player's disc.
#include "files/game_disc.hpp"
#include "files/texture.hpp"
#include "video/picture.hpp"
#include "video/screenshot.hpp"

#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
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

struct Options {
  std::string disc;
  std::string texture;    // empty: the splash screen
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
    if (value == nullptr)
      return false;
    if (name == "--frames")
      options.frames = std::strtol(value, nullptr, 10);
    else if (name == "--texture")
      options.texture = value;
    else if (name == "--screenshot")
      options.screenshot = value;
    else
      return false;
    ++i;
  }
  return !options.disc.empty() || options.texture.empty();
}

std::optional<vexxed::Texture> LoadTexture(const std::string& disc, const std::string& name, std::string& error) {
  const auto image = vexxed::GameDisc::Open(disc, error);
  if (!image)
    return std::nullopt;
  const auto archive = image->OpenArchive(error);
  if (!archive)
    return std::nullopt;
  const auto* entry = archive->Find(name);
  const auto data = entry ? archive->Read(*entry) : std::nullopt;
  if (!data) {
    error = (entry ? "This file on the disc is damaged: " : "There is no such file on the disc: ") + name;
    return std::nullopt;
  }
  return vexxed::Texture::Parse(*data, error);
}

} // namespace

int main(int argc, char* argv[]) {
  Options options;
  if (!ReadOptions(argc, argv, options)) {
    std::fprintf(stderr, "Usage: vexxed [disc image] [--texture NAME] [--screenshot FILE.bmp] [--frames N]\n"
                         "  --texture     show this texture instead of the splash screen\n"
                         "  --screenshot  save the picture to a file, then close\n"
                         "  --frames      close after N frames\n");
    return 2;
  }

  const bool splash = options.texture.empty();
  std::optional<vexxed::Texture> texture;
  if (!options.disc.empty()) {
    std::string error;
    texture = LoadTexture(options.disc, splash ? kSplashScreen : options.texture, error);
    if (!texture) {
      std::fprintf(stderr, "ERROR: %s\n", error.c_str());
      return 1;
    }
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
  while (HandleEvents(paused)) {
    if (paused || !aurora_begin_frame())
      continue;
    GXSetCopyClear(GXColor{16, 24, 64, 255}, GX_MAX_Z24); // dark blue
    if (texture) {
      // The splash screen is stored as a square and fills the whole screen.
      const vexxed::Rectangle screen{0, 0, vexxed::kScreenWidth, vexxed::kScreenHeight};
      vexxed::DrawPicture(*texture, splash ? screen : vexxed::FitOnScreen(*texture));
    }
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
