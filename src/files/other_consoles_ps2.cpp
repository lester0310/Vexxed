// The files of the PlayStation 2 that its graphics chip reads itself: see docs/notes/ps2-discs.md
#include "other_consoles_parts.hpp"

#include <algorithm>
#include <utility>

namespace vexxed::other {
namespace {

// How the memory of the graphics chip is divided. A page has 32 blocks; which is where depends on the format.
constexpr std::array<std::array<std::uint8_t, 8>, 4> kBlocks32 = {{{0, 1, 4, 5, 16, 17, 20, 21}, {2, 3, 6, 7, 18, 19, 22, 23}, {8, 9, 12, 13, 24, 25, 28, 29}, {10, 11, 14, 15, 26, 27, 30, 31}}};
constexpr std::array<std::array<std::uint8_t, 4>, 8> kBlocks4 = {{{0, 2, 8, 10}, {1, 3, 9, 11}, {4, 6, 12, 14}, {5, 7, 13, 15}, {16, 18, 24, 26}, {17, 19, 25, 27}, {20, 22, 28, 30}, {21, 23, 29, 31}}};
constexpr std::array<std::uint8_t, 16> kColumn32 = {0, 1, 4, 5, 8, 9, 12, 13, 2, 3, 6, 7, 10, 11, 14, 15};

// Where the points of a block of 16 rows are, counted in points. `step`: 8 for 4 bits, 4 for 8 bits
std::size_t PlaceInBlock(std::size_t x, std::size_t y, std::size_t step) {
  const std::size_t half = 16 * step, column = y / 4, row = y % 4;
  constexpr std::array<std::size_t, 8> kSteps = {0, 1, 4, 5, 8, 9, 12, 13};
  const bool isSwapped = (row >= 2) != (column % 2 == 1);
  const std::size_t i = x % 8;
  const std::size_t add = (row % 2 == 1 ? 2 * step : 0) + (row >= 2 ? 1 : 0);
  return kSteps[isSwapped ? (i + 4) % 8 : i] * step + add + x / 8 * 2 + column * half;
}

// The points were sent as if they had 32 bits, and the chip reads them as numbers of 4 or 8 bits.
Bytes Untangle(View data, std::size_t width, std::size_t height, int bits) {
  constexpr std::size_t kPage = 8192;
  const std::size_t sentWidth = width / 2, sentHeight = bits == 4 ? height / 4 : height / 2;
  Check(data.size() >= sentWidth * sentHeight * 4, "the texture is cut off");
  const std::size_t sentPages = std::max<std::size_t>((sentWidth + 63) / 64, 1);
  const std::size_t pageHeight = bits == 4 ? 128 : 64, pages = std::max<std::size_t>((width + 127) / 128, 1);
  Bytes memory(std::max((sentHeight + 31) / 32 * sentPages, (height + pageHeight - 1) / pageHeight * pages) * kPage);
  for (std::size_t y = 0; y < sentHeight; ++y) {
    for (std::size_t x = 0; x < sentWidth; ++x) {
      const std::size_t page = y / 32 * sentPages + x / 64;
      const std::size_t word = std::size_t{kBlocks32[y % 32 / 8][x % 64 / 8]} * 64 + y % 8 / 2 * 16 + kColumn32[y % 2 * 8 + x % 8];
      std::copy_n(data.begin() + static_cast<std::ptrdiff_t>((y * sentWidth + x) * 4), 4, memory.begin() + static_cast<std::ptrdiff_t>(page * kPage + word * 4));
    }
  }
  Bytes out(width * height);
  for (std::size_t y = 0; y < height; ++y) {
    for (std::size_t x = 0; x < width; ++x) {
      const std::size_t page = (y / pageHeight * pages + x / 128) * kPage;
      if (bits == 4) {
        const std::size_t place = PlaceInBlock(x % 32, y % 16, 8);
        const std::uint8_t both = memory[page + std::size_t{kBlocks4[y % 128 / 16][x % 128 / 32]} * 256 + place / 2];
        out[y * width + x] = both >> place % 2 * 4 & 15;
      } else {
        out[y * width + x] = memory[page + std::size_t{kBlocks32[y % 64 / 16][x % 128 / 16]} * 256 + PlaceInBlock(x % 16, y % 16, 4)];
      }
    }
  }
  return out;
}

// 128 is opaque. Colours have the same numbers as on the GameCube.
std::uint8_t Alpha(std::uint8_t value) { return static_cast<std::uint8_t>(std::min(value * 2, 255)); }
void PutColor(Bytes& out, View color) { out.insert(out.end(), {color[0], color[1], color[2], Alpha(color[3])}); }

struct Batch {
  std::vector<View> coordinates, normals, places;
  std::vector<std::array<std::uint8_t, 3>> triangles;
};

// The commands of the interface to the vector unit (VIF). Only the lists that they unpack matter here.
std::vector<Batch> ReadBatches(View packet) {
  std::vector<Batch> batches;
  std::size_t cycle = 1;
  for (std::size_t at = 0; at + 4 <= packet.size();) {
    const std::uint32_t code = U32(packet, at);
    const std::size_t command = code >> 24 & 0x7F, number = code >> 16 & 0xFF, value = code & 0xFFFF;
    at += 4;
    if (command >= 0x60) {
      const std::size_t numbers = (command >> 2 & 3) + 1, bits = 32u >> (command & 3), count = number == 0 ? 256 : number;
      const std::size_t size = (bits * numbers * count + 31) / 32 * 4;
      const View data = Cut(packet, at, size);
      at += size;
      if (numbers == 3 && bits == 8) {
        Check(!batches.empty(), "a piece of the model is damaged");
        for (std::size_t i = 0; i < count; ++i)
          batches.back().triangles.push_back({data[i * 3], data[i * 3 + 1], data[i * 3 + 2]});
      } else if (bits == 32 && cycle == 3) {
        std::vector<View> list;
        for (std::size_t i = 0; i < count; ++i)
          list.push_back(data.subspan(i * 4 * numbers, 4 * numbers));
        if (batches.empty() || !batches.back().places.empty())
          batches.emplace_back().coordinates = std::move(list);
        else if (batches.back().normals.empty())
          batches.back().normals = std::move(list);
        else
          batches.back().places = std::move(list);
      }
    } else if (command == 1) {
      cycle = std::max(value & 0xFF, value >> 8);
    } else if (command == 0x20) {
      at += 4;
    } else if (command == 0x30 || command == 0x31) {
      at += 16;
    } else if (command == 0x50 || command == 0x51) {
      at += value * 16;
    } else {
      Check(command <= 7 || (command >= 0x10 && command <= 0x17), "a piece of the model has an unknown command");
    }
  }
  return batches;
}

struct Corner {
  View place, normal;
};

// Whether the side of a triangle that is seen when its corners go to the left is the one to which their normals point.
// `slots`: what is at each place of the memory of the vector unit
bool LooksAlongNormals(const std::array<Corner, 256>& slots, const std::array<std::uint8_t, 3>& triangle) {
  std::array<std::array<float, 3>, 3> corners{};
  std::array<float, 3> normal{};
  for (std::size_t i = 0; i < 3; ++i) {
    const Corner& corner = slots[triangle[i]];
    if (corner.place.empty())
      return false;
    for (std::size_t axis = 0; axis < 3; ++axis) {
      corners[i][axis] = F32(corner.place, axis * 4);
      normal[axis] += F32(corner.normal, axis * 4);
    }
  }
  float along = 0;
  for (std::size_t axis = 0; axis < 3; ++axis) {
    const std::size_t next = (axis + 1) % 3, last = (axis + 2) % 3;
    const auto side = [&](std::size_t corner, std::size_t on) { return corners[corner][on] - corners[0][on]; };
    along += normal[axis] * (side(1, next) * side(2, last) - side(1, last) * side(2, next));
  }
  return along > 0;
}

} // namespace

Bytes Ps2Texture(View file) {
  constexpr std::size_t kHead = 32, kLargest = 1024;
  const std::size_t size = U32(file, 8), paletteSize = U32(file, 12), width = U16(file, 16), height = U16(file, 18), levels = file.size() > 31 ? file[31] : 0;
  const View data = Cut(file, kHead, size), palette = Cut(file, kHead + size, paletteSize);
  Check(width != 0 && height != 0 && width <= kLargest && height <= kLargest, "the texture has an impossible size");
  const View points = data.subspan(levels > 1 ? std::min<std::size_t>(U32(data, 0), size) : 0);
  Bytes rgba(width * height * 4);
  if (!palette.empty()) {
    const std::size_t count = palette.size() / 4;
    const int bits = count <= 16 ? 4 : 8;
    Bytes numbers;
    if (width >= (bits == 4 ? 32u : 16u) && height >= 16) {
      numbers = Untangle(points, width, height, bits);
    } else {
      Check(points.size() * 8 >= width * height * static_cast<std::size_t>(bits), "the texture is cut off");
      for (std::size_t i = 0; i < width * height; ++i)
        numbers.push_back(bits == 4 ? points[i / 2] >> i % 2 * 4 & 15 : points[i]);
    }
    for (std::size_t i = 0; i < numbers.size(); ++i) {
      std::size_t color = numbers[i];
      if (count == 256) // the chip stores such a palette in another order
        color = (color & ~std::size_t{0x18}) | (color & 8) << 1 | (color & 16) >> 1;
      const View from = Cut(palette, color * 4, 4);
      std::copy_n(from.begin(), 3, &rgba[i * 4]);
      rgba[i * 4 + 3] = Alpha(from[3]);
    }
  } else {
    const std::size_t bytes = points.size() / (width * height) >= 4 ? 4 : 3;
    Check(points.size() >= width * height * bytes, "unknown texture format");
    for (std::size_t i = 0; i < width * height; ++i) {
      std::copy_n(&points[i * bytes], 3, &rgba[i * 4]);
      rgba[i * 4 + 3] = bytes == 4 ? Alpha(points[i * 4 + 3]) : std::uint8_t{255};
    }
  }
  return WritePicture(PictureFormat::Rgba8, {{width, height, ToBlocks(width, height, rgba)}}, false);
}

Bytes Ps2Model(const std::vector<Part>& parts) {
  PartWriter out;
  const int file = out.Group("FILE", -1), mesh = out.Group("MESH", file);
  out.Add("TYPE", mesh, Turn(Data(parts, 1, "TYPE")));
  CopyMaterials(parts, out, mesh);
  if (const int top = Find(parts, 1, "NODE"); top >= 0)
    out.Add("BBOX", out.Group("NODE", mesh), Turn(Data(parts, top, "BBOX")));
  std::vector<ModelVertex> vertices;
  std::vector<ModelPiece> pieces;
  const int packetPart = Find(parts, 1, "PKTS");
  for (std::size_t i = 0; packetPart >= 0 && i < parts.size(); ++i) {
    if (parts[i].name != "GEOM")
      continue;
    const int number = static_cast<int>(i);
    const View packets = parts[static_cast<std::size_t>(packetPart)].data;
    ModelPiece piece{U32(Data(parts, number, "MTRL"), 0), &vertices, {}, {}};
    std::array<std::int64_t, 256> slots; // which vertex is at each place of the memory of the vector unit
    slots.fill(-1);
    std::array<Corner, 256> corners{}; // the same for the numbers of the disc
    for (const Batch& batch : ReadBatches(Cut(packets, U32(Data(parts, number, "OFFS"), 0), U32(Data(parts, number, "SIZE"), 0)))) {
      Check(batch.places.size() == batch.coordinates.size() && batch.normals.size() == batch.coordinates.size(), "a piece of the model is damaged");
      for (std::size_t v = 0; v < batch.places.size(); ++v) {
        const View uv = batch.coordinates[v], normal = Cut(batch.normals[v], 0, 16), place = Cut(batch.places[v], 0, 16);
        ModelVertex vertex;
        vertex.Set(ModelVertex::kPlace, Turn(place.first(12)));
        vertex.SetNormal({F32(normal, 0), F32(normal, 4), F32(normal, 8)});
        // The lowest byte of each number of the normal is a part of the colour.
        vertex.Set(ModelVertex::kColor, Bytes{normal[0], normal[4], normal[8], Alpha(normal[12])});
        vertex.Set(ModelVertex::kCoordinates, Turn(Cut(uv, 0, 8)));
        vertex.Set(ModelVertex::kCoordinates + 1, Turn(uv.size() >= 16 ? uv.subspan(8, 8) : uv.first(8)));
        const std::uint32_t slot = U32(place, 12);
        Check(slot < slots.size(), "a piece of the model is damaged");
        slots[slot] = static_cast<std::int64_t>(vertices.size());
        corners[slot] = {place, normal};
        vertices.push_back(vertex);
      }
      for (const auto& triangle : batch.triangles) {
        // They turn the other way round than on the GameCube. On the demo only about half of them do, so there the normals decide.
        const bool isTurned = !LooksAlongNormals(corners, triangle);
        for (const std::size_t corner : isTurned ? std::array<std::size_t, 3>{0, 2, 1} : std::array<std::size_t, 3>{0, 1, 2}) {
          const std::int64_t vertex = slots[triangle[corner]];
          Check(vertex >= 0, "a piece of the model uses vertices that do not exist");
          piece.triangles.push_back(static_cast<std::uint32_t>(vertex));
        }
      }
    }
    pieces.push_back(std::move(piece));
  }
  WritePieces(parts, out, mesh, pieces);
  CopyTriangles(parts, out, mesh, PutColor);
  CopyCollision(parts, out, file);
  return out.Finish();
}

Bytes Ps2Skin(const std::vector<Part>& parts) {
  constexpr std::size_t kLine = 16, kVertex = 32, kMark = 0x1234, kSlots = 256;
  constexpr std::uint32_t kEarlyMark = 0x12345678; // the prototype of November 2002
  constexpr std::uint32_t kContinues = 0x99999999, kUnpack = 0x6C;
  struct Group {
    std::vector<SkinVertex> vertices;
    std::vector<std::uint8_t> slots;
  };
  std::vector<Group> groups;
  // Where the vertices of each part of a group are: expressions move whole parts.
  struct Share {
    std::size_t group, first, count;
  };
  std::vector<Share> shares;
  const std::size_t skeleton = U32(Data(parts, Find(parts, 1, "SKEL"), "HDR"), 0);
  const View skin = Data(parts, 1, "SKIN"), places = Data(parts, 1, "SINF");
  const std::size_t blockCount = U32(skin, 0);
  Check(blockCount != 0 && blockCount <= places.size() / 4, "the model has a damaged list of vertices");
  for (std::size_t b = 0; b < blockCount; ++b) {
    const std::size_t entry = places.size() - (blockCount - b) * 4, start = kLine + U32(places, entry);
    const std::size_t end = b + 1 < blockCount ? kLine + U32(places, entry + 4) : skin.size();
    Check(end >= start, "the model has a damaged list of vertices");
    const View block = Cut(skin, start, end - start);
    const std::size_t shareCount = U16(block, 0);
    // The prototype numbers the bones of each run of blocks on their own.
    const auto boneAt = [&](std::size_t number) -> std::uint16_t {
      const int list = Find(parts, 1, "MTRX");
      Check(list >= 0, "a vertex follows a bone that does not exist");
      const std::size_t runs = U32(places, 4) / 4;
      for (std::size_t run = 0; run < runs; ++run)
        if (const std::size_t count = U16(places, 8 + run * 4), first = U16(places, 10 + run * 4); b >= first && b < first + count)
          return U16(parts[static_cast<std::size_t>(list)].data, 4 + (U32(Data(parts, 1, "SUBC"), 8 + run * 8) + number) * 2);
      throw BadFile{"a vertex follows a bone that does not exist"};
    };
    std::size_t at = kLine;
    for (std::size_t s = 0; s < shareCount; ++s) {
      const bool isEarly = U32(block, at + 12) == kEarlyMark;
      Check(isEarly || U16(block, at + 14) == kMark, "the model has a damaged list of vertices");
      const std::uint32_t code = U32(block, at);
      if (code != kContinues) {
        Check(code >> 24 == kUnpack, "the model has a damaged list of vertices");
        groups.emplace_back();
      }
      Check(!groups.empty(), "the model has a damaged list of vertices");
      Group& group = groups.back();
      const std::size_t withOneBone = isEarly ? 0 : U32(block, at + 8);
      const std::size_t count = isEarly ? U32(block, at + 8) : withOneBone + U16(block, at + 12);
      at += kLine;
      shares.push_back({groups.size() - 1, group.vertices.size(), count});
      for (std::size_t v = 0; v < count; ++v, at += kVertex) {
        const View from = Cut(block, at, kVertex);
        const bool hasOneBone = v < withOneBone;
        SkinVertex vertex;
        for (std::size_t i = 0; i < 3; ++i) {
          vertex.position[i] = F32(from, (hasOneBone ? 0 : 4) + i * 4);
          vertex.normal[i] = F32(from, 20 + i * 4);
        }
        group.slots.push_back(from[hasOneBone ? 12 : 0]);
        if (hasOneBone) {
          vertex.bones[0] = U16(from, 18) / 4;
          vertex.weights[0] = 1;
        } else {
          for (std::size_t i = 0; i < 3; ++i) {
            vertex.weights[i] = static_cast<float>(from[17 + i]) / 255;
            if (!isEarly)
              vertex.bones[i] = from[1 + i] / 4;
            else if (from[17 + i] != 0)
              vertex.bones[i] = boneAt(from[1 + i]);
          }
        }
        for (std::size_t i = 0; i < 3; ++i)
          Check(vertex.bones[i] < skeleton, "a vertex follows a bone that does not exist");
        group.vertices.push_back(vertex);
      }
    }
  }

  // The triangles, and the coordinates for the texture, of each group
  std::vector<std::vector<std::array<std::uint8_t, 3>>> triangles;
  const View commands = Data(parts, 1, "CTRL");
  for (std::size_t at = 4; at + 4 <= commands.size();) {
    const std::uint32_t code = U32(commands, at);
    const std::size_t command = code >> 24 & 0x7F, number = code >> 16 & 0xFF, count = number == 0 ? 256 : number;
    at += 4;
    if (command >= 0x60) {
      const std::size_t numbers = (command >> 2 & 3) + 1, bits = 32u >> (command & 3);
      const View data = Cut(commands, at, (bits * numbers * count + 31) / 32 * 4);
      at += data.size();
      if (numbers == 2 && bits == 32) {
        Check(triangles.size() < groups.size() && groups[triangles.size()].vertices.size() == count, "the model has a damaged list of triangles");
        for (std::size_t i = 0; i < count; ++i)
          groups[triangles.size()].vertices[i].coordinates = {F32(data, i * 8), F32(data, i * 8 + 4)};
        triangles.emplace_back();
      } else if (numbers == 3 && bits == 8) {
        Check(!triangles.empty(), "the model has a damaged list of triangles");
        for (std::size_t i = 0; i < count; ++i)
          triangles.back().push_back({data[i * 3], data[i * 3 + 1], data[i * 3 + 2]});
      }
    } else if (command == 0x20) {
      at += 4;
    } else {
      Check(command <= 7 || (command >= 0x10 && command <= 0x17), "a piece of the model has an unknown command");
    }
  }
  Check(triangles.size() == groups.size(), "the model has a damaged list of triangles");

  std::vector<SkinVertex> vertices;
  std::vector<std::size_t> firsts;
  for (const Group& group : groups) {
    firsts.push_back(vertices.size());
    vertices.insert(vertices.end(), group.vertices.begin(), group.vertices.end());
  }

  std::vector<SkinPiece> pieces;
  const View chunks = Data(parts, 1, "CNKS");
  const std::size_t chunkCount = U32(chunks, 0);
  for (std::size_t c = 0; c < chunkCount; ++c) {
    const std::size_t count = U32(chunks, 4 + c * 24), first = U32(chunks, 8 + c * 24);
    Check(first <= groups.size() && count <= groups.size() - first, "a piece of the model is damaged");
    SkinPiece piece{U32(chunks, 12 + c * 24), {}, {}};
    std::array<std::int64_t, kSlots> slots; // a vertex stays in its slot until another one replaces it
    slots.fill(-1);
    for (std::size_t g = first; g < first + count; ++g) {
      for (std::size_t v = 0; v < groups[g].slots.size(); ++v)
        slots[groups[g].slots[v]] = static_cast<std::int64_t>(firsts[g] + v);
      for (const auto& triangle : triangles[g]) {
        for (const std::size_t corner : {0, 1, 2}) { // unlike in models without a skeleton, they turn the right way round
          const std::int64_t vertex = slots[triangle[corner]];
          Check(vertex >= 0, "a piece of the model uses vertices that do not exist");
          piece.triangles.push_back(static_cast<std::uint32_t>(vertex));
        }
      }
    }
    pieces.push_back(std::move(piece));
  }

  // As on the GameCube, but the sets name shares instead of groups.
  std::vector<SkinTarget> targets;
  if (const int morph = Find(parts, 1, "MORP"); morph >= 0) {
    constexpr std::size_t kPoint = 16, kSet = 8;
    const View lists = Data(parts, morph, "TGTS"), moves = Data(parts, morph, "TDAT");
    const std::size_t targetCount = U32(lists, 0), setCount = U32(lists, 4);
    const float version = F32(moves, 0);
    Check((version == 3.1f || version == 3.0f) && setCount <= lists.size() / 2 && targetCount <= 256, "the targets have an unknown version");
    const std::size_t rangesAt = 8 + setCount * 2, rangeCount = U32(lists, rangesAt), rangeOfTarget = rangesAt + 4 + rangeCount * 4;
    Check(rangeCount <= lists.size() / 4, "the list of the targets is damaged");
    const std::size_t pointAt = 6 + (version == 3.0f ? 4 : 0); // the unused number of each point was the first one before
    const std::size_t pointCount = U16(moves, 4), setsAt = 6 + pointCount * kPoint + 2;
    std::vector<int> movedOf(shares.size(), -1); // the first `moved` of its vertices
    int movedCount = 0;
    for (std::size_t s = 0; s < setCount; ++s) {
      const std::size_t share = U16(lists, 8 + s * 2);
      Check(share < shares.size() && U16(moves, setsAt + s * kSet) == shares[share].count, "a target does not fit the vertices of the model");
      if (movedOf[share] >= 0)
        continue;
      movedOf[share] = movedCount;
      for (std::size_t v = 0; v < shares[share].count; ++v)
        vertices[firsts[shares[share].group] + shares[share].first + v].moved = movedCount++;
    }
    for (std::size_t t = 0; t < targetCount; ++t) {
      SkinTarget& target = targets.emplace_back();
      target.moves.resize(static_cast<std::size_t>(movedCount));
      const std::size_t range = rangesAt + 4 + std::size_t{U16(lists, rangeOfTarget + t * 2)} * 4;
      const std::size_t count = U16(lists, range), first = U16(lists, range + 2);
      Check(first <= setCount && count <= setCount - first, "a target has no sets");
      for (std::size_t s = first; s < first + count; ++s) {
        const std::size_t share = U16(lists, 8 + s * 2), points = U32(moves, setsAt + s * kSet + 4);
        for (std::size_t v = 0; v < shares[share].count; ++v)
          for (std::size_t i = 0; i < 3; ++i)
            target.moves[static_cast<std::size_t>(movedOf[share]) + v][i] = F32(moves, pointAt + (points + v) * kPoint + i * 4);
      }
    }
  }
  return WriteSkin(parts, vertices, pieces, targets);
}

} // namespace vexxed::other
