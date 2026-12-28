// PNG texture decoding and GameCube RGBA8 tiling for loose-file and GLB mod assets.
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

namespace vexxed {

// Packs linear RGBA8 pixels (row-major, 4 bytes/pixel) into a GX RGBA8 texture with mipmaps.
// Dimensions over 1024 are box-downsampled to fit GX's 10-bit texture size fields.
Texture TileRgba8Texture(std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height);

// Decodes a PNG image from memory into a GX RGBA8 Texture.
std::optional<Texture> DecodePngTexture(std::span<const std::uint8_t> pngBytes, std::string& error);

// Creates a 4x4 solid RGBA8 texture.
Texture SolidColorTexture(std::array<std::uint8_t, 4> rgba);

// Searches registered mod folders (highest priority first) for `gamePath` with its file extension replaced by `newExtension`
// (for example, ".glb" for ".atf"/".mtf", or ".png" for ".tgax").
std::optional<std::filesystem::path> FindModOverride(const GameFiles& files, std::string_view gamePath,
                                                     std::string_view newExtension);

} // namespace vexxed
