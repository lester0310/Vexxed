#include "character.hpp"

#include "model.hpp"
#include "part_file.hpp"
#include "tree_archive.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace vexxed {
namespace {

// Reads numbers one after the other. After a read past the end, `good` is false and all numbers are 0.
class Reader {
public:
  explicit Reader(const Part* part) : m_at(part ? part->data : nullptr), m_left(part ? part->size : 0) {}

  std::uint16_t U16() {
    const std::uint8_t* p = Take(2);
    return p ? Big16(p) : std::uint16_t{0};
  }
  std::uint32_t U32() {
    const std::uint8_t* p = Take(4);
    return p ? Big32(p) : 0;
  }
  float Float() {
    const float value = std::bit_cast<float>(U32());
    if (!std::isfinite(value))
      good = false;
    return value;
  }
  template <std::size_t kCount>
  std::array<float, kCount> Floats() {
    std::array<float, kCount> values;
    for (float& value : values)
      value = Float();
    return values;
  }
  // Whether `count` items of `size` bytes are still there.
  bool Has(std::size_t count, std::size_t size) const { return count <= m_left / size; }
  const std::uint8_t* Position() const { return m_at; }

  bool good = true;

private:
  const std::uint8_t* Take(std::size_t size) {
    if (size > m_left) {
      good = false;
      m_left = 0;
      return nullptr;
    }
    const std::uint8_t* p = m_at;
    m_at += size;
    m_left -= size;
    return p;
  }

  const std::uint8_t* m_at;
  std::size_t m_left;
};

bool ReadBones(const std::vector<Part>& parts, Character& character) {
  const Part* group = FindPart(parts, 1, "SKEL");
  if (group == nullptr)
    return false;
  const int parent = static_cast<int>(group - parts.data());
  const std::size_t count = Reader(FindPart(parts, parent, "HDR")).U32();
  Reader reader(FindPart(parts, parent, "BONE"));
  if (count == 0 || !reader.Has(count, 52))
    return false;
  for (std::size_t i = 0; i < count; ++i) {
    Character::Bone bone;
    bone.nameCrc = reader.U32();
    bone.restMove = reader.Floats<3>();
    bone.offset = reader.Floats<3>();
    bone.restTurn = reader.Floats<4>();
    bone.parent = static_cast<std::int16_t>(reader.U16());
    for (int unused = 0; unused < 3; ++unused)
      reader.U16();
    if (i == 0 ? bone.parent != -1 : bone.parent < 0 || bone.parent >= static_cast<int>(i))
      return false;
    character.bones.push_back(bone);
  }
  return reader.good;
}

bool ReadVertices(const Part* part, Character& character) {
  constexpr std::size_t kMatrixSize = 64; // the game stores the bones as byte offsets into its matrices
  Reader reader(part);
  reader.U16();
  const std::size_t total = reader.U16();
  for (std::size_t boneCount = 1; boneCount <= 3; ++boneCount) {
    struct Group {
      std::array<std::uint16_t, 3> bones{}, counts{};
      std::size_t first = 0;
    };
    std::vector<Group> groups(reader.U16());
    if (groups.empty())
      continue;
    for (Group& group : groups) {
      for (std::size_t i = 0; i < boneCount; ++i) {
        const std::size_t offset = reader.U16();
        if (offset % kMatrixSize != 0 || offset / kMatrixSize >= character.bones.size())
          return false;
        group.bones[i] = static_cast<std::uint16_t>(offset / kMatrixSize);
      }
      for (std::size_t i = 0; i < boneCount; ++i)
        group.counts[i] = reader.U16();
      group.first = reader.U32();
    }
    std::vector<Character::Vertex> stored(reader.U16());
    for (Character::Vertex& vertex : stored) {
      vertex.position = reader.Floats<3>();
      vertex.normal = reader.Floats<3>();
      vertex.weights = {1, 0, 0};
      if (boneCount > 1) {
        vertex.weights[0] = reader.Float();
        vertex.weights[1] = reader.Float();
      }
      if (boneCount > 2)
        vertex.weights[2] = 1 - vertex.weights[0] - vertex.weights[1];
    }
    // The commands count the vertices in the order of the groups.
    for (const Group& group : groups) {
      std::size_t at = group.first;
      for (std::size_t i = 0; i < boneCount; ++i) {
        if (at > stored.size() || group.counts[i] > stored.size() - at || character.vertices.size() > total)
          return false;
        for (const std::size_t end = at + group.counts[i]; at < end; ++at) {
          Character::Vertex vertex = stored[at];
          vertex.bones = group.bones;
          vertex.normalBone = group.bones[i];
          character.vertices.push_back(vertex);
        }
      }
    }
  }
  return reader.good && character.vertices.size() == total;
}

bool ReadPieces(const std::vector<Part>& parts, Character& character) {
  Reader lists(FindPart(parts, 1, "DLST"));
  const std::size_t size = lists.U32();
  if (!lists.good || !lists.Has(size, 1))
    return false;
  const std::array<std::size_t, 3> limits = {character.vertices.size(), character.vertices.size(), character.coordinates.size()};
  Reader reader(FindPart(parts, 1, "CNKS"));
  const std::size_t count = reader.U16();
  for (std::size_t i = 0; i < count && reader.good; ++i) {
    const std::size_t material = reader.U32();
    const std::size_t length = reader.U32();
    const std::size_t start = reader.U32();
    if (material >= character.materials.size() || start > size || length > size - start)
      return false;
    Character::Piece piece{material, {lists.Position() + start, lists.Position() + start + length}};
    if (!CheckStrips(piece.commands, Character::kVertexFormat, limits.data(), limits.size()))
      return false;
    character.pieces.push_back(std::move(piece));
  }
  return reader.good;
}

} // namespace

std::optional<Character> Character::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  if (!Model::HasSkeleton(file))
    return fail("this is not a model with a skeleton");
  const auto parts = ParseParts(file, error);
  if (!parts)
    return std::nullopt;
  Character character;
  if (!ReadMaterials(*parts, character))
    return fail("the model has a damaged material");
  if (!ReadBones(*parts, character))
    return fail("the model has a damaged skeleton");

  Reader points(FindPart(*parts, 1, "VRTS"));
  const std::size_t count = points.U32();
  if (!points.good || !points.Has(count, 8))
    return fail("the model has damaged texture coordinates");
  for (std::size_t i = 0; i < count; ++i)
    character.coordinates.push_back(points.Floats<2>());
  if (!points.good || !ReadVertices(FindPart(*parts, 1, "OPS"), character))
    return fail("the model has a damaged list of vertices");
  if (!ReadPieces(*parts, character))
    return fail("a piece of the model is damaged");

  if (!character.vertices.empty())
    character.low = character.high = character.vertices[0].position;
  for (const Vertex& vertex : character.vertices) {
    for (std::size_t i = 0; i < 3; ++i) {
      character.low[i] = std::min(character.low[i], vertex.position[i]);
      character.high[i] = std::max(character.high[i], vertex.position[i]);
    }
  }
  return character;
}

std::vector<std::string> NameBones(const std::string& model, std::size_t count) {
  static constexpr const char* kVexx[] = {
      "hips", "spine", "chest", "neck", "head", "ear_base.L", "ear_tip.L", "ear_base.R", "ear_tip.R", "eye.L", "eye.R",
      "collar_base.R", "collar_tip.R", "collar_base.L", "collar_tip.L", "shoulder.R", "upper_arm.R", "forearm.R", "gauntlet.R", "hand.R",
      "finger_2_base.R", "finger_2_tip.R", "thumb_base.R", "thumb_tip.R", "finger_1_base.R", "finger_1_tip.R",
      "finger_3_base.R", "finger_3_tip.R", "shoulder.L", "upper_arm.L", "forearm.L", "gauntlet.L", "hand.L", "finger_2_base.L",
      "finger_2_tip.L", "thumb_base.L", "thumb_tip.L", "finger_1_base.L", "finger_1_tip.L", "finger_3_base.L", "finger_3_tip.L",
      "tunic_back.R", "tunic_front.R", "tunic_back.L", "tunic_front.L", "thigh.R", "shin.R", "foot.R", "toes.R", "thigh.L", "shin.L",
      "foot.L", "toes.L", "belt_pouch",
  };
  std::vector<std::string> names;
  names.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    char name[24];
    std::snprintf(name, sizeof name, "bone_%02zu", i);
    names.emplace_back(name);
  }
  const std::string clean = CleanFileName(model);
  if ((clean == "data\\actors\\jinx\\jinx_model.atf" || clean == "data\\actors\\cinema_actors\\cinema_vexx\\cinema_vexx_model.atf") &&
      count == std::size(kVexx))
    names.assign(std::begin(kVexx), std::end(kVexx));
  return names;
}

} // namespace vexxed
