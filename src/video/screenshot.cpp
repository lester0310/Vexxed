#include "screenshot.hpp"

#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <algorithm>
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

bool Screenshot::Take(std::vector<std::uint8_t>& rgba) {
  rgba.resize(std::size_t{m_width} * m_height * 4);
  AuroraReadbackDest result{kKey, rgba.data(), static_cast<u32>(rgba.size()), GX_FALSE};
  if (!AuroraReadbackGet(m_stream, &result, 1) || !result.found)
    return false;
  AuroraReadbackDestroyStream(m_stream);
  m_stream = 0;
  return true;
}

bool Screenshot::Finish(const std::string& path) {
  std::vector<std::uint8_t> rgba;
  if (!Take(rgba))
    return false;
  m_saved = WriteBmp(path, m_width, m_height, rgba);
  m_width = m_height = 0;
  return true;
}

Recorder::Recorder(const std::string& path, std::uint32_t soundRate)
    : m_pictures(path, std::ios::binary), m_sound(path + ".wav", std::ios::binary), m_soundRate(soundRate) {
  m_sound << std::string(44, '\0'); // the head, see Close
}

void Recorder::AddFrame() { m_isValid = m_waiting.emplace_back().Request() && m_isValid; }

void Recorder::AddSound(const std::vector<float>& leftAndRight) {
  for (const float value : leftAndRight) {
    const auto number = static_cast<std::int16_t>(std::clamp(value, -1.0f, 1.0f) * 32767);
    m_sound.put(static_cast<char>(number & 0xFF)).put(static_cast<char>(number >> 8));
  }
  m_soundBytes += static_cast<std::uint32_t>(leftAndRight.size() * 2);
}

bool Recorder::Update() {
  while (!m_waiting.empty()) {
    Screenshot& first = m_waiting.front();
    if (first.Requested()) {
      if (!first.Take(m_rgba))
        return true;
      m_pictures << "P7\nWIDTH " << first.Width() << "\nHEIGHT " << first.Height() << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
      m_pictures.write(reinterpret_cast<const char*>(m_rgba.data()), static_cast<std::streamsize>(m_rgba.size()));
    }
    m_waiting.pop_front();
  }
  return false;
}

bool Recorder::Close() {
  const auto put = [this](std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i)
      m_sound.put(static_cast<char>(value >> (8 * i) & 0xFF));
  };
  m_sound.seekp(0);
  m_sound << "RIFF";
  put(36 + m_soundBytes, 4);
  m_sound << "WAVEfmt ";
  put(16, 4);
  put(1, 2); // whole numbers
  put(2, 2); // left and right
  put(m_soundRate, 4);
  put(m_soundRate * 4, 4);
  put(4, 2);
  put(16, 2);
  m_sound << "data";
  put(m_soundBytes, 4);
  return m_isValid && m_pictures.flush() && m_sound.flush();
}

} // namespace vexxed
