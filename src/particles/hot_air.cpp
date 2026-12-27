#include "hot_air.hpp"

#include "files/vector.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace vexxed {

using namespace vector_math;

namespace {

using Pixel = std::array<std::uint8_t, 4>;

Pixel From565(unsigned value) {
  const auto widen = [](unsigned part, int bits) { return static_cast<std::uint8_t>(part << (8 - bits) | part >> (2 * bits - 8)); };
  return {widen(value >> 11, 5), widen(value >> 5 & 63, 6), widen(value & 31, 5), 255};
}

// Four by four pixels: two colors, and for each pixel which mixture of them
void ReadCmpr(const std::uint8_t* in, const auto& set) {
  const unsigned first = in[0] << 8 | in[1], second = in[2] << 8 | in[3];
  std::array<Pixel, 4> colors = {From565(first), From565(second)};
  for (std::size_t i = 0; i < 3; ++i) {
    const int a = colors[0][i], b = colors[1][i];
    colors[2][i] = static_cast<std::uint8_t>(first > second ? (a * 5 + b * 3) / 8 : (a + b) / 2);
    colors[3][i] = static_cast<std::uint8_t>(first > second ? (a * 3 + b * 5) / 8 : (a + b) / 2);
  }
  colors[2][3] = 255;
  colors[3][3] = first > second ? 255 : 0;
  for (int i = 0; i < 16; ++i)
    set(i % 4, i / 4, colors[in[4 + i / 4] >> (6 - 2 * (i % 4)) & 3]);
}

struct Seen { // a quad, seen from the camera
  Vector corner, right, up; // the lower left corner, and the ways to the two next to it
  Vector normal;
};

// Where the look through this place meets the quad: parts of its two ways
std::optional<std::array<float, 2>> Meet(const Seen& quad, const Vector& look) {
  const float slope = Dot(quad.normal, look), size = Dot(quad.normal, quad.normal);
  if (std::fabs(slope) < 1e-9f || size <= 0)
    return std::nullopt;
  const float distance = Dot(quad.normal, quad.corner) / slope;
  if (distance <= 0)
    return std::nullopt;
  const Vector inside = look * distance - quad.corner;
  return std::array{Dot(Cross(inside, quad.up), quad.normal) / size, Dot(Cross(quad.right, inside), quad.normal) / size};
}

} // namespace

ReadablePicture::ReadablePicture(const Texture& texture) : m_width(texture.width), m_height(texture.height), m_pixels(static_cast<std::size_t>(m_width) * m_height) {
  if (texture.pixels.size() < TextureLevelSize(texture.format, texture.width, texture.height))
    return;
  const std::uint8_t* in = texture.pixels.data();
  const auto set = [&](int x, int y, const Pixel& pixel) {
    if (x < m_width && y < m_height)
      m_pixels[static_cast<std::size_t>(y * m_width + x)] = pixel;
  };
  const bool isSmall = texture.format == Texture::Format::RGBA8;
  const int wide = isSmall ? 4 : 8, high = texture.format == Texture::Format::I8 || isSmall ? 4 : 8;
  for (int top = 0; top < m_height; top += high)
    for (int left = 0; left < m_width; left += wide) {
      const auto each = [&](const auto& read) {
        for (int i = 0; i < wide * high; ++i)
          set(left + i % wide, top + i / wide, read(i));
      };
      const auto gray = [](int value) { return Pixel{static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value)}; };
      switch (texture.format) {
      case Texture::Format::I4: each([&](int i) { return gray((in[i / 2] >> (i % 2 == 0 ? 4 : 0) & 15) * 17); }); in += 32; break;
      case Texture::Format::I8: each([&](int i) { return gray(in[i]); }); in += 32; break;
      case Texture::Format::RGBA8: each([&](int i) { return Pixel{in[2 * i + 1], in[32 + 2 * i], in[32 + 2 * i + 1], in[2 * i]}; }); in += 64; break;
      case Texture::Format::CMPR:
        for (int part = 0; part < 4; ++part, in += 8)
          ReadCmpr(in, [&](int x, int y, const Pixel& pixel) { set(left + part % 2 * 4 + x, top + part / 2 * 4 + y, pixel); });
        break;
      }
    }
}

std::array<float, 4> ReadablePicture::At(float right, float down) const {
  const float x = std::clamp(right * static_cast<float>(m_width) - 0.5f, 0.0f, static_cast<float>(m_width - 1));
  const float y = std::clamp(down * static_cast<float>(m_height) - 0.5f, 0.0f, static_cast<float>(m_height - 1));
  const int left = static_cast<int>(x), top = static_cast<int>(y);
  const float partX = x - static_cast<float>(left), partY = y - static_cast<float>(top);
  std::array<float, 4> out{};
  for (int i = 0; i < 4; ++i) {
    const Pixel& pixel = m_pixels[static_cast<std::size_t>(std::min(top + i / 2, m_height - 1) * m_width + std::min(left + i % 2, m_width - 1))];
    const float weight = (i % 2 == 0 ? 1 - partX : partX) * (i / 2 == 0 ? 1 - partY : partY);
    for (std::size_t channel = 0; channel < 4; ++channel)
      out[channel] += weight * pixel[channel];
  }
  return out;
}

std::vector<HotAir::Grid> HotAir::Bend(std::span<const ParticleWorld::Quad> quads, std::span<const ReadablePicture* const> pictures, const Matrix& view,
                                       const Projection& projection) {
  constexpr float kNearest = 0.05f;   // metres
  constexpr float kGray = 128;
  constexpr float kPixels = 0.1f;     // each step of the color moves the picture so far, on the screen of the console,
  constexpr float kWidth = 640, kHeight = 448; // which is so large
  constexpr std::size_t kMostTogether = 24;    // with more of them, each bends the picture alone
  const auto& [scaleX, middleX, scaleY, middleY, depthScale, depthMove] = projection;

  std::vector<Seen> seen;
  std::vector<std::size_t> numbers;
  for (std::size_t i = 0; i < quads.size(); ++i) {
    std::array<Vector, 4> corners;
    std::transform(quads[i].corners.begin(), quads[i].corners.end(), corners.begin(), [&](const Vector& corner) { return Transform(view, corner); });
    if (std::any_of(corners.begin(), corners.end(), [](const Vector& corner) { return corner[2] > -kNearest; }))
      continue;
    const Vector right = corners[1] - corners[0], up = corners[3] - corners[0];
    seen.push_back({corners[0], right, up, Cross(right, up)});
    numbers.push_back(i);
  }

  // How far the picture moves where the camera looks through this place, in steps of the color
  const auto add = [&](std::size_t which, const std::array<float, 2>& part, std::array<float, 2>& moved) {
    if (part[0] < 0 || part[0] > 1 || part[1] < 0 || part[1] > 1)
      return;
    const ParticleWorld::Quad& quad = quads[numbers[which]];
    const auto color = pictures[numbers[which]]->At(quad.left + (quad.right - quad.left) * part[0], quad.bottom + (quad.top - quad.bottom) * part[1]);
    const float opacity = color[3] / 255 * quad.color[3] / 255;
    for (std::size_t i = 0; i < 2; ++i) {
      const float value = color[i] * quad.color[i] / 255;
      if (quad.blend == Particle::Blend::Normal)
        moved[i] += (value - kGray - moved[i]) * opacity;
      else
        moved[i] = std::clamp(moved[i] + (quad.blend == Particle::Blend::Add ? value : -value) * opacity, -kGray, kGray - 1);
    }
  };

  // The movement across is measured in heights, so that a wider picture does not stretch it.
  const float shape = scaleX > 0 ? scaleY / scaleX : 1;
  std::vector<Grid> out(seen.size());
  for (std::size_t which = 0; which < seen.size(); ++which) {
    for (std::size_t i = 0; i < out[which].size(); ++i) {
      const std::array<float, 2> part = {static_cast<float>(i % (kCells + 1)) / kCells, static_cast<float>(i / (kCells + 1)) / kCells};
      const Vector place = seen[which].corner + seen[which].right * part[0] + seen[which].up * part[1];
      std::array<float, 2> moved{};
      if (seen.size() > kMostTogether) {
        add(which, part, moved);
      } else { // where they lie over each other, all of them show the same
        for (std::size_t other = 0; other < seen.size(); ++other)
          if (const auto there = other == which ? std::optional(part) : Meet(seen[other], place))
            add(other, *there, moved);
      }
      Corner& corner = out[which][i];
      const float far = -place[2];
      corner.x = (scaleX * place[0] + middleX * place[2]) / far;
      corner.y = (scaleY * place[1] + middleY * place[2]) / far;
      corner.depth = (depthScale * place[2] + depthMove) / far;
      corner.right = (corner.x + 1) / 2 + moved[0] * kPixels / kWidth * (4.0f / 3) / shape;
      corner.down = (1 - corner.y) / 2 + moved[1] * kPixels / kHeight;
    }
  }
  return out;
}

} // namespace vexxed
