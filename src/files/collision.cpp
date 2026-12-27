#include "collision.hpp"

#include "part_file.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

namespace vexxed {
namespace {

using Vector = CollisionMesh::Vector;

std::uint32_t Little(const std::uint8_t* p, std::size_t bytes) {
  std::uint32_t value = 0;
  for (std::size_t i = 0; i < bytes; ++i)
    value |= std::uint32_t{p[i]} << (8 * i);
  return value;
}

// Reads the words of the text that describes the materials. The rules follow CTextFile in text_file.cpp of Vexx Decompiled.
class Words {
public:
  explicit Words(std::string_view text) : m_text(text.substr(0, text.find('\0'))) {}

  enum class Kind { kEnd, kSymbol, kString, kWord, kDamaged };
  // Symbols are * { } and =. The rest is a text in quotation marks, or a name or number.
  Kind Next() {
    m_at = std::min(m_text.find_first_not_of(" \t\r\n", m_at), m_text.size());
    if (m_at == m_text.size())
      return Kind::kEnd;
    if (m_text[m_at] == '"') {
      const std::size_t end = m_text.find('"', m_at + 1);
      if (end == std::string_view::npos)
        return Kind::kDamaged;
      word = m_text.substr(m_at + 1, end - m_at - 1);
      m_at = end + 1;
      return Kind::kString;
    }
    constexpr std::string_view kSymbols = "*{}=";
    const bool isSymbol = kSymbols.find(m_text[m_at]) != std::string_view::npos;
    const std::size_t end = isSymbol ? m_at + 1 : std::min(m_text.find_first_of(" \t\r\n\"*{}=", m_at), m_text.size());
    word = m_text.substr(m_at, end - m_at);
    m_at = end;
    return isSymbol ? Kind::kSymbol : Kind::kWord;
  }
  bool IsNext(std::string_view symbol) { return Next() == Kind::kSymbol && word == symbol; }

  std::string_view word;

private:
  std::string_view m_text;
  std::size_t m_at = 0;
};

// Names in the text are the same in small and in large letters.
bool IsName(std::string_view word, std::string_view smallLetters) {
  return std::equal(word.begin(), word.end(), smallLetters.begin(), smallLetters.end(),
                    [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + 32 : a) == b; });
}

bool ReadNumber(std::string_view word, float& number) {
  const std::string text(word);
  char* end = nullptr;
  number = std::strtof(text.c_str(), &end);
  return !text.empty() && end == text.c_str() + text.size() && std::isfinite(number);
}

// The marks of a material have other numbers than those of a face.
std::uint32_t KindsOf(std::uint32_t flags) {
  using Face = CollisionMesh::Face;
  return (flags & 1 ? Face::kClimbable : 0u) | (flags & 2 ? Face::kLedge : 0u) | (flags & 4 ? Face::kMonkeyBar : 0u) |
         (flags & 8 ? Face::kSlippery : 0u);
}

// Reads the materials in the order of the file: the faces refer to them by number.
bool ReadMaterials(const Part& part, CollisionMesh& mesh) {
  using Kind = Words::Kind;
  Words words({reinterpret_cast<const char*>(part.data), part.size});
  for (;;) {
    const Kind first = words.Next();
    if (first == Kind::kEnd)
      return true;
    if (first != Kind::kSymbol || words.word != "*" || words.Next() != Kind::kWord || !IsName(words.word, "material") ||
        !words.IsNext("=") || words.Next() != Kind::kString || !words.IsNext("{"))
      return false;
    CollisionMesh::Material material;
    float bounceKind = 0, bounceAxes = 0; // CBounceBehaviour. All that the game has are of the kind 1 and seen from the object.
    for (;;) {
      if (words.Next() != Kind::kSymbol)
        return false;
      if (words.word == "}")
        break;
      if (words.word != "*" || words.Next() != Kind::kWord)
        return false;
      const bool isFriction = IsName(words.word, "friction"), isFlags = IsName(words.word, "flags"),
                 isTypes = IsName(words.word, "types"), isDamage = IsName(words.word, "damage"), isDamagees = IsName(words.word, "damagees"),
                 isDamageKind = IsName(words.word, "dk"), isBounceKind = IsName(words.word, "bouncekind"), isBounceAxes = IsName(words.word, "bouncerelativeto");
      const std::size_t axis = IsName(words.word, "bouncex") ? 0 : IsName(words.word, "bouncey") ? 1 : IsName(words.word, "bouncez") ? 2 : 3;
      if (!words.IsNext("="))
        return false;
      const Kind value = words.Next();
      if (value != Kind::kWord && value != Kind::kString)
        return false;
      float number = 0;
      if ((isFriction || isFlags || isTypes || isDamage || isDamagees || isDamageKind || isBounceKind || isBounceAxes || axis < 3) && !ReadNumber(words.word, number))
        return false;
      if (isFriction)
        material.friction = number;
      if (isBounceKind)
        bounceKind = number;
      if (isBounceAxes)
        bounceAxes = number;
      if (axis < 3)
        material.carries[axis] = number;
      if (isDamage)
        material.damage = number;
      if (isDamagees) {
        if (number < 0 || number > 16777215)
          return false;
        material.damagees = static_cast<std::uint32_t>(number);
      }
      if (isDamageKind) {
        if (number < 0 || number > 32)
          return false;
        material.damageKind = static_cast<int>(number);
      }
      if (isFlags) {
        if (number < 0 || number > 65535)
          return false;
        material.kinds = KindsOf(static_cast<std::uint32_t>(number));
      }
      if (isTypes) {
        if (number < 0 || number > 16777215) // more would not be exact
          return false;
        material.types = static_cast<std::uint32_t>(number);
      }
    }
    if (bounceKind != 1 || bounceAxes != 1)
      material.carries = {};
    mesh.materials.push_back(material);
  }
}

// The number of the group STAT inside FILE > COLL, or -1
int FindShapes(const std::vector<Part>& parts) {
  if (parts.empty() || parts[0].name != "FILE")
    return -1;
  const Part* collision = FindPart(parts, 0, "COLL");
  const Part* shapes = collision ? FindPart(parts, static_cast<int>(collision - parts.data()), "STAT") : nullptr;
  return shapes ? static_cast<int>(shapes - parts.data()) : -1;
}

Vector FindNormal(const Vector& a, const Vector& b, const Vector& c) {
  const Vector u = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
  Vector normal = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
  const float square = normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2];
  if (!(square >= 1e-25f) || !std::isfinite(square))
    return {};
  for (float& value : normal)
    value /= std::sqrt(square);
  return normal;
}

bool ReadFaces(const Part& part, CollisionMesh& mesh) {
  constexpr std::size_t kSize = 13;
  const std::size_t count = part.size < 4 ? 0 : Big32(part.data);
  if (part.size < 4 || count > (part.size - 4) / kSize)
    return false;
  mesh.faces.resize(count);
  const std::uint8_t* data = part.data + 4;
  for (auto& face : mesh.faces) {
    face.flags = Little(data, 4);
    for (std::size_t i = 0; i < 3; ++i) {
      face.corners[i] = Little(data + 4 + i * 2, 2) | std::uint32_t{data[10 + i]} << 16;
      if (face.corners[i] >= mesh.corners.size())
        return false;
    }
    face.normal = FindNormal(mesh.corners[face.corners[0]], mesh.corners[face.corners[1]], mesh.corners[face.corners[2]]);
    data += kSize;
  }
  return true;
}

bool ReadFaceLists(const Part& part, CollisionMesh& mesh) {
  const std::size_t size = mesh.faces.size() <= 65535 ? 2 : 3;
  const std::size_t count = part.size < 4 ? 0 : Big32(part.data);
  if (part.size < 4 || count > (part.size - 4) / size)
    return false;
  mesh.faceLists.resize(count);
  for (std::size_t i = 0; i < count; ++i) {
    mesh.faceLists[i] = Little(part.data + 4 + i * size, size);
    if (mesh.faceLists[i] >= mesh.faces.size())
      return false;
  }
  return true;
}

bool ReadNodes(const Part& part, const Vector& low, float size, CollisionMesh& mesh) {
  const std::size_t count = part.size < 4 ? 0 : Big32(part.data);
  if (part.size < 4 || count == 0 || count > (part.size - 4) / 6)
    return false;
  const std::uint8_t* data = part.data + 4;
  const std::uint8_t* const end = part.data + part.size;
  const auto left = [&] { return static_cast<std::size_t>(end - data); };
  mesh.nodes.resize(count);
  const auto setCube = [&](std::size_t node, const Vector& corner, float length) {
    mesh.nodes[node].low = corner;
    mesh.nodes[node].high = {corner[0] + length, corner[1] + length, corner[2] + length};
  };
  setCube(0, low, size);
  std::vector<bool> hasParent(count);
  for (std::size_t i = 0; i < count; ++i) {
    auto& node = mesh.nodes[i];
    if (left() < 4)
      return false;
    const std::uint32_t header = Little(data, 4);
    data += 4;
    if (header >> 28 == 0) {
      if (left() < 4)
        return false;
      const std::uint32_t list = Little(data, 4);
      data += 4;
      node.firstFace = list & 0xFFFFFF;
      node.faces = (header & 0xFFFF) | (list >> 24) << 16;
      if (node.firstFace > mesh.faceLists.size() || node.faces > mesh.faceLists.size() - node.firstFace)
        return false;
      continue;
    }
    const std::size_t bytes = (header & 0x0F000000) != 0 ? 3 : 2;
    const float half = (node.high[0] - node.low[0]) / 2;
    for (std::size_t part8 = 0; part8 < 8; ++part8) {
      if ((header & 0x10000u << part8) == 0)
        continue;
      if (left() < bytes)
        return false;
      const std::uint32_t child = Little(data, bytes);
      data += bytes;
      // A child after its parent, and with only one: so the tree has an end.
      if (child <= i || child >= count || hasParent[child])
        return false;
      hasParent[child] = true;
      node.children.push_back(child);
      setCube(child, {node.low[0] + (part8 & 1 ? half : 0), node.low[1] + (part8 & 2 ? half : 0), node.low[2] + (part8 & 4 ? half : 0)}, half);
    }
    if (node.children.size() != header >> 28)
      return false;
  }
  return true;
}

} // namespace

bool CollisionMesh::HasCollision(const std::vector<std::uint8_t>& file) {
  std::string error;
  const auto parts = ParseParts(file, error);
  return parts && FindShapes(*parts) >= 0;
}

std::optional<CollisionMesh> CollisionMesh::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  const auto parts = ParseParts(file, error);
  if (!parts)
    return std::nullopt;
  const int shapes = FindShapes(*parts);
  if (shapes < 0) {
    error = "this model has no collision";
    return std::nullopt;
  }
  error = "the model has damaged collision";

  CollisionMesh mesh;
  for (const Part& part : *parts) {
    if (part.parent != shapes || part.name != "Vect")
      continue;
    for (std::size_t at = 0; at + 12 <= part.size; at += 12) {
      mesh.corners.push_back({BigFloat(part.data + at), BigFloat(part.data + at + 4), BigFloat(part.data + at + 8)});
      for (const float value : mesh.corners.back()) {
        if (!std::isfinite(value))
          return std::nullopt;
      }
    }
  }
  const Part* const materials = FindPart(*parts, (*parts)[static_cast<std::size_t>(shapes)].parent, "MTRL");
  if (materials != nullptr && materials->size != 0 && !ReadMaterials(*materials, mesh))
    return std::nullopt;
  const auto find = [&](std::string_view name) { return FindPart(*parts, shapes, name); };
  const Part* const box = find("SBou");
  const Part* const faces = find("Face");
  if (faces == nullptr || (faces->size >= 4 && Big32(faces->data) == 0)) { // nothing solid; its cube has no valid size
    error.clear();
    return mesh;
  }
  const Part* const lists = find("FaLi");
  const Part* const nodes = find("OcNo");
  if (box == nullptr || box->size < 24 || lists == nullptr || nodes == nullptr)
    return std::nullopt;
  const Vector low = {BigFloat(box->data), BigFloat(box->data + 8), BigFloat(box->data + 16)};
  const float size = BigFloat(box->data + 4) - low[0];
  if (!std::isfinite(low[0]) || !std::isfinite(low[1]) || !std::isfinite(low[2]) || !std::isfinite(size) || size < 0)
    return std::nullopt;
  if (!ReadFaces(*faces, mesh) || !ReadFaceLists(*lists, mesh) || !ReadNodes(*nodes, low, size, mesh))
    return std::nullopt;
  error.clear();
  return mesh;
}

} // namespace vexxed
