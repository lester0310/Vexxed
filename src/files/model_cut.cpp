#include "model_cut.hpp"

#include "files/part_file.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace vexxed {
namespace {

using namespace vector_math;

constexpr std::size_t kHead = 3, kVertex = 10; // bytes: the kind and the number of vertices; five numbers, the position first
constexpr std::size_t kMostVertices = 65535;
constexpr std::uint8_t kFormat = 7, kQuads = 0x80, kTriangles = 0x90, kStrip = 0x98, kFan = 0xA0;

// The numbers of the vertices of each triangle, turned the same way as before
template <class Use> void ForEachTriangle(std::uint8_t kind, std::size_t count, const Use& use) {
  if (kind == kTriangles)
    for (std::size_t i = 0; i + 2 < count; i += 3)
      use(i, i + 1, i + 2);
  else if (kind == kStrip)
    for (std::size_t i = 0; i + 2 < count; ++i)
      i % 2 == 0 ? use(i, i + 1, i + 2) : use(i + 1, i, i + 2);
  else if (kind == kFan)
    for (std::size_t i = 1; i + 1 < count; ++i)
      use(0, i, i + 1);
  else if (kind == kQuads)
    for (std::size_t i = 0; i + 3 < count; i += 4) {
      use(i, i + 1, i + 2);
      use(i, i + 2, i + 3);
    }
}

} // namespace

ModelCut::ModelCut(const Model& model, const Matrix& place, const Vector& middle, const Vector& front) {
  constexpr float kThick = 0.1f; // of the closed rift itself
  // How far a point of the model is in front of the plane
  Vector inward{};
  float distance = -kThick;
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 3; ++column)
      inward[column] += front[row] * place[row][column];
    distance += front[row] * (place[row][3] - middle[row]);
  }
  for (std::size_t number = 0; number < model.strips.size(); ++number) {
    const Model::Strips& strips = model.strips[number];
    float least = distance, most = distance;
    for (std::size_t i = 0; i < 3; ++i) {
      least += std::min(inward[i] * strips.low[i], inward[i] * strips.high[i]);
      most += std::max(inward[i] * strips.low[i], inward[i] * strips.high[i]);
    }
    if (least >= 0 || most <= 0)
      continue; // LimitDrawing leaves out what is completely behind
    const Model::Vertices& set = model.vertices[strips.vertices];
    const auto isBehind = [&](const std::uint8_t* vertex) {
      const std::size_t index = Big16(vertex);
      float in = distance;
      for (std::size_t i = 0; i < 3; ++i)
        in += inward[i] * (set.shortPositions ? static_cast<float>(static_cast<std::int16_t>(Big16(&set.positions[index * 6 + i * 2]))) / 512
                                              : BigFloat(&set.positions[index * 12 + i * 4]));
      return in <= 0;
    };
    std::vector<std::uint8_t> kept; // only vertices, three for each triangle
    std::uint8_t format = 0;
    for (std::size_t at = 0; at < strips.commands.size();) {
      if (strips.commands[at] == 0) { // does nothing
        ++at;
        continue;
      }
      const std::uint8_t kind = strips.commands[at] & static_cast<std::uint8_t>(~kFormat);
      format = strips.commands[at] & kFormat;
      const std::size_t count = Big16(&strips.commands[at + 1]);
      const std::uint8_t* const vertices = &strips.commands[at + kHead];
      ForEachTriangle(kind, count, [&](std::size_t a, std::size_t b, std::size_t c) {
        const std::array corners{vertices + a * kVertex, vertices + b * kVertex, vertices + c * kVertex};
        if (!std::all_of(corners.begin(), corners.end(), isBehind))
          for (const std::uint8_t* corner : corners)
            kept.insert(kept.end(), corner, corner + kVertex);
      });
      at += kHead + count * kVertex;
    }
    Piece piece{number, {}};
    for (std::size_t from = 0; from < kept.size();) {
      const std::size_t count = std::min((kept.size() - from) / kVertex, kMostVertices);
      piece.commands.push_back(kTriangles | format);
      piece.commands.push_back(static_cast<std::uint8_t>(count >> 8));
      piece.commands.push_back(static_cast<std::uint8_t>(count));
      const auto first = kept.begin() + static_cast<std::ptrdiff_t>(from);
      piece.commands.insert(piece.commands.end(), first, first + static_cast<std::ptrdiff_t>(count * kVertex));
      from += count * kVertex;
    }
    if (piece.commands.empty())
      piece.commands.push_back(0); // does nothing
    m_pieces.push_back(std::move(piece));
  }
}

void ModelCut::Swap(Model& model) {
  for (Piece& piece : m_pieces)
    std::swap(model.strips[piece.number].commands, piece.commands);
}

} // namespace vexxed
