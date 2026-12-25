#include "texture.hpp"

#include <algorithm>

namespace vexxed {
namespace {

constexpr std::size_t kHeaderSize = 32;
constexpr std::size_t kLevelSize = 8;
constexpr std::uint32_t kMaxSide = 1024; // the largest texture that the GameCube can use

std::uint32_t Big16(const std::uint8_t* p) { return std::uint32_t{p[0]} << 8 | p[1]; }
std::uint32_t Big32(const std::uint8_t* p) { return Big16(p) << 16 | Big16(p + 2); }

std::optional<Texture::Format> FormatFromFile(std::uint8_t format) {
  switch (format) {
  case 40: // no alpha
  case 43:
  case 44:
    return Texture::Format::RGBA8;
  case 46:
    return Texture::Format::I4;
  case 47:
    return Texture::Format::I8;
  case 48:
    return Texture::Format::CMPR;
  default:
    return std::nullopt;
  }
}

} // namespace

std::size_t TextureLevelSize(Texture::Format format, std::uint32_t width, std::uint32_t height) {
  const auto blocks = [&](std::uint32_t w, std::uint32_t h) { return std::size_t{(width + w - 1) / w} * ((height + h - 1) / h); };
  switch (format) {
  case Texture::Format::I4:
  case Texture::Format::CMPR:
    return blocks(8, 8) * 32;
  case Texture::Format::I8:
    return blocks(8, 4) * 32;
  case Texture::Format::RGBA8:
    return blocks(4, 4) * 64;
  }
  return 0;
}

std::optional<Texture> Texture::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  if (file.size() < kHeaderSize)
    return fail("the texture is too short");
  const std::uint8_t* head = file.data();
  const std::size_t size = Big32(head + 0x08);
  if (size > file.size() - kHeaderSize)
    return fail("the texture is cut off");
  if (Big32(head + 0x0C) != 0)
    return fail("textures with a palette are not supported");
  const auto format = FormatFromFile(head[0x1D]);
  if (!format)
    return fail("unknown texture format");

  Texture texture;
  texture.format = *format;
  texture.width = static_cast<std::uint16_t>(Big16(head + 0x10));
  texture.height = static_cast<std::uint16_t>(Big16(head + 0x12));
  if (texture.width == 0 || texture.height == 0 || texture.width > kMaxSide || texture.height > kMaxSide)
    return fail("the texture has an impossible size");

  const std::uint8_t* data = head + kHeaderSize;
  const std::uint32_t levels = head[0x1F];
  std::size_t start = 0;
  std::size_t end = 0;
  if (levels == 0) {
    end = TextureLevelSize(texture.format, texture.width, texture.height);
  } else {
    if (levels > 11 || levels * kLevelSize > size)
      return fail("the texture has an impossible number of levels");
    start = end = Big32(data);
    // GX expects each level right behind the one before, at half its size.
    for (std::uint32_t i = 0; i < levels; ++i) {
      const std::uint8_t* entry = data + i * kLevelSize;
      const std::uint32_t width = std::max(texture.width >> i, 1);
      const std::uint32_t height = std::max(texture.height >> i, 1);
      if (Big32(entry) != end || Big16(entry + 4) != width || Big16(entry + 6) != height)
        return fail("the texture has an unexpected table of levels");
      end += TextureLevelSize(texture.format, width, height);
      if (end > size)
        return fail("the texture is cut off");
    }
    texture.levels = levels;
  }
  if (end > size)
    return fail("the texture is cut off");
  texture.pixels.assign(data + start, data + end);
  return texture;
}

} // namespace vexxed
