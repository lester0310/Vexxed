// Vexxed: program entry. Opens a window through Aurora and clears it each frame.
#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/gx.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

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

void DrawFrame() {
  const GXColor darkBlue{16, 24, 64, 255};
  GXSetCopyClear(darkBlue, GX_MAX_Z24);
}

} // namespace

// Usage: vexxed [--frames N]    N: close after N frames (used to test a build)
int main(int argc, char* argv[]) {
  long frameLimit = 0;
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::strcmp(argv[i], "--frames") == 0)
      frameLimit = std::strtol(argv[i + 1], nullptr, 10);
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

  bool paused = false;
  long frames = 0;
  while (HandleEvents(paused)) {
    if (paused || !aurora_begin_frame())
      continue;
    DrawFrame();
    aurora_end_frame();
    if (++frames == frameLimit)
      break;
  }

  std::printf("Closed after %ld frames\n", frames);
  aurora_shutdown();
  return 0;
}
