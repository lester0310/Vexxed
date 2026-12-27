#include "water_surface.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace vexxed {
namespace {

using Bytes = std::vector<std::uint8_t>;

void Put16(Bytes& out, std::size_t value) {
  out.push_back(static_cast<std::uint8_t>(value >> 8));
  out.push_back(static_cast<std::uint8_t>(value));
}

void PutFloat(std::uint8_t* out, float value) {
  const auto bits = std::bit_cast<std::uint32_t>(value);
  for (int i = 0; i < 4; ++i)
    out[i] = static_cast<std::uint8_t>(bits >> (24 - 8 * i));
}

} // namespace

// CWaterActor::Setup and CreateWaterSurfaces
WaterSurface::WaterSurface(const Settings& settings, float sizeX, float sizeZ, const std::function<bool(const Vector&)>& isWater, std::minstd_rand& random)
    : m_settings(settings) {
  const auto count = [&](float size, float other) { // of patches along a side
    const float part = size < other ? size / other : 1;
    return static_cast<std::size_t>(std::clamp(std::floor(settings.tesselation * part + 0.5f) / 16, 4.0f, 32.0f)) - 1;
  };
  const std::size_t countX = count(sizeX, sizeZ), countZ = count(sizeZ, sizeX);
  m_stepX = 1 / static_cast<float>(countX);
  m_stepZ = 1 / static_cast<float>(countZ);
  for (std::size_t z = 0; z < countZ; ++z) {
    const float cornerZ = static_cast<float>(z) * m_stepZ - 0.5f;
    const auto isThere = [&](std::size_t x) { return isWater({(static_cast<float>(x) + 0.5f) * m_stepX - 0.5f, 0, cornerZ + m_stepZ / 2}); };
    bool isHere = isThere(0);
    for (std::size_t x = 0; x < countX; ++x) {
      const bool isNext = isThere(x + 1); // also beyond the last one, as in the original
      if (isHere || isNext)
        m_patches.push_back({static_cast<float>(x) * m_stepX - 0.5f, cornerZ});
      isHere = isNext;
    }
  }
  std::uniform_real_distribution<float> any(0, 1);
  for (float& phase : m_phases)
    phase = any(random);
}

void WaterSurface::Build(Model& model) const {
  constexpr std::uint8_t kSquares = 0x80 | Model::kVertexFormat;
  std::array<std::uint8_t, 4> color{255, 255, 255, 255};
  if (!model.vertices.empty() && model.vertices[0].colors.size() >= 4)
    std::copy_n(model.vertices[0].colors.begin(), 4, color.begin());

  Model::Vertices points;
  const std::size_t count = m_patches.size() * kSide * kSide;
  points.positions.resize(count * 12);
  points.normals.resize(count * 3);
  points.colors.reserve(count * 4);
  for (auto& set : points.coordinates)
    set.resize(count * 8);
  model.strips.clear();
  model.triangles.clear();
  std::size_t point = 0;
  for (const auto& [cornerX, cornerZ] : m_patches) {
    const std::size_t first = point;
    for (std::size_t row = 0; row < kSide; ++row) {
      for (std::size_t column = 0; column < kSide; ++column, ++point) {
        const float u = static_cast<float>(column) / kCells, v = static_cast<float>(row) / kCells;
        PutFloat(&points.positions[point * 12], cornerX + u * m_stepX);
        PutFloat(&points.positions[point * 12 + 8], cornerZ + v * m_stepZ);
        points.colors.insert(points.colors.end(), color.begin(), color.end());
        for (auto& set : points.coordinates) {
          PutFloat(&set[point * 8], u);
          PutFloat(&set[point * 8 + 4], v);
        }
      }
    }
    Model::Strips strips;
    strips.low = {cornerX, -m_settings.height, cornerZ};
    strips.high = {cornerX + m_stepX, m_settings.height, cornerZ + m_stepZ};
    strips.commands.reserve(3 + kCells * kCells * 4 * 10);
    strips.commands.push_back(kSquares);
    Put16(strips.commands, kCells * kCells * 4);
    for (std::size_t row = 0; row < kCells; ++row)
      for (std::size_t column = 0; column < kCells; ++column)
        for (const std::size_t corner : {std::size_t{0}, kSide, kSide + 1, std::size_t{1}})
          for (int list = 0; list < 5; ++list) // position, normal, color and two sets of coordinates
            Put16(strips.commands, first + row * kSide + column + corner);
    model.strips.push_back(std::move(strips));
  }
  model.vertices.clear();
  model.vertices.push_back(std::move(points));
  model.low = {-0.5f, -m_settings.height, -0.5f};
  model.high = {0.5f, m_settings.height, 0.5f};
  Move(model, 0);
}

// UpdateWaterPosition. The original adds a whole number to a counter of one byte in each frame, and never less than 1.
void WaterSurface::Move(Model& model, float seconds) const {
  constexpr float kFrames = 60;
  const float each = std::max(1.0f, std::floor(m_settings.viscosity * 256 / kFrames)) / 256;
  const float turns = std::fmod(seconds * kFrames * each, 1.0f);

  // The patches repeat, so the last row and column are the first ones again.
  std::array<std::array<float, kCells>, kCells> heights{};
  for (std::size_t row = 0; row < kCells; row += 2)
    for (std::size_t column = 0; column < kCells; column += 2)
      heights[row][column] = std::cos((m_phases[row / 2 * (kCells / 2) + column / 2] + turns) * 2 * std::numbers::pi_v<float>);
  for (std::size_t row = 0; row < kCells; row += 2)
    for (std::size_t column = 1; column < kCells; column += 2)
      heights[row][column] = (heights[row][column - 1] + heights[row][(column + 1) % kCells]) / 2;
  for (std::size_t row = 1; row < kCells; row += 2)
    for (std::size_t column = 0; column < kCells; ++column)
      heights[row][column] = (heights[row - 1][column] + heights[(row + 1) % kCells][column]) / 2;

  struct Point {
    std::array<std::uint8_t, 4> height;
    std::array<std::uint8_t, 3> normal;
  };
  std::array<Point, kSide * kSide> points;
  for (std::size_t i = 0; i < points.size(); ++i) {
    const std::size_t row = i / kSide % kCells, column = i % kSide % kCells;
    PutFloat(points[i].height.data(), heights[row][column] * m_settings.height);
    // Not a mistake here: the original takes the slope along z for x and the other way round, and it does not make it smaller with the waves.
    const float x = heights[(row + 1) % kCells][column] - heights[(row + kCells - 1) % kCells][column];
    const float z = heights[row][(column + 1) % kCells] - heights[row][(column + kCells - 1) % kCells];
    const float scale = 64 / std::sqrt(x * x + z * z + 1); // 64 is 1 in the normals of a model
    const auto part = [](float value) { return static_cast<std::uint8_t>(static_cast<std::int8_t>(std::lround(value))); };
    points[i].normal = {part(scale * x), part(scale), part(scale * z)};
  }
  Model::Vertices& out = model.vertices[0];
  for (std::size_t i = 0; i < out.Count(); ++i) {
    const Point& point = points[i % points.size()];
    std::copy(point.height.begin(), point.height.end(), out.positions.begin() + static_cast<std::ptrdiff_t>(i * 12 + 4));
    std::copy(point.normal.begin(), point.normal.end(), out.normals.begin() + static_cast<std::ptrdiff_t>(i * 3));
  }
}

} // namespace vexxed
