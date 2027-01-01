// The graphics settings of the port. The original has none of them. Settings keeps them in a file. Without graphics.
//
// In the file there is a line for each: its name, a space, its value. What is not known or not allowed is left out, so a
// damaged file, or one of another version, can only bring back what is usual.
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

struct GraphicsSettings {
  bool isFullscreen = false;
  int windowWidth = 1280, windowHeight = 720;
  int shape = 0;           // of the picture, a number of kShapes. 0: that of the window, so a wide one shows more at both sides
  int lines = 0;           // that are drawn, whatever the size of the window; 0: as many as it has
  int mostFrames = 0;      // a second; 0: no limit
  bool waitsForScreen = true;
  int edgeSamples = 1;     // of each pixel at the edges of models: 1 or 4. It needs a new start.
  int textureSamples = 1;  // of textures that are seen from the side: 1, 8 or 16
  int shadowLines = 480;   // of the picture of Vexx's shadow. The original has 240.
  int moveDistance = 70;   // creatures farther away than this stand still, but only to look at
  int fieldOfView = 60;    // degrees from the top to the bottom of the picture, when Vexx is followed
  int brightness = 100;    // percent
  int bloom = 0;           // 0 off, 1 low, 2 high
  bool hasBlur = true;     // the traces and the blur of a few moments
  bool turnsReflections = false; // reflections turn with objects and characters. Those of the original stand still.
  bool hasLavaGlow = false; // "Glowing lights" in the menu: lava, fire, lamps and more light up what is near, which the original does not have
  int shake = 100;         // percent
  int shownNumbers = 0;    // 0 none, 1 the pictures a second, 2 also what each part of them costs
  std::string system;      // of the computer that draws, such as "vulkan"; empty: the best. It needs a new start.

  bool operator==(const GraphicsSettings&) const = default;

  static GraphicsSettings Parse(std::string_view text);
  std::string ToText() const;
};

// How good and how costly the picture is: these settings together
struct GraphicsQuality {
  int lines, edgeSamples, textureSamples, shadowLines, moveDistance;
};
// Like the original, low, medium (what is usual), high, highest
constexpr std::array<GraphicsQuality, 5> kQualities{{{480, 1, 1, 240, 70}, {720, 1, 1, 240, 70}, {0, 1, 1, 480, 70}, {0, 4, 16, 960, 140}, {2160, 4, 16, 1920, 1000}}};
void SetQuality(GraphicsSettings& settings, std::size_t number);
std::optional<std::size_t> FindQuality(const GraphicsSettings& settings); // nothing: they are mixed

// The values that a player can choose for one setting, from small to large
// Width divided by height. 21:9 screens are really 43:18.
constexpr std::array kShapes{0.0f, 4 / 3.0f, 3 / 2.0f, 16 / 10.0f, 16 / 9.0f, 43 / 18.0f, 32 / 9.0f};
constexpr std::array kShapeChoices{0, 1, 2, 3, 4, 5, 6};
constexpr std::array kLineChoices{0, 480, 720, 1080, 1440, 2160};
constexpr std::array kFrameChoices{0, 30, 60, 90, 120, 144, 165, 240};
constexpr std::array kEdgeChoices{1, 4};
constexpr std::array kTextureChoices{1, 8, 16};
constexpr std::array kShadowChoices{240, 480, 960, 1920};
constexpr std::array kDistanceChoices{70, 140, 1000};
constexpr std::array kBloomChoices{0, 1, 2};

} // namespace vexxed
