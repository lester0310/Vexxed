#include "mods/picture_file.hpp"

#include "files/mods.hpp"
#include "files/tree_archive.hpp"
#include "particles/hot_air.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_surface.h>
#include <png.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <utility>

namespace vexxed {
namespace {

constexpr std::uint32_t kMostChipSide = 1024, kMostSide = 8192;

bool IsPowerOfTwo(std::uint32_t v) { return v != 0 && (v & (v - 1)) == 0; }

// Each new pixel is the average of those that it covers.
PictureFile Resize(const PictureFile& in, std::uint32_t width, std::uint32_t height) {
  PictureFile out{width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
  for (std::uint32_t y = 0; y < height; ++y) {
    const std::uint32_t top = y * in.height / height, bottom = std::max(top + 1, (y + 1) * in.height / height);
    for (std::uint32_t x = 0; x < width; ++x) {
      const std::uint32_t left = x * in.width / width, right = std::max(left + 1, (x + 1) * in.width / width);
      std::array<std::uint32_t, 4> sum{};
      for (std::uint32_t row = top; row < bottom; ++row)
        for (std::uint32_t column = left; column < right; ++column)
          for (std::size_t c = 0; c < 4; ++c)
            sum[c] += in.pixels[(std::size_t{row} * in.width + column) * 4 + c];
      const std::uint32_t count = (bottom - top) * (right - left);
      for (std::size_t c = 0; c < 4; ++c)
        out.pixels[(std::size_t{y} * width + x) * 4 + c] = static_cast<std::uint8_t>((sum[c] + count / 2) / count);
    }
  }
  return out;
}

// Adds one size in the chip's own layout: blocks of 4x4 pixels, each 32 bytes of opacity and red, then 32 of green and blue.
void AddLevel(const PictureFile& in, std::vector<std::uint8_t>& out) {
  const std::size_t start = out.size();
  out.resize(start + TextureLevelSize(Texture::Format::RGBA8, in.width, in.height));
  std::uint8_t* block = out.data() + start;
  for (std::uint32_t top = 0; top < in.height; top += 4)
    for (std::uint32_t left = 0; left < in.width; left += 4, block += 64)
      for (std::uint32_t i = 0; i < 16; ++i) {
        const std::uint32_t x = std::min(left + i % 4, in.width - 1), y = std::min(top + i / 4, in.height - 1);
        const std::uint8_t* pixel = &in.pixels[(std::size_t{y} * in.width + x) * 4];
        block[2 * i] = pixel[3];
        block[2 * i + 1] = pixel[0];
        block[2 * i + 32] = pixel[1];
        block[2 * i + 33] = pixel[2];
      }
}

bool HasGoodSize(std::uint32_t width, std::uint32_t height, std::string& error) {
  if (width != 0 && height != 0 && width <= kMostSide && height <= kMostSide)
    return true;
  error = "the picture has " + std::to_string(width) + "x" + std::to_string(height) + " pixels, the most is " + std::to_string(kMostSide) + " on each side";
  return false;
}

std::optional<PictureFile> ReadPng(std::span<const std::uint8_t> file, std::string& error) {
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  PictureFile out;
  if (png_image_begin_read_from_memory(&image, file.data(), file.size())) {
    out.width = image.width;
    out.height = image.height;
    if (!HasGoodSize(out.width, out.height, error)) {
      png_image_free(&image);
      return std::nullopt;
    }
    image.format = PNG_FORMAT_RGBA;
    image.flags |= PNG_IMAGE_FLAG_16BIT_sRGB; // pictures with 16 bits hold the same colours as others
    out.pixels.resize(PNG_IMAGE_SIZE(image));
    if (png_image_finish_read(&image, nullptr, out.pixels.data(), 0, nullptr))
      return out;
  }
  error = std::string("the PNG picture is damaged: ") + image.message;
  png_image_free(&image);
  return std::nullopt;
}

std::optional<PictureFile> ReadJpeg(std::span<const std::uint8_t> file, std::string& error) {
  // The size is in the part that starts the picture: FF C0 to FF CF, but not C4, C8 and CC.
  PictureFile out;
  for (std::size_t at = 2; at + 9 < file.size() && file[at] == 0xFF;) {
    const std::uint8_t kind = file[at + 1];
    if (kind == 0xFF) { // only fills space
      ++at;
      continue;
    }
    if (kind >= 0xC0 && kind <= 0xCF && kind != 0xC4 && kind != 0xC8 && kind != 0xCC) {
      out.height = static_cast<std::uint32_t>(file[at + 5] << 8 | file[at + 6]);
      out.width = static_cast<std::uint32_t>(file[at + 7] << 8 | file[at + 8]);
      break;
    }
    at += 2 + static_cast<std::size_t>(file[at + 2] << 8 | file[at + 3]);
  }
  if (!HasGoodSize(out.width, out.height, error))
    return std::nullopt;
  out.pixels.resize(std::size_t{out.width} * out.height * 4);
  // SDL has a reader for JPEG, meant for cameras. For this format, the pitch is the size of the file.
  if (SDL_ConvertPixels(static_cast<int>(out.width), static_cast<int>(out.height), SDL_PIXELFORMAT_MJPG, file.data(), static_cast<int>(file.size()),
                        SDL_PIXELFORMAT_RGBA32, out.pixels.data(), static_cast<int>(out.width * 4)))
    return out;
  error = std::string("the JPEG picture is damaged: ") + SDL_GetError();
  return std::nullopt;
}

} // namespace

std::optional<PictureFile> PictureFile::Read(std::span<const std::uint8_t> file, std::string& error) {
  if (file.size() > 8 && file[0] == 0x89 && file[1] == 'P' && file[2] == 'N' && file[3] == 'G')
    return ReadPng(file, error);
  if (file.size() > 8 && file.size() < 0x40000000 && file[0] == 0xFF && file[1] == 0xD8)
    return ReadJpeg(file, error);
  error = "the picture is neither PNG nor JPEG";
  return std::nullopt;
}

std::vector<std::uint8_t> PictureFile::WritePng() const {
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  image.width = width;
  image.height = height;
  image.format = PNG_FORMAT_RGBA;
  png_alloc_size_t size = 0;
  std::vector<std::uint8_t> out;
  if (!png_image_write_to_memory(&image, nullptr, &size, 0, pixels.data(), 0, nullptr))
    return out;
  out.resize(size);
  if (!png_image_write_to_memory(&image, out.data(), &size, 0, pixels.data(), 0, nullptr))
    size = 0;
  out.resize(size);
  return out;
}

bool PictureFile::ShowsSame(const Texture& texture) const {
  if (texture.width != width || texture.height != height)
    return false;
  const ReadablePicture other(texture);
  const std::uint8_t* pixel = pixels.data();
  for (std::uint32_t y = 0; y < height; ++y)
    for (std::uint32_t x = 0; x < width; ++x, pixel += 4) {
      const auto color = other.At((static_cast<float>(x) + 0.5f) / static_cast<float>(width), (static_cast<float>(y) + 0.5f) / static_cast<float>(height));
      const bool isClear = pixel[3] == 0 && color[3] < 0.5f;
      for (std::size_t c = isClear ? 3 : 0; c < 4; ++c)
        if (std::fabs(color[c] - static_cast<float>(pixel[c])) > 1.5f)
          return false;
    }
  return true;
}

void PictureFile::TakeOpacity(const Texture& texture) {
  for (std::size_t i = 3; i < pixels.size(); i += 4)
    if (pixels[i] != 255)
      return;
  const ReadablePicture other(texture);
  std::uint8_t* pixel = pixels.data();
  for (std::uint32_t y = 0; y < height; ++y)
    for (std::uint32_t x = 0; x < width; ++x, pixel += 4) {
      const auto color = other.At((static_cast<float>(x) + 0.5f) / static_cast<float>(width), (static_cast<float>(y) + 0.5f) / static_cast<float>(height));
      pixel[3] = static_cast<std::uint8_t>(std::lround(std::clamp(color[3], 0.0f, 255.0f)));
    }
}

Texture PictureFile::ToTexture() const {
  const std::uint32_t longest = std::max(width, height);
  const auto fit = [&](std::uint32_t side) { return std::max(1u, (side * kMostChipSide + longest / 2) / longest); };
  PictureFile level = longest > kMostChipSide ? Resize(*this, fit(width), fit(height)) : *this;
  Texture texture;
  texture.format = Texture::Format::RGBA8;
  texture.width = static_cast<std::uint16_t>(level.width);
  texture.height = static_cast<std::uint16_t>(level.height);
  AddLevel(level, texture.pixels);
  if (IsPowerOfTwo(level.width) && IsPowerOfTwo(level.height))
    for (; level.width > 1 || level.height > 1; ++texture.levels) {
      level = Resize(level, std::max(1u, level.width / 2), std::max(1u, level.height / 2));
      AddLevel(level, texture.pixels);
    }
  return texture;
}

Texture SolidColorTexture(std::array<std::uint8_t, 4> rgba) {
  PictureFile picture{4, 4, {}};
  for (int i = 0; i < 16; ++i)
    picture.pixels.insert(picture.pixels.end(), rgba.begin(), rgba.end());
  return picture.ToTexture();
}

std::optional<std::vector<std::uint8_t>> ReadWholeFile(const std::filesystem::path& path, std::string& error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    error = "the file cannot be opened";
    return std::nullopt;
  }
  return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(in), {}};
}

std::optional<std::filesystem::path> FindModOverride(const GameFiles& files, std::string_view gamePath, std::string_view newExtension) {
  const std::string own = CleanFileName(gamePath);
  const std::size_t dot = own.rfind('.');
  if (dot == std::string::npos || own.find('\\', dot) != std::string::npos)
    return std::nullopt;
  const std::string other = own.substr(0, dot) + std::string(newExtension);
  const auto find = [](const std::filesystem::path& folder, const std::string& name) {
    auto path = ResolveModPath(folder, name);
    std::error_code error;
    return path && std::filesystem::is_regular_file(*path, error) ? path : std::nullopt;
  };
  const auto& folders = files.ModFolders();
  for (auto folder = folders.rbegin(); folder != folders.rend(); ++folder) {
    if (auto path = find(*folder, other))
      return path;
    if (find(*folder, own))
      return std::nullopt; // GameFiles reads that one
  }
  return std::nullopt;
}

} // namespace vexxed
