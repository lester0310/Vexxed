#include "mods/png_texture.hpp"

#include "files/mods.hpp"
#include "files/tree_archive.hpp"

#include <png.h>

#include <algorithm>
#include <csetjmp>
#include <cstring>
#include <vector>

namespace vexxed {
namespace {

constexpr std::uint32_t kMaxGxSide = 1024;

bool IsPowerOfTwo(std::uint32_t v) { return v != 0 && (v & (v - 1)) == 0; }

// Box-filters an RGBA8 image to targetWidth x targetHeight.
std::vector<std::uint8_t> ResizeRgba(std::span<const std::uint8_t> src, std::uint32_t sw, std::uint32_t sh,
                                     std::uint32_t dw, std::uint32_t dh) {
  std::vector<std::uint8_t> dst(std::size_t{dw} * dh * 4);
  for (std::uint32_t y = 0; y < dh; ++y) {
    const std::uint32_t y0 = (y * sh) / dh;
    const std::uint32_t y1 = std::max(y0 + 1, ((y + 1) * sh) / dh);
    for (std::uint32_t x = 0; x < dw; ++x) {
      const std::uint32_t x0 = (x * sw) / dw;
      const std::uint32_t x1 = std::max(x0 + 1, ((x + 1) * sw) / dw);
      std::uint32_t sum[4]{};
      std::uint32_t count = 0;
      for (std::uint32_t sy = y0; sy < y1; ++sy) {
        for (std::uint32_t sx = x0; sx < x1; ++sx) {
          const std::size_t idx = (std::size_t{sy} * sw + sx) * 4;
          for (int c = 0; c < 4; ++c)
            sum[c] += src[idx + c];
          ++count;
        }
      }
      const std::size_t out = (std::size_t{y} * dw + x) * 4;
      for (int c = 0; c < 4; ++c)
        dst[out + c] = static_cast<std::uint8_t>((sum[c] + count / 2) / count);
    }
  }
  return dst;
}

// Appends one RGBA8 mip level tiled into GameCube 4x4 blocks (32 bytes AR, then 32 bytes GB).
void AppendRgba8Level(const std::uint8_t* rgba, std::uint32_t width, std::uint32_t height,
                      std::vector<std::uint8_t>& out) {
  const std::size_t start = out.size();
  out.resize(start + TextureLevelSize(Texture::Format::RGBA8, width, height), 0);
  std::uint8_t* dst = out.data() + start;
  for (std::uint32_t top = 0; top < height; top += 4) {
    for (std::uint32_t left = 0; left < width; left += 4) {
      for (std::uint32_t i = 0; i < 16; ++i) {
        const std::uint32_t x = std::min(left + (i % 4), width - 1);
        const std::uint32_t y = std::min(top + (i / 4), height - 1);
        const std::uint8_t* px = rgba + (std::size_t{y} * width + x) * 4;
        dst[2 * i] = px[3];      // A
        dst[2 * i + 1] = px[0];  // R
        dst[32 + 2 * i] = px[1]; // G
        dst[32 + 2 * i + 1] = px[2]; // B
      }
      dst += 64;
    }
  }
}

struct MemoryReader {
  const std::uint8_t* data;
  std::size_t size;
  std::size_t offset;
};

void ReadPngFromMemory(png_structp png, png_bytep out, png_size_t length) {
  auto* reader = static_cast<MemoryReader*>(png_get_io_ptr(png));
  if (length > reader->size - reader->offset) {
    png_error(png, "unexpected end of PNG data");
    return;
  }
  std::memcpy(out, reader->data + reader->offset, length);
  reader->offset += length;
}

void IgnorePngWarning(png_structp, png_const_charp) {}

} // namespace

Texture TileRgba8Texture(std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height) {
  std::vector<std::uint8_t> current(rgba.begin(), rgba.end());
  if (width > kMaxGxSide || height > kMaxGxSide) {
    std::uint32_t nw = width, nh = height;
    if (nw >= nh) {
      nh = std::max<std::uint32_t>(1, static_cast<std::uint32_t>((std::uint64_t{nh} * kMaxGxSide + nw / 2) / nw));
      nw = kMaxGxSide;
    } else {
      nw = std::max<std::uint32_t>(1, static_cast<std::uint32_t>((std::uint64_t{nw} * kMaxGxSide + nh / 2) / nh));
      nh = kMaxGxSide;
    }
    current = ResizeRgba(current, width, height, nw, nh);
    width = nw;
    height = nh;
  }

  Texture texture;
  texture.format = Texture::Format::RGBA8;
  texture.width = static_cast<std::uint16_t>(width);
  texture.height = static_cast<std::uint16_t>(height);
  texture.levels = 0;

  const bool makeMips = IsPowerOfTwo(width) && IsPowerOfTwo(height);
  std::uint32_t w = width, h = height;
  for (;;) {
    AppendRgba8Level(current.data(), w, h, texture.pixels);
    ++texture.levels;
    if (!makeMips || (w == 1 && h == 1))
      break;
    const std::uint32_t nw = std::max<std::uint32_t>(1, w / 2);
    const std::uint32_t nh = std::max<std::uint32_t>(1, h / 2);
    current = ResizeRgba(current, w, h, nw, nh);
    w = nw;
    h = nh;
  }
  return texture;
}

std::optional<Texture> DecodePngTexture(std::span<const std::uint8_t> pngBytes, std::string& error) {
  if (pngBytes.size() < 8 || png_sig_cmp(pngBytes.data(), 0, 8) != 0) {
    error = "not a valid PNG file";
    return std::nullopt;
  }
  png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, IgnorePngWarning);
  if (!png) {
    error = "could not initialize PNG decoder";
    return std::nullopt;
  }
  png_infop info = png_create_info_struct(png);
  if (!info) {
    png_destroy_read_struct(&png, nullptr, nullptr);
    error = "could not allocate PNG info";
    return std::nullopt;
  }

  std::vector<std::uint8_t> rgba;
  std::vector<png_bytep> rows;
  if (setjmp(png_jmpbuf(png))) {
    png_destroy_read_struct(&png, &info, nullptr);
    error = "PNG image is damaged or unsupported";
    return std::nullopt;
  }

  MemoryReader reader{pngBytes.data(), pngBytes.size(), 0};
  png_set_read_fn(png, &reader, ReadPngFromMemory);
  png_read_info(png, info);

  const png_uint_32 width = png_get_image_width(png, info);
  const png_uint_32 height = png_get_image_height(png, info);
  const int bitDepth = png_get_bit_depth(png, info);
  const int colorType = png_get_color_type(png, info);

  if (width == 0 || height == 0 || width > 8192 || height > 8192) {
    png_destroy_read_struct(&png, &info, nullptr);
    error = "PNG image dimensions are out of range";
    return std::nullopt;
  }

  if (bitDepth == 16)
    png_set_strip_16(png);
  if (colorType == PNG_COLOR_TYPE_PALETTE)
    png_set_palette_to_rgb(png);
  if (colorType == PNG_COLOR_TYPE_GRAY && bitDepth < 8)
    png_set_expand_gray_1_2_4_to_8(png);
  if (png_get_valid(png, info, PNG_INFO_tRNS))
    png_set_tRNS_to_alpha(png);
  if (colorType == PNG_COLOR_TYPE_RGB || colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_PALETTE)
    png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
  if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA)
    png_set_gray_to_rgb(png);

  png_read_update_info(png, info);

  rgba.resize(std::size_t{width} * height * 4);
  rows.resize(height);
  for (png_uint_32 y = 0; y < height; ++y)
    rows[y] = rgba.data() + std::size_t{y} * width * 4;
  png_read_image(png, rows.data());
  png_destroy_read_struct(&png, &info, nullptr);

  return TileRgba8Texture(rgba, width, height);
}

Texture SolidColorTexture(std::array<std::uint8_t, 4> rgba) {
  std::array<std::uint8_t, 4 * 4 * 4> pixels{};
  for (std::size_t i = 0; i < 16; ++i)
    std::copy_n(rgba.begin(), 4, pixels.begin() + static_cast<std::ptrdiff_t>(i * 4));
  return TileRgba8Texture(pixels, 4, 4);
}

std::optional<std::filesystem::path> FindModOverride(const GameFiles& files, std::string_view gamePath,
                                                     std::string_view newExtension) {
  const auto& folders = files.ModFolders();
  if (folders.empty())
    return std::nullopt;
  std::string clean = CleanFileName(gamePath);
  const std::size_t dot = clean.find_last_of('.');
  const std::size_t slash = clean.find_last_of('\\');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
    return std::nullopt;
  clean.resize(dot);
  clean += newExtension;
  for (auto it = folders.rbegin(); it != folders.rend(); ++it) {
    if (const auto path = ResolveModPath(*it, clean)) {
      std::error_code ec;
      if (std::filesystem::is_regular_file(*path, ec))
        return path;
    }
  }
  return std::nullopt;
}

} // namespace vexxed
