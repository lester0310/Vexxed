#include "model.hpp"

#include "part_file.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace vexxed {
namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr std::uint32_t kFixed = 1;
constexpr std::uint32_t kWithSkeleton = 2;
constexpr std::uint32_t kNoMaterial = 0xFFFFFFFFu;

// Type of the model, or 0 if the file is not a model.
std::uint32_t ModelType(const std::vector<Part>& parts) {
  if (parts.size() < 2 || parts[0].name != "FILE" || parts[1].name != "MESH")
    return 0;
  const Part* type = FindPart(parts, 1, "TYPE");
  return type && type->size >= 4 ? Big32(type->data) : 0;
}

std::uint32_t ModelType(const Bytes& file) {
  std::string error;
  const auto parts = ParseParts(file, error);
  return parts ? ModelType(*parts) : 0;
}

// The game makes the colours of the vertices brighter when it loads a model.
std::array<std::uint8_t, 256> MakeBrighter() {
  std::array<std::uint8_t, 256> table{};
  for (int i = 0; i < 256; ++i) {
    const int value = static_cast<int>(std::pow(static_cast<float>(i), 1.2f));
    table[static_cast<std::size_t>(i)] =
        static_cast<std::uint8_t>(std::clamp(value + static_cast<int>(static_cast<float>(255 - value) * 0.3f), 0, 255));
  }
  return table;
}

void BrightenColor(std::uint8_t* color) {
  static const auto kTable = MakeBrighter();
  for (int i = 0; i < 3; ++i)
    color[i] = kTable[color[i]];
}

// A list of `width` values per vertex. Some lists have spare bytes at the end, which the game ignores.
bool ReadList(const Part* part, std::size_t width, bool hasShortMark, bool& isShort, Bytes& out) {
  std::size_t head = hasShortMark ? 8 : 4;
  if (part == nullptr || part->size < head)
    return false;
  if (hasShortMark) {
    isShort = Big32(part->data) != 0;
    width *= isShort ? 2 : 4;
  }
  const std::size_t count = Big32(part->data + head - 4);
  if (count > (part->size - head) / width)
    return false;
  out.assign(part->data + head, part->data + head + count * width);
  return true;
}

// The graphics chip reads whatever the commands say, so every number must be inside the lists.
bool CheckCommands(const Bytes& commands, const Model::Vertices& vertices) {
  const std::array<std::size_t, 5> limits = {
      vertices.positions.size() / (vertices.shortPositions ? 6 : 12), vertices.normals.size() / 3, vertices.colors.size() / 4,
      vertices.coordinates[0].size() / (vertices.shortCoordinates[0] ? 4 : 8),
      vertices.coordinates[1].size() / (vertices.shortCoordinates[1] ? 4 : 8)};
  constexpr std::uint8_t kNothing = 0;
  constexpr std::uint8_t kStrip = 0x98 | Model::kVertexFormat;
  constexpr std::size_t kVertexSize = 2 * limits.size();
  for (std::size_t at = 0; at < commands.size();) {
    if (commands[at] == kNothing) {
      ++at;
      continue;
    }
    if (commands[at] != kStrip || commands.size() - at < 3)
      return false;
    const std::size_t count = Big16(&commands[at + 1]);
    at += 3;
    if (count > (commands.size() - at) / kVertexSize)
      return false;
    for (std::size_t i = 0; i < count * limits.size(); ++i, at += 2) {
      if (Big16(&commands[at]) >= limits[i % limits.size()])
        return false;
    }
  }
  return true;
}

bool ReadMaterials(const std::vector<Part>& parts, Model& model) {
  const Part* group = FindPart(parts, 1, "MTRL");
  if (group == nullptr)
    return true;
  const int parent = static_cast<int>(group - parts.data());
  std::vector<Model::Layer> layers;
  std::vector<std::vector<Model::Layer>> stages;
  // The parts name each other by number, so read them in this order.
  const auto each = [&](std::string_view name, auto&& read) {
    return std::all_of(parts.begin(), parts.end(),
                       [&](const Part& part) { return part.parent != parent || part.name != name || read(part); });
  };
  return each("TXTR", [&](const Part& part) {
    model.textureNames.push_back(part.data ? NameOnDisc(part.data, part.size) : "");
    return true;
  }) && each("TXST", [&](const Part& part) {
    if (part.size < 44)
      return false;
    Model::Layer layer;
    layer.coordinates = Big32(part.data) == 1 ? 1 : 0;
    layer.texture = static_cast<std::int32_t>(Big32(part.data + 4));
    layer.opacity = BigFloat(part.data + 16);
    layer.kind = Big32(part.data + 20);
    layer.scaleU = BigFloat(part.data + 36);
    layer.scaleV = BigFloat(part.data + 40);
    layers.push_back(layer);
    return layer.texture >= -1 && layer.texture < static_cast<int>(model.textureNames.size()) &&
           std::isfinite(layer.opacity) && std::isfinite(layer.scaleU) && std::isfinite(layer.scaleV);
  }) && each("RNST", [&](const Part& part) {
    const std::size_t count = part.size >= 4 ? Big32(part.data) : 0;
    if (count > 4 || part.size < 4 + count * 4)
      return false;
    auto& stage = stages.emplace_back();
    for (std::size_t i = 0; i < count; ++i) {
      const std::size_t number = Big32(part.data + 4 + i * 4);
      if (number >= layers.size())
        return false;
      stage.push_back(layers[number]);
    }
    return true;
  }) && each("MTRL", [&](const Part& part) {
    if (part.size < 20 || Big32(part.data + 8) > 2 || Big32(part.data + 12) == 0 || Big32(part.data + 16) >= stages.size())
      return false;
    model.materials.push_back({(Big32(part.data) & 1) != 0, static_cast<Model::Blending>(Big32(part.data + 8)),
                               stages[Big32(part.data + 16)]});
    return true;
  });
}

// 39 numbers of 4 bytes: one that is not used, positions, colours, both texture coordinates, normals, centre, two spare.
Model::Triangle ReadTriangle(const std::uint8_t* data, std::size_t material) {
  const auto number = [&](std::size_t i) { return BigFloat(data + i * 4); };
  Model::Triangle triangle;
  triangle.material = material;
  for (std::size_t i = 0; i < 3; ++i) {
    auto& corner = triangle.corners[i];
    corner.position = {number(1 + i * 3), number(2 + i * 3), number(3 + i * 3)};
    std::copy_n(data + (10 + i) * 4, 4, corner.color.begin());
    corner.coordinates[0] = {number(13 + i * 2), number(14 + i * 2)};
    corner.coordinates[1] = {number(19 + i * 2), number(20 + i * 2)};
    corner.normal = {number(25 + i * 3), number(26 + i * 3), number(27 + i * 3)};
  }
  triangle.center = {number(34), number(35), number(36)};
  return triangle;
}

} // namespace

bool Model::IsModel(const Bytes& file) { return ModelType(file) != 0; }
bool Model::HasSkeleton(const Bytes& file) { return ModelType(file) == kWithSkeleton; }

std::optional<Model> Model::Parse(const Bytes& file, std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  const auto parts = ParseParts(file, error);
  if (!parts)
    return std::nullopt;
  const std::uint32_t type = ModelType(*parts);
  if (type == kWithSkeleton)
    return fail("models with a skeleton cannot be read yet");
  if (type != kFixed)
    return fail("this is not a model");

  Model model;
  if (!ReadMaterials(*parts, model))
    return fail("the model has a damaged material");

  std::map<std::uint32_t, std::size_t> sets;
  for (std::size_t i = 0; i < parts->size(); ++i) {
    if ((*parts)[i].name != "VARY" || (*parts)[i].parent != 1)
      continue;
    const auto find = [&](std::string_view name) { return FindPart(*parts, static_cast<int>(i), name); };
    Vertices vertices;
    const Part* id = find("ID");
    bool unused = false;
    if (id == nullptr || id->size < 4 || !ReadList(find("POS"), 3, true, vertices.shortPositions, vertices.positions) ||
        !ReadList(find("UV0"), 2, true, vertices.shortCoordinates[0], vertices.coordinates[0]) ||
        !ReadList(find("UV1"), 2, true, vertices.shortCoordinates[1], vertices.coordinates[1]) ||
        !ReadList(find("RGBA"), 4, false, unused, vertices.colors) || !ReadList(find("NORM"), 3, false, unused, vertices.normals))
      return fail("the model has a damaged list of vertices");
    for (std::size_t color = 0; color < vertices.colors.size(); color += 4)
      BrightenColor(&vertices.colors[color]);
    sets.emplace(Big32(id->data), model.vertices.size());
    model.vertices.push_back(std::move(vertices));
  }

  for (std::size_t i = 0; i < parts->size(); ++i) {
    const Part& part = (*parts)[i];
    if (part.name != "GEOM" && part.name != "AGEO")
      continue;
    const auto find = [&](std::string_view name) { return FindPart(*parts, static_cast<int>(i), name); };
    const Part* material = find("MTRL");
    if (material == nullptr || material->size < 4)
      return fail("a piece of the model has no material");
    const std::size_t number = Big32(material->data);
    if (number == kNoMaterial)
      continue; // a shape that only helped the developers: the game does not draw it
    if (number >= model.materials.size())
      return fail("a piece of the model uses a material that does not exist");
    if (part.name == "GEOM") {
      const auto set = material->size >= 8 ? sets.find(Big32(material->data + 4)) : sets.end();
      const Part* commands = find("STRP");
      // The game's code also knows a TRIS part here, but no model on the disc has one.
      if (set == sets.end() || commands == nullptr || find("TRIS") != nullptr)
        return fail("a piece of the model is incomplete");
      Strips strips{number, set->second, Bytes(commands->data, commands->data + commands->size)};
      if (!CheckCommands(strips.commands, model.vertices[strips.vertices]))
        return fail("a piece of the model uses vertices that do not exist");
      model.strips.push_back(std::move(strips));
    } else {
      constexpr std::size_t kTriangleSize = 39 * 4;
      const Part* count = find("SIZE");
      const Part* triangles = find("TRIS");
      if (count == nullptr || count->size < 4 || triangles == nullptr || Big32(count->data) > triangles->size / kTriangleSize)
        return fail("a piece of the model is incomplete");
      for (std::size_t t = 0; t < Big32(count->data); ++t) {
        model.triangles.push_back(ReadTriangle(triangles->data + t * kTriangleSize, number));
      }
    }
  }
  if (model.strips.empty() && model.triangles.empty())
    return model; // some objects have nothing to show, and then the size means nothing
  const Part* top = FindPart(*parts, 1, "NODE");
  const Part* box = top ? FindPart(*parts, static_cast<int>(top - parts->data()), "BBOX") : nullptr;
  if (box == nullptr || box->size < 24)
    return fail("the model has no size");
  for (std::size_t i = 0; i < 3; ++i) {
    model.low[i] = BigFloat(box->data + i * 4);
    model.high[i] = BigFloat(box->data + 12 + i * 4);
    if (!std::isfinite(model.low[i]) || !std::isfinite(model.high[i]) || model.low[i] > model.high[i])
      return fail("the model has an impossible size");
  }
  return model;
}

} // namespace vexxed
