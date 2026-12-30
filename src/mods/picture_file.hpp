// Reads .png and .jpg pictures, for mods, and turns them into textures for the graphics chip.
#pragma once

#include "files/game_files.hpp"
#include "files/texture.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

struct PictureFile {
  std::uint32_t width = 0, height = 0;
  std::vector<std::uint8_t> pixels; // red, green, blue and opacity, row by row from the top

  // The contents say which kind of file it is. Returns nothing, and a message in `error`, if it cannot be read.
  static std::optional<PictureFile> Read(std::span<const std::uint8_t> file, std::string& error);

  std::vector<std::uint8_t> WritePng() const; // empty if there is no memory for it

  // Whether the largest size of the texture shows the same. Where both are clear, the colour does not matter.
  bool ShowsSame(const Texture& texture) const;

  // If this picture is opaque everywhere, takes the opacity of the texture, in its own size.
  void TakeOpacity(const Texture& texture);

  // With all smaller sizes if the sides are powers of two. A picture with a side over 1024, the most that the chip knows, gets smaller.
  Texture ToTexture() const;
};

// A 4x4 texture of one colour.
Texture SolidColorTexture(std::array<std::uint8_t, 4> rgba);

std::optional<std::vector<std::uint8_t>> ReadWholeFile(const std::filesystem::path& path, std::string& error);

// Finds a file of a mod that takes the place of `gamePath` in another format: `newExtension` is for example ".glb" for a model.
// The mod with the highest priority wins. Within one mod, the new format wins over the game's own.
std::optional<std::filesystem::path> FindModOverride(const GameFiles& files, std::string_view gamePath, std::string_view newExtension);

} // namespace vexxed
