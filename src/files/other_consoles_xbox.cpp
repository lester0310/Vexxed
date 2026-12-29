// The files of the Xbox that its graphics chip reads itself: see other_consoles.hpp
#include "other_consoles_parts.hpp"

#include <algorithm>
#include <map>
#include <utility>

namespace vexxed::other {
namespace {

constexpr std::uint32_t kStrip = 6;


// Reads the commands for the graphics chip (NV2A). Each begins with a u32: its number of values, and where they go.
std::vector<std::vector<std::uint32_t>> ReadStrips(View commands) {
  constexpr std::uint32_t kBeginEnd = 0x17FC, kShortNumbers = 0x1800, kNumbers = 0x1808, kNothing = 0, kWait = 0x100;
  std::vector<std::vector<std::uint32_t>> strips;
  bool isOpen = false;
  for (std::size_t at = 0; at < commands.size();) {
    const std::uint32_t head = U32(commands, at);
    const std::size_t count = head >> 18 & 0x7FF;
    const View values = Cut(commands, at + 4, count * 4);
    at += 4 + count * 4;
    switch (head & 0x1FFC) {
    case kBeginEnd:
      if (const std::uint32_t shape = U32(values, 0); shape != 0) {
        Check(shape == kStrip, "a piece of the model has an unknown shape");
        strips.emplace_back();
        isOpen = true;
      } else {
        isOpen = false;
      }
      break;
    case kShortNumbers:
      Check(isOpen);
      for (std::size_t i = 0; i < count * 2; ++i)
        strips.back().push_back(U16(values, i * 2));
      break;
    case kNumbers:
      Check(isOpen);
      for (std::size_t i = 0; i < count; ++i)
        strips.back().push_back(U32(values, i * 4));
      break;
    case kNothing:
    case kWait:
      break;
    default:
      throw BadFile{"a piece of the model has an unknown command"};
    }
  }
  std::erase_if(strips, [](const auto& strip) { return strip.size() < 3; });
  return strips;
}

std::array<float, 3> Normal(std::uint32_t packed) {
  const auto part = [&](int shift, int bits) {
    const auto value = static_cast<std::int32_t>(packed << (32 - shift - bits)) >> (32 - bits);
    return static_cast<float>(value) / static_cast<float>((1 << (bits - 1)) - 1);
  };
  return {part(0, 11), part(11, 11), part(22, 10)};
}

void PutColor(Bytes& out, View color) { out.insert(out.end(), {color[2], color[1], color[0], color[3]}); }

// Where a point is in a picture in Z-order: the bits of x and y in turn, as long as both have some
std::size_t PlaceInZ(std::size_t x, std::size_t y, std::size_t width, std::size_t height) {
  std::size_t place = 0;
  int shift = 0;
  for (std::size_t bit = 1; bit < width || bit < height; bit <<= 1) {
    if (bit < width)
      place |= std::size_t{(x & bit) != 0} << shift++;
    if (bit < height)
      place |= std::size_t{(y & bit) != 0} << shift++;
  }
  return place;
}

// DXT1 and CMPR are nearly the same: the bytes of the colours and the bits of the points are the other way round, and the
// GameCube puts four blocks together.
Bytes ToCmpr(View data, std::size_t width, std::size_t height) {
  const std::size_t across = std::max<std::size_t>((width + 3) / 4, 1), down = std::max<std::size_t>((height + 3) / 4, 1);
  Check(data.size() >= across * down * 8, "the texture is cut off");
  Bytes out;
  for (std::size_t y = 0; y < down; y += 2) {
    for (std::size_t x = 0; x < across; x += 2) {
      for (std::size_t i = 0; i < 4; ++i) {
        const View block = data.subspan((std::min(y + i / 2, down - 1) * across + std::min(x + i % 2, across - 1)) * 8, 8);
        out.insert(out.end(), {block[1], block[0], block[3], block[2]});
        for (std::size_t row = 4; row < 8; ++row)
          out.push_back(static_cast<std::uint8_t>((block[row] & 3) << 6 | (block[row] & 12) << 2 | (block[row] & 48) >> 2 | block[row] >> 6));
      }
    }
  }
  return out;
}

Bytes FromDxt3(View data, std::size_t width, std::size_t height) {
  const std::size_t across = std::max<std::size_t>((width + 3) / 4, 1), down = std::max<std::size_t>((height + 3) / 4, 1);
  Check(data.size() >= across * down * 16, "the texture is cut off");
  Bytes out(width * height * 4);
  for (std::size_t i = 0; i < across * down; ++i) {
    const View block = data.subspan(i * 16, 16);
    std::array<std::array<int, 3>, 4> colors;
    for (std::size_t c = 0; c < 2; ++c) {
      const int packed = U16(block, 8 + c * 2);
      colors[c] = {(packed >> 11) * 255 / 31, (packed >> 5 & 63) * 255 / 63, (packed & 31) * 255 / 31};
    }
    for (std::size_t part = 0; part < 3; ++part) {
      colors[2][part] = (2 * colors[0][part] + colors[1][part]) / 3;
      colors[3][part] = (colors[0][part] + 2 * colors[1][part]) / 3;
    }
    for (std::size_t point = 0; point < 16; ++point) {
      const std::size_t x = i % across * 4 + point % 4, y = i / across * 4 + point / 4;
      if (x >= width || y >= height)
        continue;
      std::uint8_t* const to = &out[(y * width + x) * 4];
      const auto& color = colors[block[12 + point / 4] >> point % 4 * 2 & 3];
      std::transform(color.begin(), color.end(), to, [](int value) { return static_cast<std::uint8_t>(value); });
      to[3] = static_cast<std::uint8_t>((block[point / 2] >> point % 2 * 4 & 15) * 17);
    }
  }
  return out;
}

} // namespace

Bytes XboxTexture(View file) {
  constexpr std::size_t kHead = 32, kLargest = 4096;
  const View data = Cut(file, kHead, U32(file, 8));
  const std::size_t width = U16(file, 16), height = U16(file, 18), levelCount = file[0x1F];
  const int format = file[0x1D];
  Check(width != 0 && height != 0 && width <= kLargest && height <= kLargest && levelCount <= 11, "the texture has an impossible size");
  std::vector<PictureLevel> levels;
  for (std::size_t i = 0; i < std::max<std::size_t>(levelCount, 1); ++i) {
    PictureLevel level{std::max<std::size_t>(width >> i, 1), std::max<std::size_t>(height >> i, 1), {}};
    const View at = levelCount == 0 ? data : data.subspan(std::min<std::size_t>(U32(data, i * 8), data.size()));
    const std::size_t points = level.width * level.height;
    if (format == 48) {
      level.data = ToCmpr(at, level.width, level.height);
    } else if (format == 50) {
      level.data = ToBlocks(level.width, level.height, FromDxt3(at, level.width, level.height));
    } else {
      Check(format == 41 || format == 42 || format == 53, "unknown texture format");
      const std::size_t size = format == 53 ? 2 : 4;
      Check(at.size() >= points * size, "the texture is cut off");
      Bytes rgba(points * 4);
      for (std::size_t y = 0; y < level.height; ++y) {
        for (std::size_t x = 0; x < level.width; ++x) {
          const View from = at.subspan(PlaceInZ(x, y, level.width, level.height) * size, size);
          std::uint8_t* const to = &rgba[(y * level.width + x) * 4];
          if (format == 53) {
            // These are no colours: they say how far hot air bends what is behind it. The port cannot do that yet, and draws the
            // picture itself. The Xbox has effects as large as the screen with them, which would hide everything. So nothing is seen.
            std::fill_n(to, 3, static_cast<std::uint8_t>(from[0] ^ 0x80)); // as on the GameCube, with 128 as the middle
            to[3] = 0;
          } else {
            to[0] = from[2];
            to[1] = from[1];
            to[2] = from[0];
            to[3] = format == 42 ? from[3] : 255;
          }
        }
      }
      level.data = ToBlocks(level.width, level.height, rgba);
    }
    levels.push_back(std::move(level));
  }
  // The port takes 1024 at most, like the GameCube.
  while (levels.size() > 1 && std::max(levels[0].width, levels[0].height) > 1024)
    levels.erase(levels.begin());
  return WritePicture(format == 48 ? PictureFormat::Cmpr : PictureFormat::Rgba8, levels, levelCount != 0);
}

Bytes XboxModel(const std::vector<Part>& parts) {
  constexpr std::size_t kHead = 12, kLit = 28, kLayered = 36; // with coordinates for one texture, or for two
  PartWriter out;
  const int file = out.Group("FILE", -1), mesh = out.Group("MESH", file);
  out.Add("TYPE", mesh, Turn(Data(parts, 1, "TYPE")));
  CopyMaterials(parts, out, mesh);
  if (const int top = Find(parts, 1, "NODE"); top >= 0)
    out.Add("BBOX", out.Group("NODE", mesh), Turn(Data(parts, top, "BBOX")));
  const int group = Find(parts, 1, "MTRL");
  const auto materials = static_cast<std::size_t>(std::count_if(parts.begin(), parts.end(), [&](const Part& part) { return part.parent == group && part.name == "MTRL"; }));
  std::vector<std::vector<ModelVertex>> lists;
  const int listGroup = Find(parts, 1, "VBFS");
  for (const Part& part : parts) {
    if (part.name != "VBUF" || part.parent != listGroup)
      continue;
    const std::size_t size = U32(part.data, 4), count = U32(part.data, 8);
    Check(size == kLit || size == kLayered, "the model has vertices of an unknown kind");
    Check(count <= part.data.size() / size, "the file is cut off");
    auto& list = lists.emplace_back(count);
    for (std::size_t i = 0; i < count; ++i) {
      const View from = Cut(part.data, kHead + i * size, size);
      list[i].Set(ModelVertex::kPlace, Turn(from.first(12)));
      list[i].SetNormal(Normal(U32(from, 12)));
      Bytes color;
      PutColor(color, from.subspan(16, 4));
      list[i].Set(ModelVertex::kColor, color);
      for (std::size_t set = 0; set < 2; ++set)
        list[i].Set(ModelVertex::kCoordinates + set, Turn(from.subspan(size == kLayered ? 20 + set * 8 : 20, 8)));
    }
  }
  std::vector<ModelPiece> pieces;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    const int number = static_cast<int>(i);
    if (parts[i].name != "GEOM")
      continue;
    const View info = Data(parts, number, "INFO"), commands = Data(parts, number, "PBUF");
    const std::uint32_t material = U32(info, 0), list = U32(info, 4);
    // Marks for the developers, which are never drawn, have no material. The GameCube has no pieces for them.
    if (material >= materials)
      continue;
    Check(list < lists.size(), "a piece of the model is incomplete");
    pieces.push_back({material, &lists[list], ReadStrips(Cut(commands, 4, U32(commands, 0))), {}});
  }
  WritePieces(parts, out, mesh, pieces);
  CopyTriangles(parts, out, mesh, PutColor);
  CopyCollision(parts, out, file);
  return out.Finish();
}

// The targets for facial expressions. TGTS: u32 number of targets, u32 number of sets, a u16 piece for each set, u32 number
// of ranges, u16 sets and u16 first set for each, a u16 range for each target. TDAT: f32 version, u32 size of a move, 12
// bytes for each set (u32 1, u32 where its moves begin), u32 size of all moves, the moves. A set has a move for every vertex
// of the list of its piece. Darby's sets are of two lists.
struct XboxTargets {
  std::vector<int> firsts; // for each list of vertices: the `moved` of its first vertex, or -1 if no set is of it
  std::vector<SkinTarget> targets;
};

XboxTargets ReadTargets(const std::vector<Part>& parts, View pieces, const std::vector<std::size_t>& starts, std::size_t vertexSize) {
  XboxTargets out{std::vector<int>(starts.size() - 1, -1), {}};
  const int morph = Find(parts, 1, "MORP");
  if (morph < 0)
    return out;
  const View heads = Data(parts, morph, "TGTS"), moves = Data(parts, morph, "TDAT");
  const std::size_t targetCount = U32(heads, 0), setCount = U32(heads, 4), pieceCount = U32(pieces, 0);
  constexpr std::size_t kMove = 12;
  Check(F32(moves, 0) == 2.4f && U32(moves, 4) == kMove && targetCount <= 256 && setCount <= 256, "the targets have an unknown version");
  const std::size_t ranges = 8 + setCount * 2 + 4, rangeCount = U32(heads, ranges - 4), own = ranges + rangeCount * 4;
  const View points = Cut(moves, 8 + setCount * kMove + 4, U32(moves, 8 + setCount * kMove));

  std::vector<std::size_t> lists; // of each set
  std::size_t count = 0;
  for (std::size_t s = 0; s < setCount; ++s) {
    const std::size_t piece = U16(heads, 8 + s * 2);
    Check(piece < pieceCount, "a target of the model is damaged");
    const std::size_t list = U32(pieces, 4 + piece * 20);
    Check(list < out.firsts.size(), "a target of the model is damaged");
    lists.push_back(list);
    if (out.firsts[list] < 0) {
      out.firsts[list] = static_cast<int>(count);
      count += (starts[list + 1] - starts[list]) / vertexSize;
    }
  }

  for (std::size_t t = 0; t < targetCount; ++t) {
    SkinTarget& target = out.targets.emplace_back();
    target.moves.resize(count);
    const std::size_t range = U16(heads, own + t * 2);
    Check(range < rangeCount, "a target of the model is damaged");
    const std::size_t sets = U16(heads, ranges + range * 4), first = U16(heads, ranges + range * 4 + 2);
    Check(first <= setCount && sets <= setCount - first, "a target of the model is damaged");
    for (std::size_t s = first; s < first + sets; ++s) {
      const std::size_t size = (starts[lists[s] + 1] - starts[lists[s]]) / vertexSize;
      const View from = Cut(points, U32(moves, 8 + s * kMove + 4), size * kMove);
      for (std::size_t i = 0; i < size; ++i)
        target.moves[static_cast<std::size_t>(out.firsts[lists[s]]) + i] = {F32(from, i * kMove), F32(from, i * kMove + 4), F32(from, i * kMove + 8)};
    }
  }
  return out;
}

Bytes XboxSkin(const std::vector<Part>& parts) {
  constexpr std::size_t kVertex = 27;
  constexpr int kFirstBone = -96, kBoneStep = 3, kNotABone = 19; // the numbers there are for the program of the chip
  const View data = Data(parts, 1, "VRTS");
  const std::size_t listCount = U32(data, 0);
  Check(listCount != 0 && listCount <= 16, "the model has a damaged list of vertices");
  const std::size_t head = 4 + listCount * 16 + 4;
  const std::size_t size = U32(data, head - 4);
  const View all = Cut(data, head, size);
  std::vector<std::size_t> starts;
  for (std::size_t i = 0; i < listCount; ++i) {
    Check(U32(data, 4 + i * 4) == kVertex, "the model has vertices of an unknown kind");
    starts.push_back(U32(data, 4 + listCount * 4 + i * 12 + 4));
    Check(starts.back() <= size && (i == 0 || starts[i] >= starts[i - 1]), "the model has a damaged list of vertices");
  }
  starts.push_back(size);

  const View bones = Data(parts, 1, "MTRX"), groups = Data(parts, 1, "SUBC"), pieces = Data(parts, 1, "CNKS"), lists = Data(parts, 1, "DLST");
  const std::size_t boneCount = U16(bones, 0), groupCount = U32(groups, 0), pieceCount = U32(pieces, 0), commandCount = U32(lists, 0);
  Check(commandCount <= lists.size() / 8 && groupCount <= groups.size() / 12, "a piece of the model is damaged");
  const View commands = lists.subspan(std::min(4 + commandCount * 8 + 8, lists.size()));
  const std::size_t skeleton = U32(Data(parts, Find(parts, 1, "SKEL"), "HDR"), 0);

  const XboxTargets morph = ReadTargets(parts, pieces, starts, kVertex);
  std::vector<SkinVertex> vertices;
  std::vector<SkinPiece> written;
  for (std::size_t p = 0; p < pieceCount; ++p) {
    const auto field = [&](std::size_t i) { return U32(pieces, 4 + p * 20 + i * 4); };
    const std::size_t list = field(0), count = field(3), first = field(4);
    Check(list < listCount && count <= groupCount && first <= groupCount - count, "a piece of the model is damaged");
    const View mine = all.subspan(starts[list], starts[list + 1] - starts[list]);
    SkinPiece piece{field(1), {}, {}};
    for (std::size_t g = first; g < first + count; ++g) {
      const std::size_t groupBones = U32(groups, 4 + g * 12), firstBone = U32(groups, 8 + g * 12), command = U32(groups, 12 + g * 12);
      Check(command < commandCount, "a piece of the model is damaged");
      const View own = Cut(commands, U32(lists, 4 + command * 4) & 0x7FFFFFFF, U32(lists, 4 + (commandCount + command) * 4));
      std::map<std::uint32_t, std::uint32_t> known; // the same vertex can follow other bones in the next group
      for (auto strip : ReadStrips(own)) {
        for (std::uint32_t& number : strip) {
          const auto [found, isNew] = known.emplace(number, static_cast<std::uint32_t>(vertices.size()));
          if (isNew) {
            const View from = Cut(mine, std::size_t{number} * kVertex, kVertex);
            SkinVertex vertex;
            for (std::size_t i = 0; i < 3; ++i)
              vertex.position[i] = static_cast<float>(static_cast<std::int16_t>(U16(from, i * 2))) / 1024;
            vertex.normal = Normal(U32(from, 6));
            vertex.coordinates = {F32(from, 10), F32(from, 14)};
            for (std::size_t i = 0; i < 3; ++i) {
              vertex.weights[i] = static_cast<float>(from[24 + i]) / 255;
              if (from[24 + i] == 0)
                continue;
              const int registers = static_cast<std::int16_t>(U16(from, 18 + i * 2)) - kFirstBone;
              const int place = registers / kBoneStep - (registers / kBoneStep > kNotABone ? 1 : 0);
              Check(registers >= 0 && registers % kBoneStep == 0 && registers / kBoneStep != kNotABone && static_cast<std::size_t>(place) < groupBones,
                    "a vertex follows a bone that does not exist");
              const std::size_t at = firstBone + static_cast<std::size_t>(place);
              Check(at < boneCount, "a vertex follows a bone that does not exist");
              vertex.bones[i] = U16(bones, 4 + at * 2);
              Check(vertex.bones[i] < skeleton, "a vertex follows a bone that does not exist");
            }
            if (morph.firsts[list] >= 0)
              vertex.moved = morph.firsts[list] + static_cast<int>(number);
            vertices.push_back(vertex);
          }
          number = found->second;
        }
        piece.strips.push_back(std::move(strip));
      }
    }
    written.push_back(std::move(piece));
  }

  return WriteSkin(parts, vertices, written, morph.targets);
}

} // namespace vexxed::other
