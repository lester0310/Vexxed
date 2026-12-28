#include "mods/glb_parse.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace vexxed::glb {
namespace {

using namespace vector_math;

std::uint32_t Little32(const std::uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24; }
std::uint16_t Little16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | p[1] << 8); }

constexpr int kByte = 5120, kUnsignedByte = 5121, kShort = 5122, kUnsignedShort = 5123, kUnsignedInt = 5125, kFloat = 5126;

std::size_t SizeOf(int component) {
  switch (component) {
  case kByte:
  case kUnsignedByte: return 1;
  case kShort:
  case kUnsignedShort: return 2;
  case kUnsignedInt:
  case kFloat: return 4;
  default: return 0;
  }
}

int ReadComponent(const Json& accessor) {
  const auto kind = GetIndex(accessor, "componentType");
  return kind && *kind <= kFloat ? static_cast<int>(*kind) : 0;
}

std::size_t PartsOf(const std::string& type) {
  return type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : type == "MAT4" ? 16 : 0;
}

float ToFloat(const std::uint8_t* p, int component, bool isNormalized) {
  const auto part = [&](float value, float most) { return isNormalized ? std::max(value / most, -1.0f) : value; };
  switch (component) {
  case kByte: return part(static_cast<std::int8_t>(*p), 127);
  case kUnsignedByte: return part(*p, 255);
  case kShort: return part(static_cast<std::int16_t>(Little16(p)), 32767);
  case kUnsignedShort: return part(Little16(p), 65535);
  case kUnsignedInt: return static_cast<float>(Little32(p));
  default: {
    const float value = std::bit_cast<float>(Little32(p));
    return std::isfinite(value) ? value : 0;
  }
  }
}

std::uint32_t ToWhole(const std::uint8_t* p, int component) {
  return component == kUnsignedByte ? *p : component == kUnsignedShort ? Little16(p) : Little32(p);
}

// Where the entries of a list are
struct Entries {
  std::span<const std::uint8_t> bytes;
  std::size_t step = 0;

  static std::optional<Entries> Find(const Document& document, const Json& from, std::size_t size, std::size_t count) {
    const auto view = GetIndex(from, "bufferView");
    const auto bytes = view ? document.ReadView(*view) : std::nullopt;
    const std::size_t start = GetIndex(from, "byteOffset").value_or(0);
    const std::size_t step = view ? GetIndex(Get(Get(document.json, "bufferViews"), *view), "byteStride").value_or(size) : size;
    if (!bytes || start > bytes->size() || step < size || step > 4096 || (count - 1) * step + size > bytes->size() - start)
      return std::nullopt;
    return Entries{bytes->subspan(start), step};
  }
};

// Reads a list of numbers. Programs may store only the entries that are not zero: Blender does so for shape keys.
template <typename Number, typename Convert>
std::optional<std::vector<Number>> ReadList(const Document& document, std::optional<std::size_t> number, std::size_t parts, Convert&& convert) {
  constexpr std::size_t kMost = 16 * 1024 * 1024; // entries; a list without data could name any count
  const Json& accessor = number ? Get(Get(document.json, "accessors"), *number) : Get(document.json, "accessors");
  const auto count = GetIndex(accessor, "count");
  const int component = ReadComponent(accessor);
  const std::size_t each = SizeOf(component), size = each * parts;
  if (!number || !count || *count == 0 || *count > kMost || size == 0 || PartsOf(GetText(accessor, "type")) != parts)
    return std::nullopt;
  std::vector<Number> out(*count * parts);
  const auto copy = [&](const Entries& from, std::size_t entry, std::size_t to) {
    for (std::size_t i = 0; i < parts; ++i)
      out[to * parts + i] = convert(from.bytes.data() + entry * from.step + i * each, component);
  };
  if (accessor.contains("bufferView")) {
    const auto entries = Entries::Find(document, accessor, size, *count);
    if (!entries)
      return std::nullopt;
    for (std::size_t i = 0; i < *count; ++i)
      copy(*entries, i, i);
  }
  if (const Json& sparse = Get(accessor, "sparse"); sparse.is_object()) {
    const std::size_t changed = GetIndex(sparse, "count").value_or(0);
    const Json& numbers = Get(sparse, "indices");
    const int kind = ReadComponent(numbers);
    if (changed == 0)
      return out;
    if (changed > *count || (kind != kUnsignedByte && kind != kUnsignedShort && kind != kUnsignedInt))
      return std::nullopt;
    const auto places = Entries::Find(document, numbers, SizeOf(kind), changed);
    const auto values = Entries::Find(document, Get(sparse, "values"), size, changed);
    if (!places || !values)
      return std::nullopt;
    for (std::size_t i = 0; i < changed; ++i) {
      const std::size_t place = ToWhole(places->bytes.data() + i * places->step, kind);
      if (place >= *count)
        return std::nullopt;
      copy(*values, i, place);
    }
  }
  return out;
}

template <std::size_t N>
std::vector<std::array<float, N>> Group(const std::optional<std::vector<float>>& values, std::size_t count) {
  std::vector<std::array<float, N>> out;
  if (!values || values->size() != count * N)
    return out;
  out.resize(count);
  for (std::size_t i = 0; i < count; ++i)
    std::copy_n(values->begin() + static_cast<std::ptrdiff_t>(i * N), N, out[i].begin());
  return out;
}

Mat4 PlaceOf(const Json& node) {
  const auto read = [&](const char* key, auto& out) {
    const Json& values = Get(node, key);
    if (!values.is_array() || values.size() != out.size())
      return false;
    for (std::size_t i = 0; i < out.size(); ++i)
      out[i] = values[i].get<float>();
    return true;
  };
  Mat4 matrix;
  if (read("matrix", matrix))
    return matrix;
  Vector move{0, 0, 0}, size{1, 1, 1};
  std::array<float, 4> turn{0, 0, 0, 1};
  read("translation", move);
  read("rotation", turn);
  read("scale", size);
  const auto [x, y, z, w] = turn;
  return {(1 - 2 * (y * y + z * z)) * size[0], 2 * (x * y + w * z) * size[0], 2 * (x * z - w * y) * size[0], 0,
          2 * (x * y - w * z) * size[1], (1 - 2 * (x * x + z * z)) * size[1], 2 * (y * z + w * x) * size[1], 0,
          2 * (x * z + w * y) * size[2], 2 * (y * z - w * x) * size[2], (1 - 2 * (x * x + y * y)) * size[2], 0,
          move[0], move[1], move[2], 1};
}

} // namespace

// -- Matrices --------------------------------------------------------------------------------------------------------------

Mat4 Multiply(const Mat4& a, const Mat4& b) {
  Mat4 out{};
  for (std::size_t column = 0; column < 4; ++column)
    for (std::size_t row = 0; row < 4; ++row)
      for (std::size_t i = 0; i < 4; ++i)
        out[column * 4 + row] += a[i * 4 + row] * b[column * 4 + i];
  return out;
}

// The last row is always 0, 0, 0, 1.
std::optional<Mat4> Invert(const Mat4& m) {
  const Vector x{m[0], m[1], m[2]}, y{m[4], m[5], m[6]}, z{m[8], m[9], m[10]}, move{m[12], m[13], m[14]};
  const float volume = Dot(x, Cross(y, z));
  if (!(std::fabs(volume) > 1e-12f))
    return std::nullopt;
  const Vector a = Cross(y, z) * (1 / volume), b = Cross(z, x) * (1 / volume), c = Cross(x, y) * (1 / volume);
  return Mat4{a[0], b[0], c[0], 0, a[1], b[1], c[1], 0, a[2], b[2], c[2], 0, -Dot(a, move), -Dot(b, move), -Dot(c, move), 1};
}

Mat4 ForNormals(const Mat4& m) {
  const auto inverse = Invert(m);
  if (!inverse)
    return m;
  const Mat4& i = *inverse;
  return {i[0], i[4], i[8], 0, i[1], i[5], i[9], 0, i[2], i[6], i[10], 0, 0, 0, 0, 1};
}

bool IsMirrored(const Mat4& m) { return Dot({m[0], m[1], m[2]}, Cross({m[4], m[5], m[6]}, {m[8], m[9], m[10]})) < 0; }

Vector TurnVector(const Mat4& m, const Vector& v) {
  return {m[0] * v[0] + m[4] * v[1] + m[8] * v[2], m[1] * v[0] + m[5] * v[1] + m[9] * v[2], m[2] * v[0] + m[6] * v[1] + m[10] * v[2]};
}

Vector MovePoint(const Mat4& m, const Vector& p) { return TurnVector(m, p) + Vector{m[12], m[13], m[14]}; }

// -- Text ------------------------------------------------------------------------------------------------------------------

static const Json kNothing;

const Json& Get(const Json& object, const char* key) {
  if (!object.is_object())
    return kNothing;
  const auto found = object.find(key);
  return found == object.end() ? kNothing : *found;
}

const Json& Get(const Json& list, std::size_t index) { return list.is_array() && index < list.size() ? list[index] : kNothing; }

std::optional<std::size_t> GetIndex(const Json& object, const char* key) {
  const Json& value = Get(object, key);
  return value.is_number_unsigned() ? std::optional(value.get<std::size_t>()) : std::nullopt;
}

std::string GetText(const Json& object, const char* key) {
  const Json& value = Get(object, key);
  return value.is_string() ? value.get<std::string>() : std::string();
}

std::string NameOf(const Json& object, const char* otherwise) {
  const std::string name = GetText(object, "name");
  return name.empty() ? otherwise : "\"" + name + "\"";
}

// -- The file --------------------------------------------------------------------------------------------------------------

std::optional<Document> Document::Parse(std::span<const std::uint8_t> file, std::string& error) {
  constexpr std::uint32_t kMagic = 0x46546C67, kText = 0x4E4F534A, kData = 0x004E4942;
  if (file.size() < 20 || Little32(file.data()) != kMagic) {
    error = !file.empty() && file[0] == '{' ? "this is a .gltf file; export it as glTF Binary (.glb)" : "this is not a .glb file";
    return std::nullopt;
  }
  if (const auto version = Little32(file.data() + 4); version != 2) {
    error = "the file has glTF version " + std::to_string(version) + ", only version 2 can be read";
    return std::nullopt;
  }
  const std::size_t size = Little32(file.data() + 8);
  if (size > file.size()) {
    error = "the end of the file is missing";
    return std::nullopt;
  }
  std::optional<std::span<const std::uint8_t>> text, data;
  for (std::size_t at = 12; at + 8 <= size;) {
    const std::size_t length = Little32(&file[at]);
    const std::uint32_t kind = Little32(&file[at + 4]);
    at += 8;
    if (length > size - at) {
      error = "the file is damaged: one of its parts is too long";
      return std::nullopt;
    }
    if (kind == kText && !text)
      text = file.subspan(at, length);
    else if (kind == kData && !data)
      data = file.subspan(at, length);
    at += length;
  }
  Document out;
  if (text)
    out.json = Json::parse(text->begin(), text->end(), nullptr, false);
  if (!out.json.is_object()) {
    error = "the file is damaged: its text cannot be read";
    return std::nullopt;
  }
  out.data = data.value_or(std::span<const std::uint8_t>());

  // What the file says it cannot do without
  constexpr std::string_view kKnown[] = {"KHR_texture_transform", "KHR_mesh_quantization", "KHR_materials_unlit"};
  for (const Json& needed : Get(out.json, "extensionsRequired")) {
    const std::string name = needed.is_string() ? needed.get<std::string>() : "?";
    if (name.starts_with("KHR_materials_") || std::find(std::begin(kKnown), std::end(kKnown), name) != std::end(kKnown))
      continue;
    error = name == "KHR_draco_mesh_compression" || name == "EXT_meshopt_compression"
                ? "the mesh is compressed; turn off Compression when you export it"
                : "the file needs " + name + ", which is not supported";
    return std::nullopt;
  }
  return out;
}

std::optional<std::span<const std::uint8_t>> Document::ReadView(std::size_t view) const {
  const Json& from = Get(Get(json, "bufferViews"), view);
  const auto length = GetIndex(from, "byteLength");
  const std::size_t start = GetIndex(from, "byteOffset").value_or(0);
  if (!length || GetIndex(from, "buffer").value_or(0) != 0 || start > data.size() || *length > data.size() - start)
    return std::nullopt;
  return data.subspan(start, *length);
}

std::optional<std::vector<float>> Document::ReadFloats(std::optional<std::size_t> accessor, std::size_t parts) const {
  const bool isNormalized = accessor && Get(Get(Get(json, "accessors"), *accessor), "normalized") == true;
  return ReadList<float>(*this, accessor, parts, [&](const std::uint8_t* from, int component) { return ToFloat(from, component, isNormalized); });
}

std::optional<std::vector<std::uint32_t>> Document::ReadWhole(std::optional<std::size_t> accessor, std::size_t parts) const {
  const Json& from = accessor ? Get(Get(json, "accessors"), *accessor) : kNothing;
  const auto kind = GetIndex(from, "componentType");
  if (kind != kUnsignedByte && kind != kUnsignedShort && kind != kUnsignedInt)
    return std::nullopt;
  return ReadList<std::uint32_t>(*this, accessor, parts, ToWhole);
}

Nodes FindNodes(const Json& json) {
  const Json& nodes = Get(json, "nodes");
  const std::size_t count = nodes.is_array() ? nodes.size() : 0;
  Nodes out;
  out.parents.resize(count);
  out.places.assign(count, kIdentity);
  std::vector<bool> isKnown(count);
  // Every node has one place at most, so each is visited once, whatever the file says.
  std::vector<std::pair<std::size_t, std::optional<std::size_t>>> next;
  const auto visit = [&](std::size_t root) {
    next.assign(1, {root, std::nullopt});
    while (!next.empty()) {
      const auto [index, parent] = next.back();
      next.pop_back();
      if (index >= count || isKnown[index])
        continue;
      isKnown[index] = true;
      const Json& node = nodes[index];
      out.parents[index] = parent;
      out.places[index] = parent ? Multiply(out.places[*parent], PlaceOf(node)) : PlaceOf(node);
      if (const auto mesh = GetIndex(node, "mesh")) {
        MeshNode found{*mesh, NameOf(node, "without a name"), GetIndex(node, "skin"), {}, out.places[index]};
        for (auto above = parent; above; above = out.parents[*above])
          found.parents.push_back(*above);
        out.meshes.push_back(std::move(found));
      }
      const Json& children = Get(node, "children");
      for (std::size_t i = children.is_array() ? children.size() : 0; i-- > 0;)
        if (children[i].is_number_unsigned())
          next.emplace_back(children[i].get<std::size_t>(), index);
    }
  };
  const Json& roots = Get(Get(Get(json, "scenes"), GetIndex(json, "scene").value_or(0)), "nodes");
  if (roots.is_array()) {
    for (const Json& root : roots)
      if (root.is_number_unsigned())
        visit(root.get<std::size_t>());
  } else { // without a scene, everything that is not below something else
    std::vector<bool> isChild(count);
    for (std::size_t i = 0; i < count; ++i)
      for (const Json& child : Get(nodes[i], "children"))
        if (child.is_number_unsigned() && child.get<std::size_t>() < count)
          isChild[child.get<std::size_t>()] = true;
    for (std::size_t i = 0; i < count; ++i)
      if (!isChild[i])
        visit(i);
  }
  return out;
}

// -- Meshes ----------------------------------------------------------------------------------------------------------------

std::optional<Points> ReadPoints(const Document& document, const Json& primitive) {
  const Json& from = Get(primitive, "attributes");
  const auto floats = [&](const char* name, std::size_t parts) { return document.ReadFloats(GetIndex(from, name), parts); };
  const auto positions = floats("POSITION", 3);
  if (!positions)
    return std::nullopt;
  const std::size_t count = positions->size() / 3;
  Points out;
  out.positions = Group<3>(positions, count);
  out.normals = Group<3>(floats("NORMAL", 3), count);
  out.coordinates = {Group<2>(floats("TEXCOORD_0", 2), count), Group<2>(floats("TEXCOORD_1", 2), count)};
  out.weights = Group<4>(floats("WEIGHTS_0", 4), count);
  if (const auto joints = document.ReadWhole(GetIndex(from, "JOINTS_0"), 4); joints && joints->size() == count * 4) {
    out.joints.resize(count);
    for (std::size_t i = 0; i < count * 4; ++i)
      out.joints[i / 4][i % 4] = (*joints)[i];
  }
  const auto withOpacity = floats("COLOR_0", 4), without = withOpacity ? std::nullopt : floats("COLOR_0", 3);
  const std::size_t parts = withOpacity ? 4 : 3;
  if (const auto& colors = withOpacity ? withOpacity : without; colors && colors->size() == count * parts) {
    out.colors.assign(count, {255, 255, 255, 255});
    for (std::size_t i = 0; i < colors->size(); ++i)
      out.colors[i / parts][i % parts] = static_cast<std::uint8_t>(std::lround(std::clamp((*colors)[i], 0.0f, 1.0f) * 255));
  }
  return out;
}

std::vector<Triangle> ReadTriangles(const Document& document, const Json& primitive, std::size_t points) {
  constexpr std::size_t kTriangles = 4, kStrip = 5, kFan = 6;
  const std::size_t mode = GetIndex(primitive, "mode").value_or(kTriangles);
  std::vector<Triangle> out;
  if (mode != kTriangles && mode != kStrip && mode != kFan) // points or lines
    return out;
  std::vector<std::uint32_t> numbers;
  if (const auto accessor = GetIndex(primitive, "indices")) {
    if (auto read = document.ReadWhole(accessor, 1))
      numbers = std::move(*read);
  } else {
    numbers.resize(points);
    for (std::size_t i = 0; i < points; ++i)
      numbers[i] = static_cast<std::uint32_t>(i);
  }
  const auto add = [&](std::size_t a, std::size_t b, std::size_t c) {
    const Triangle triangle{numbers[a], numbers[b], numbers[c]};
    if (std::max({triangle[0], triangle[1], triangle[2]}) < points && triangle[0] != triangle[1] && triangle[1] != triangle[2] && triangle[0] != triangle[2])
      out.push_back(triangle);
  };
  for (std::size_t i = 0; i + 2 < numbers.size(); i += mode == kTriangles ? 3 : 1) {
    if (mode == kFan)
      add(0, i + 1, i + 2);
    else if (mode == kStrip && i % 2 == 1)
      add(i, i + 2, i + 1);
    else
      add(i, i + 1, i + 2);
  }
  return out;
}

void AddNormals(Points& points, const std::vector<Triangle>& triangles) {
  points.normals.assign(points.positions.size(), {0, 0, 0});
  for (const Triangle& triangle : triangles) {
    const Vector& first = points.positions[triangle[0]];
    const Vector normal = Cross(points.positions[triangle[1]] - first, points.positions[triangle[2]] - first); // longer for larger triangles
    for (const std::uint32_t corner : triangle)
      points.normals[corner] = points.normals[corner] + normal;
  }
}

} // namespace vexxed::glb
