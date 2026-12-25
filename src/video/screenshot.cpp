#include "screenshot.hpp"

#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <array>
#include <fstream>
#include <vector>

namespace vexxed {
namespace {

constexpr u64 kKey = 1;

bool WriteBmp(const std::string& path, std::uint32_t width, std::uint32_t height, const std::vector<std::uint8_t>& rgba) {
  constexpr std::uint32_t kHeader = 54;
  const std::uint32_t row = (width * 3 + 3) & ~3u;
  std::array<std::uint8_t, kHeader> head{'B', 'M'};
  const auto put = [&head](std::size_t at, std::uint32_t value) {
    for (int i = 0; i < 4; ++i)
      head[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
  };
  put(2, kHeader + row * height);
  put(10, kHeader);
  put(14, 40);
  put(18, width);
  put(22, height);
  put(26, 1 | 24u << 16); // one plane, 24 bits per pixel
  put(34, row * height);

  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char*>(head.data()), head.size());
  std::vector<std::uint8_t> line(row);
  for (std::uint32_t y = height; y-- > 0;) { // BMP starts with the bottom line
    const std::uint8_t* from = rgba.data() + std::size_t{y} * width * 4;
    for (std::uint32_t x = 0; x < width; ++x) {
      line[x * 3] = from[x * 4 + 2];
      line[x * 3 + 1] = from[x * 4 + 1];
      line[x * 3 + 2] = from[x * 4];
    }
    file.write(reinterpret_cast<const char*>(line.data()), row);
  }
  return static_cast<bool>(file.flush());
}

} // namespace

bool Screenshot::Request() {
  if (m_stream == 0)
    m_stream = AuroraReadbackCreateStream();
  u32 width = 0;
  u32 height = 0;
  if (!AuroraReadbackCaptureColor(m_stream, kKey, &width, &height))
    return false;
  m_width = width;
  m_height = height;
  return true;
}

bool Screenshot::Finish(const std::string& path) {
  std::vector<std::uint8_t> rgba(std::size_t{m_width} * m_height * 4);
  AuroraReadbackDest result{kKey, rgba.data(), static_cast<u32>(rgba.size()), GX_FALSE};
  if (!AuroraReadbackGet(m_stream, &result, 1) || !result.found)
    return false;
  m_saved = WriteBmp(path, m_width, m_height, rgba);
  AuroraReadbackDestroyStream(m_stream);
  m_stream = 0;
  m_width = m_height = 0;
  return true;
}

} // namespace vexxed
