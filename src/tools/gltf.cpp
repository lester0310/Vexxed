#include "gltf.hpp"

#include "files/matrix.hpp"
#include "files/tree_archive.hpp"
#include "files/vector.hpp"
#include "particles/hot_air.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>

namespace vexxed {
namespace {

using namespace vector_math;
using Bytes = std::vector<std::uint8_t>;
using Turn = std::array<float, 4>; // x, y, z, w

void PutLittle(Bytes& out, std::uint32_t value, int bytes = 4) {
  for (int i = 0; i < bytes; ++i)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}
void PutBig(Bytes& out, std::uint32_t value) {
  for (int i = 3; i >= 0; --i)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

// A PNG file. Its contents are stored without compression, which needs no library.
Bytes MakePng(const Texture& texture) {
  const ReadablePicture picture(texture);
  Bytes lines;
  for (int y = 0; y < texture.height; ++y) {
    lines.push_back(0); // no filter
    for (int x = 0; x < texture.width; ++x)
      for (const float value : picture.At((static_cast<float>(x) + 0.5f) / texture.width, (static_cast<float>(y) + 0.5f) / texture.height))
        lines.push_back(static_cast<std::uint8_t>(std::lround(value)));
  }
  Bytes packed = {0x78, 0x01};
  std::uint32_t a = 1, b = 0; // Adler-32
  for (std::size_t at = 0; at < lines.size();) {
    const std::size_t size = std::min<std::size_t>(lines.size() - at, 65535);
    packed.push_back(at + size == lines.size() ? 1 : 0);
    PutLittle(packed, static_cast<std::uint32_t>(size), 2);
    PutLittle(packed, ~static_cast<std::uint32_t>(size), 2);
    for (const std::size_t end = at + size; at < end; ++at) {
      packed.push_back(lines[at]);
      a = (a + lines[at]) % 65521;
      b = (b + a) % 65521;
    }
  }
  PutBig(packed, b << 16 | a);

  Bytes out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  const auto chunk = [&out](const char* name, const Bytes& data) {
    Bytes body(name, name + 4);
    body.insert(body.end(), data.begin(), data.end());
    PutBig(out, static_cast<std::uint32_t>(data.size()));
    out.insert(out.end(), body.begin(), body.end());
    PutBig(out, Crc32(body.data(), body.size()));
  };
  Bytes head;
  PutBig(head, texture.width);
  PutBig(head, texture.height);
  head.insert(head.end(), {8, 6, 0, 0, 0}); // 8 bits each for red, green, blue and opacity
  chunk("IHDR", head);
  chunk("IDAT", packed);
  chunk("IEND", {});
  return out;
}

std::string Number(float value) {
  char text[32];
  std::snprintf(text, sizeof text, "%.9g", static_cast<double>(value));
  return text;
}
std::string Quote(const std::string& text) {
  std::string out = "\"";
  for (const char c : text) {
    if (c == '"' || c == '\\')
      out += '\\';
    out += static_cast<unsigned char>(c) < 32 ? ' ' : c;
  }
  return out + '"';
}
template <typename List>
std::string Numbers(const List& values) {
  std::string out = "[";
  for (const auto value : values)
    out += (out.size() > 1 ? "," : "") + Number(static_cast<float>(value));
  return out + "]";
}
// A list of JSON values that grows
struct List {
  std::string text;
  std::size_t count = 0;

  std::size_t Add(const std::string& value) {
    text += (count == 0 ? "" : ",") + value;
    return count++;
  }
  std::string All() const { return "[" + text + "]"; }
};

struct File {
  Bytes data;
  List views, accessors;

  std::size_t AddView(const Bytes& bytes) {
    data.resize((data.size() + 3) & ~std::size_t{3});
    const std::size_t start = data.size();
    data.insert(data.end(), bytes.begin(), bytes.end());
    return views.Add("{\"buffer\":0,\"byteOffset\":" + std::to_string(start) + ",\"byteLength\":" + std::to_string(bytes.size()) + "}");
  }
  std::size_t AddFloats(const std::vector<float>& values, std::size_t each, const char* type, bool hasLimits = false) {
    Bytes bytes;
    for (const float value : values)
      PutLittle(bytes, std::bit_cast<std::uint32_t>(value));
    std::string limits;
    if (hasLimits && !values.empty()) {
      std::vector<float> low(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(each)), high = low;
      for (std::size_t i = 0; i < values.size(); ++i) {
        low[i % each] = std::min(low[i % each], values[i]);
        high[i % each] = std::max(high[i % each], values[i]);
      }
      limits = ",\"min\":" + Numbers(low) + ",\"max\":" + Numbers(high);
    }
    return AddAccessor(AddView(bytes), 5126, values.size() / each, type, limits);
  }
  std::size_t AddWhole(const std::vector<std::uint32_t>& values, std::size_t each, const char* type, int bytesEach) {
    Bytes bytes;
    for (const std::uint32_t value : values)
      PutLittle(bytes, value, bytesEach);
    return AddAccessor(AddView(bytes), bytesEach == 2 ? 5123 : 5125, values.size() / each, type, "");
  }
  std::size_t AddAccessor(std::size_t view, int component, std::size_t count, const char* type, const std::string& more) {
    return accessors.Add("{\"bufferView\":" + std::to_string(view) + ",\"componentType\":" + std::to_string(component) +
                         ",\"count\":" + std::to_string(count) + ",\"type\":\"" + type + "\"" + more + "}");
  }
};

Turn Normal(Turn turn) {
  const float size = std::sqrt(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2] + turn[3] * turn[3]);
  if (size > 0)
    for (float& value : turn)
      value /= size;
  return size > 0 ? turn : Turn{0, 0, 0, 1};
}
Turn Back(const Turn& q) { return {-q[0], -q[1], -q[2], q[3]}; }
// First `b`, then `a`
Turn Join(const Turn& a, const Turn& b) {
  return {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
          a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
}
Vector TurnBy(const Turn& q, const Vector& v) {
  const Vector axis = {q[0], q[1], q[2]};
  const Vector side = Cross(axis, v) * 2.0f;
  return v + side * q[3] + Cross(axis, side);
}

// The corners of the triangles in the commands for the graphics chip: numbers of a position, a normal and a texture coordinate; for
// fixed models a position, a normal, a colour and two texture coordinates. The readers of the models have checked them.
using Corner = std::array<std::uint16_t, 3>;
template <typename Corner>
std::vector<std::array<Corner, 3>> ReadTriangles(const Bytes& commands) {
  std::vector<std::array<Corner, 3>> out;
  for (std::size_t at = 0; at < commands.size();) {
    const int command = commands[at] & 0xF8;
    if (commands[at] == 0) {
      ++at;
      continue;
    }
    std::vector<Corner> corners(Big16(&commands[at + 1]));
    at += 3;
    for (Corner& corner : corners)
      for (std::uint16_t& number : corner) {
        number = Big16(&commands[at]);
        at += 2;
      }
    const bool isStrip = command == 0x98;
    for (std::size_t i = 0; i + 2 < corners.size(); i += isStrip ? 1 : 3) {
      const std::size_t odd = isStrip ? i % 2 : 0;
      const std::array<Corner, 3> triangle = {corners[i], corners[i + 1 + odd], corners[i + 2 - odd]};
      if (triangle[0][0] != triangle[1][0] && triangle[1][0] != triangle[2][0] && triangle[0][0] != triangle[2][0])
        out.push_back(triangle);
    }
  }
  return out;
}

// The materials in a simple form: the picture, or what glows. Reflections and details have no counterpart.
std::string MakeMaterial(const MaterialSet& set, std::size_t number, const std::vector<int>& textureOf, const std::string& name = "material",
                         const std::string& more = {}) {
  using Layer = MaterialSet::Layer;
  const MaterialSet::Material& material = set.materials[number];
  std::string color, glow;
  for (const Layer& layer : material.layers) {
    if (layer.texture < 0 || textureOf[static_cast<std::size_t>(layer.texture)] < 0)
      continue;
    const std::string texture = "{\"index\":" + std::to_string(textureOf[static_cast<std::size_t>(layer.texture)]) + "}";
    const bool isGlow = layer.kind == Layer::kGlow || layer.kind == Layer::kGlow2;
    if (color.empty() && (isGlow || layer.kind == Layer::kPicture || layer.kind == Layer::kPicture2 || layer.kind == Layer::kShinyPicture))
      color = ",\"baseColorTexture\":" + texture;
    if (glow.empty() && isGlow) // the game shows the first one at half its brightness
      glow = ",\"emissiveTexture\":" + texture + ",\"emissiveFactor\":[0.5,0.5,0.5]";
  }
  const char* mode = material.blending == MaterialSet::Blending::Holes         ? ",\"alphaMode\":\"MASK\""
                     : material.blending == MaterialSet::Blending::Transparent ? ",\"alphaMode\":\"BLEND\""
                                                                             : "";
  return "{\"name\":" + Quote(name + "_" + std::to_string(number)) + ",\"pbrMetallicRoughness\":{\"metallicFactor\":0,\"roughnessFactor\":1" + color +
         "}" + glow + mode + ",\"doubleSided\":" + (material.twoSided ? "true" : "false") + more + "}";
}

std::string FileStem(const std::string& name) {
  const std::size_t start = name.find_last_of("\\/") + 1;
  return name.substr(start, name.find_last_of('.') - start);
}

// The two parts of the file: the text, and the numbers and pictures
Bytes Pack(std::string json, const Bytes& data) {
  json.resize((json.size() + 3) & ~std::size_t{3}, ' ');

  Bytes out = {'g', 'l', 'T', 'F'};
  PutLittle(out, 2);
  PutLittle(out, static_cast<std::uint32_t>(12 + 8 + json.size() + 8 + data.size()));
  PutLittle(out, static_cast<std::uint32_t>(json.size()));
  PutLittle(out, 0x4E4F534A); // JSON
  out.insert(out.end(), json.begin(), json.end());
  PutLittle(out, static_cast<std::uint32_t>(data.size()));
  PutLittle(out, 0x004E4942); // BIN
  out.insert(out.end(), data.begin(), data.end());
  return out;
}

// The corners of a level's shapes, which have more values than those of a character
struct Shape {
  std::vector<float> positions, normals;
  std::array<std::vector<float>, 2> coordinates;
  Bytes colors;
  std::map<std::size_t, std::vector<std::uint32_t>> triangles; // by their material

  std::uint32_t Add(const Vector& position, const Vector& normal, const std::uint8_t* color, const std::array<float, 2>& first,
                    const std::array<float, 2>& second) {
    const Vector direction = Direction(normal, {0, 1, 0});
    positions.insert(positions.end(), position.begin(), position.end());
    normals.insert(normals.end(), direction.begin(), direction.end());
    colors.insert(colors.end(), color, color + 4);
    coordinates[0].insert(coordinates[0].end(), first.begin(), first.end());
    coordinates[1].insert(coordinates[1].end(), second.begin(), second.end());
    return static_cast<std::uint32_t>(positions.size() / 3 - 1);
  }
};

Shape MakeShape(const Character& character) {
  constexpr std::uint8_t kWhite[4] = {255, 255, 255, 255};
  Shape shape;
  std::map<Corner, std::uint32_t> numbers;
  for (const Character::Piece& piece : character.pieces)
    for (const auto& triangle : ReadTriangles<Corner>(piece.commands))
      for (const Corner& corner : triangle) {
        const auto [found, isNew] = numbers.emplace(corner, 0);
        if (isNew)
          found->second = shape.Add(character.vertices[corner[0]].position, character.vertices[corner[1]].normal, kWhite,
                                    character.coordinates[corner[2]], {});
        shape.triangles[piece.material].push_back(found->second);
      }
  return shape;
}

Shape MakeShape(const Model& model) {
  using ModelCorner = std::array<std::uint16_t, 5>;
  Shape shape;
  std::map<std::pair<std::size_t, ModelCorner>, std::uint32_t> numbers;
  for (const Model::Strips& strips : model.strips) {
    const Model::Vertices& set = model.vertices[strips.vertices];
    const auto pair = [&](std::size_t which, std::size_t number) {
      const Bytes& data = set.coordinates[which];
      const auto one = [&](std::size_t i) {
        return set.shortCoordinates[which] ? static_cast<float>(static_cast<std::int16_t>(Big16(&data[number * 4 + i * 2]))) / 512
                                           : BigFloat(&data[number * 8 + i * 4]);
      };
      return std::array{one(0), one(1)};
    };
    for (const auto& triangle : ReadTriangles<ModelCorner>(strips.commands))
      for (const ModelCorner& corner : triangle) {
        const auto [found, isNew] = numbers.emplace(std::pair{strips.vertices, corner}, 0);
        if (isNew) {
          Vector normal;
          for (std::size_t i = 0; i < 3; ++i)
            normal[i] = static_cast<std::int8_t>(set.normals[std::size_t{corner[1]} * 3 + i]);
          found->second = shape.Add(set.Position(corner[0]), normal, &set.colors[std::size_t{corner[2]} * 4], pair(0, corner[3]), pair(1, corner[4]));
        }
        shape.triangles[strips.material].push_back(found->second);
      }
  }
  for (const Model::Triangle& triangle : model.triangles)
    for (const auto& corner : triangle.corners)
      shape.triangles[triangle.material].push_back(
          shape.Add(corner.position, corner.normal, corner.color.data(), corner.coordinates[0], corner.coordinates[1]));
  return shape;
}

} // namespace

std::vector<std::uint8_t> MakeGltf(const GltfCharacter& input, const GltfProgress& progress) {
  const Character& character = input.character;
  File file;

  List images, textures, materials;
  std::vector<int> textureOf;
  for (std::size_t i = 0; i < character.textureNames.size(); ++i) {
    if (progress && !progress("Encoding textures", i, character.textureNames.size()))
      return {};
    textureOf.push_back(-1);
    if (i >= input.textures.size() || !input.textures[i])
      continue;
    const std::size_t image = images.Add("{\"name\":" + Quote(FileStem(character.textureNames[i])) + ",\"mimeType\":\"image/png\",\"bufferView\":" +
                                         std::to_string(file.AddView(MakePng(*input.textures[i]))) + "}");
    textureOf.back() = static_cast<int>(textures.Add("{\"source\":" + std::to_string(image) + ",\"sampler\":0}"));
  }
  for (std::size_t i = 0; i < character.materials.size(); ++i)
    materials.Add(MakeMaterial(character, i, textureOf));

  // The vertices: each different corner of a triangle once
  std::map<Corner, std::uint32_t> numbers;
  std::vector<Corner> corners;
  std::vector<std::pair<std::size_t, std::vector<std::uint32_t>>> pieces; // material, corners of the triangles
  for (const Character::Piece& piece : character.pieces) {
    auto& [material, indices] = pieces.emplace_back(piece.material, std::vector<std::uint32_t>{});
    for (const auto& triangle : ReadTriangles<Corner>(piece.commands))
      for (const Corner& corner : triangle) {
        const auto [found, isNew] = numbers.emplace(corner, static_cast<std::uint32_t>(corners.size()));
        if (isNew)
          corners.push_back(corner);
        indices.push_back(found->second);
      }
  }
  std::vector<float> positions, normals, coordinates, weights;
  std::vector<std::uint32_t> joints;
  for (const Corner& corner : corners) {
    const Character::Vertex& vertex = character.vertices[corner[0]];
    const Vector normal = Direction(character.vertices[corner[1]].normal, {0, 1, 0});
    positions.insert(positions.end(), vertex.position.begin(), vertex.position.end());
    normals.insert(normals.end(), normal.begin(), normal.end());
    coordinates.insert(coordinates.end(), character.coordinates[corner[2]].begin(), character.coordinates[corner[2]].end());
    std::array<float, 4> weight{};
    std::array<std::uint32_t, 4> bones{};
    std::size_t count = 0;
    for (std::size_t i = 0; i < 3; ++i) {
      if (vertex.weights[i] == 0)
        continue;
      const auto same = std::find(bones.begin(), bones.begin() + static_cast<std::ptrdiff_t>(count), vertex.bones[i]);
      const auto at = static_cast<std::size_t>(same - bones.begin());
      count = std::max(count, at + 1);
      bones[at] = vertex.bones[i];
      weight[at] += vertex.weights[i];
    }
    weights.insert(weights.end(), weight.begin(), weight.end());
    joints.insert(joints.end(), bones.begin(), bones.end());
  }
  const std::string attributes = "{\"POSITION\":" + std::to_string(file.AddFloats(positions, 3, "VEC3", true)) +
                                 ",\"NORMAL\":" + std::to_string(file.AddFloats(normals, 3, "VEC3")) +
                                 ",\"TEXCOORD_0\":" + std::to_string(file.AddFloats(coordinates, 2, "VEC2")) +
                                 ",\"JOINTS_0\":" + std::to_string(file.AddWhole(joints, 4, "VEC4", 2)) +
                                 ",\"WEIGHTS_0\":" + std::to_string(file.AddFloats(weights, 4, "VEC4")) + "}";
  List targets, targetNames, targetWeights;
  if (input.targets) {
    for (std::size_t i = 0; i < input.targets->targets.size(); ++i) {
      std::vector<Vector> moves(character.vertices.size());
      for (const auto& move : input.targets->targets[i])
        moves[move.vertex] = move.move;
      std::vector<float> values;
      for (const Corner& corner : corners)
        values.insert(values.end(), moves[corner[0]].begin(), moves[corner[0]].end());
      targets.Add("{\"POSITION\":" + std::to_string(file.AddFloats(values, 3, "VEC3", true)) + "}");
      targetNames.Add("\"face_" + std::to_string(i + 1) + "\"");
      targetWeights.Add("0");
    }
  }
  List primitives;
  for (const auto& [material, indices] : pieces)
    if (!indices.empty())
      primitives.Add("{\"attributes\":" + attributes + ",\"indices\":" + std::to_string(file.AddWhole(indices, 1, "SCALAR", 4)) +
                     ",\"material\":" + std::to_string(material) + (targets.count > 0 ? ",\"targets\":" + targets.All() : "") + "}");

  // Node 0 holds everything, and turns it around: the characters of the game look along -z, those of glTF along z. Node 1 is the
  // shape, then follow the bones. The file has the way from the model at rest to each bone; here each bone needs its place against
  // its parent.
  constexpr std::size_t kFirstBone = 2;
  std::vector<float> inverses;
  List bones, joined;
  std::vector<std::string> children(character.bones.size());
  for (std::size_t i = 0; i < character.bones.size(); ++i)
    if (const int parent = character.bones[i].parent; parent >= 0) {
      std::string& list = children[static_cast<std::size_t>(parent)];
      list += (list.empty() ? "" : ",") + std::to_string(kFirstBone + i);
    }
  for (std::size_t i = 0; i < character.bones.size(); ++i) {
    const Character::Bone& bone = character.bones[i];
    const Turn turn = Normal(bone.restTurn);
    const Vector move = TurnBy(turn, bone.restMove); // first the move, then the turn
    for (const Vector& axis : {Vector{1, 0, 0}, Vector{0, 1, 0}, Vector{0, 0, 1}}) {
      const Vector column = TurnBy(turn, axis);
      inverses.insert(inverses.end(), {column[0], column[1], column[2], 0});
    }
    inverses.insert(inverses.end(), {move[0], move[1], move[2], 1});

    Turn ownTurn = Back(turn);
    Vector ownMove = bone.restMove * -1.0f;
    if (bone.parent >= 0) {
      const Character::Bone& parent = character.bones[static_cast<std::size_t>(bone.parent)];
      const Turn parentTurn = Normal(parent.restTurn);
      ownMove = TurnBy(parentTurn, ownMove + parent.restMove);
      ownTurn = Normal(Join(parentTurn, ownTurn));
    }
    bones.Add("{\"name\":" + Quote(input.boneNames[i]) + ",\"translation\":" + Numbers(ownMove) + ",\"rotation\":" + Numbers(ownTurn) +
              (children[i].empty() ? "" : ",\"children\":[" + children[i] + "]") + "}");
    joined.Add(std::to_string(kFirstBone + i));
  }
  const std::size_t inverse = file.AddFloats(inverses, 16, "MAT4");

  // Every bone gets its turn and place in every animation, so that nothing stays from the one shown before.
  List animations;
  for (const GltfClip& clip : input.clips) {
    const Animation& animation = clip.animation;
    if (progress && !progress("Encoding animations", animations.count, input.clips.size()))
      return {};
    std::vector<float> times;
    for (std::size_t frame = 0; frame < animation.frames; ++frame)
      times.push_back(static_cast<float>(frame) / static_cast<float>(animation.framesPerSecond));
    const std::size_t allTimes = file.AddFloats(times, 1, "SCALAR", true), firstTime = file.AddFloats({0}, 1, "SCALAR", true);
    List samplers, channels;
    const auto add = [&](std::size_t bone, const char* path, const std::vector<float>& values, std::size_t each) {
      bool isStill = true;
      for (std::size_t i = each; i < values.size() && isStill; ++i)
        isStill = values[i] == values[i % each];
      const std::size_t output = file.AddFloats(isStill ? std::vector<float>(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(each)) : values,
                                                each, each == 4 ? "VEC4" : "VEC3");
      const std::size_t sampler = samplers.Add("{\"input\":" + std::to_string(isStill ? firstTime : allTimes) + ",\"output\":" + std::to_string(output) + "}");
      channels.Add("{\"sampler\":" + std::to_string(sampler) + ",\"target\":{\"node\":" + std::to_string(kFirstBone + bone) + ",\"path\":\"" + path + "\"}}");
    };
    for (std::size_t bone = 0; bone < animation.bones; ++bone) {
      std::vector<float> turns, moves;
      Turn last{};
      for (std::size_t frame = 0; frame < animation.frames; ++frame) {
        const Animation::Key& key = animation.keys[frame * animation.bones + bone];
        Turn turn = Normal(key.turn);
        if (turn[0] * last[0] + turn[1] * last[1] + turn[2] * last[2] + turn[3] * last[3] < 0) // the same turn, the short way
          for (float& value : turn)
            value = -value;
        last = turn;
        const Vector move = bone == 0 ? key.move : character.bones[bone].offset + key.move; // the first bone has no offset
        turns.insert(turns.end(), turn.begin(), turn.end());
        moves.insert(moves.end(), move.begin(), move.end());
      }
      add(bone, "rotation", turns, 4);
      add(bone, "translation", moves, 3);
    }
    animations.Add("{\"name\":" + Quote(clip.name) + ",\"samplers\":" + samplers.All() + ",\"channels\":" + channels.All() + "}");
  }

  file.data.resize((file.data.size() + 3) & ~std::size_t{3});
  std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"vexxed-files\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"name\":" +
                     Quote(input.name) + ",\"rotation\":[0,1,0,0],\"children\":[1,2]},{\"name\":" + Quote(input.name + "_mesh") + ",\"mesh\":0,\"skin\":0}," + bones.text +
                     "],\"meshes\":[{\"name\":" + Quote(input.name) + ",\"primitives\":" + primitives.All();
  if (targets.count > 0)
    json += ",\"weights\":" + targetWeights.All() + ",\"extras\":{\"targetNames\":" + targetNames.All() + "}";
  json += "}],\"skins\":[{\"inverseBindMatrices\":" + std::to_string(inverse) + ",\"skeleton\":2,\"joints\":" + joined.All() + "}]";
  for (const auto& [name, list] : {std::pair<const char*, const List&>{"materials", materials}, {"images", images}, {"textures", textures}, {"animations", animations}})
    if (list.count > 0)
      json += ",\"" + std::string(name) + "\":" + list.All();
  if (textures.count > 0)
    json += ",\"samplers\":[{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":10497,\"wrapT\":10497}]";
  json += ",\"accessors\":" + file.accessors.All() + ",\"bufferViews\":" + file.views.All() + ",\"buffers\":[{\"byteLength\":" + std::to_string(file.data.size()) + "}]}";
  return Pack(json, file.data);
}

std::vector<std::uint8_t> MakeGltf(const std::string& name, const std::vector<GltfModel>& models, const std::vector<GltfPlace>& places,
                                   const GltfProgress& progress) {
  File file;
  List images, textures, materials, meshes;
  std::map<std::string, int> known; // numbers of the pictures by their names
  std::vector<int> meshOf;
  for (const GltfModel& input : models) {
    if (progress && !progress("Encoding models", meshOf.size(), models.size()))
      return {};
    const MaterialSet& set = input.model ? static_cast<const MaterialSet&>(*input.model) : *input.character;
    std::vector<int> textureOf;
    for (std::size_t i = 0; i < set.textureNames.size(); ++i) {
      const auto [found, isNew] = known.emplace(set.textureNames[i], -1);
      if (isNew && i < input.textures.size() && input.textures[i]) {
        const std::size_t image = images.Add("{\"name\":" + Quote(FileStem(set.textureNames[i])) + ",\"mimeType\":\"image/png\",\"bufferView\":" +
                                             std::to_string(file.AddView(MakePng(*input.textures[i]))) + "}");
        found->second = static_cast<int>(textures.Add("{\"source\":" + std::to_string(image) + ",\"sampler\":0}"));
      }
      textureOf.push_back(found->second);
    }
    const std::size_t firstMaterial = materials.count;
    for (std::size_t i = 0; i < set.materials.size(); ++i) {
      List layers;
      for (const MaterialSet::Layer& layer : set.materials[i].layers)
        layers.Add(Numbers(std::array{static_cast<float>(layer.kind), layer.texture < 0 ? -1.0f : static_cast<float>(textureOf[static_cast<std::size_t>(layer.texture)]),
                                      static_cast<float>(layer.coordinates), layer.opacity, layer.scaleU, layer.scaleV}));
      materials.Add(MakeMaterial(set, i, textureOf, input.name, ",\"extras\":{\"layers\":" + layers.All() + "}"));
    }

    const Shape shape = input.model ? MakeShape(*input.model) : MakeShape(*input.character);
    if (shape.triangles.empty()) {
      meshOf.push_back(-1);
      continue;
    }
    const std::size_t colors = file.AddAccessor(file.AddView(shape.colors), 5121, shape.colors.size() / 4, "VEC4", ",\"normalized\":true");
    const std::string attributes = "{\"POSITION\":" + std::to_string(file.AddFloats(shape.positions, 3, "VEC3", true)) +
                                   ",\"NORMAL\":" + std::to_string(file.AddFloats(shape.normals, 3, "VEC3")) +
                                   ",\"TEXCOORD_0\":" + std::to_string(file.AddFloats(shape.coordinates[0], 2, "VEC2")) +
                                   ",\"TEXCOORD_1\":" + std::to_string(file.AddFloats(shape.coordinates[1], 2, "VEC2")) +
                                   ",\"COLOR_0\":" + std::to_string(colors) + "}";
    List primitives;
    for (const auto& [material, indices] : shape.triangles)
      primitives.Add("{\"attributes\":" + attributes + ",\"indices\":" + std::to_string(file.AddWhole(indices, 1, "SCALAR", 4)) +
                     ",\"material\":" + std::to_string(firstMaterial + material) + "}");
    meshOf.push_back(static_cast<int>(meshes.Add("{\"name\":" + Quote(input.name) + ",\"primitives\":" + primitives.All() + "}")));
  }

  List nodes, inside;
  for (const GltfPlace& one : places) {
    if (meshOf[one.model] < 0)
      continue;
    std::vector<float> matrix; // column by column
    for (std::size_t column = 0; column < 4; ++column)
      for (std::size_t row = 0; row < 4; ++row)
        matrix.push_back(row < 3 ? one.place[row][column] : column == 3 ? 1.0f : 0.0f);
    nodes.Add("{\"name\":" + Quote(models[one.model].name) + ",\"mesh\":" + std::to_string(meshOf[one.model]) + ",\"matrix\":" + Numbers(matrix) + "}");
    inside.Add(std::to_string(inside.count));
  }
  const std::size_t root = nodes.Add("{\"name\":" + Quote(name) + ",\"children\":" + inside.All() + "}");
  std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"vexxed-files\"},\"scene\":0,\"scenes\":[{\"nodes\":[" + std::to_string(root) +
                     "]}],\"nodes\":" + nodes.All();
  for (const auto& [key, list] : {std::pair<const char*, const List&>{"meshes", meshes}, {"materials", materials}, {"images", images}, {"textures", textures}})
    if (list.count > 0)
      json += ",\"" + std::string(key) + "\":" + list.All();
  if (textures.count > 0)
    json += ",\"samplers\":[{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":10497,\"wrapT\":10497}]";
  file.data.resize((file.data.size() + 3) & ~std::size_t{3});
  json += ",\"accessors\":" + file.accessors.All() + ",\"bufferViews\":" + file.views.All() + ",\"buffers\":[{\"byteLength\":" + std::to_string(file.data.size()) + "}]}";
  return Pack(json, file.data);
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
  for (std::size_t i = 0; i < count; ++i) {
    char name[24];
    std::snprintf(name, sizeof name, "bone_%02zu", i);
    names.emplace_back(name);
  }
  if (model == "data\\actors\\jinx\\jinx_model.atf" && count == std::size(kVexx))
    names.assign(std::begin(kVexx), std::end(kVexx));
  return names;
}

} // namespace vexxed
