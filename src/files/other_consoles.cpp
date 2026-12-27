#include "other_consoles.hpp"

#include "other_consoles_parts.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>
#include <ranges>
#include <utility>

namespace vexxed {
namespace other {

Bytes Turn(View data, std::size_t width) {
  Bytes out(data.begin(), data.end());
  for (std::size_t at = 0; at + width <= out.size(); at += width)
    std::reverse(out.begin() + static_cast<std::ptrdiff_t>(at), out.begin() + static_cast<std::ptrdiff_t>(at + width));
  return out;
}

std::vector<Part> ReadParts(View file) {
  constexpr std::size_t kHead = 4, kPartSize = 24;
  constexpr std::uint32_t kGroup = 0xFFFFFFFFu;
  const std::size_t count = U32(file, 0);
  Check(count <= (file.size() - kHead) / kPartSize, "the file is cut off");
  std::vector<Part> parts(count);
  for (std::size_t i = 0; i < count; ++i) {
    const std::size_t at = kHead + i * kPartSize;
    Part& part = parts[i];
    for (std::size_t letter = 4; letter-- > 0;)
      if (file[at + letter] != 0)
        part.name += static_cast<char>(file[at + letter]);
    part.parent = static_cast<std::int32_t>(U32(file, at + 4));
    Check(part.parent >= -1 && part.parent < static_cast<int>(i), "the parts of the file are not in order");
    if (const std::uint32_t size = U32(file, at + 20); size != kGroup && size != 0)
      part.data = Cut(file, U32(file, at + 16), size);
  }
  return parts;
}

int Find(const std::vector<Part>& parts, int parent, std::string_view name) {
  for (std::size_t i = static_cast<std::size_t>(parent + 1); i < parts.size(); ++i)
    if (parts[i].parent == parent && parts[i].name == name)
      return static_cast<int>(i);
  return -1;
}

View Data(const std::vector<Part>& parts, int parent, std::string_view name) {
  const int found = Find(parts, parent, name);
  Check(found >= 0, "the file has a part less than it should");
  return parts[static_cast<std::size_t>(found)].data;
}

int PartWriter::Group(std::string_view name, int parent) {
  m_parts.push_back({std::string(name), parent, true, {}});
  return static_cast<int>(m_parts.size()) - 1;
}

int PartWriter::Add(std::string_view name, int parent, Bytes data) {
  m_parts.push_back({std::string(name), parent, false, std::move(data)});
  return static_cast<int>(m_parts.size()) - 1;
}

Bytes PartWriter::Finish() const {
  constexpr std::size_t kHead = 8, kPartSize = 24, kLine = 32; // the graphics chip wants its data at multiples of 32
  constexpr std::uint32_t kNone = 0xFFFFFFFFu;
  const auto align = [](std::size_t at) { return (at + kLine - 1) / kLine * kLine; };
  Bytes out;
  std::size_t at = align(kHead + m_parts.size() * kPartSize);
  Put(out, View(reinterpret_cast<const std::uint8_t*>("SWAP"), 4));
  Put32(out, static_cast<std::uint32_t>(m_parts.size()));
  for (const Written& part : m_parts) {
    for (std::size_t i = 0; i < 4; ++i)
      out.push_back(i < part.name.size() ? static_cast<std::uint8_t>(part.name[i]) : std::uint8_t{0});
    Put32(out, static_cast<std::uint32_t>(part.parent));
    Put32(out, kNone);
    Put32(out, kNone);
    Put32(out, part.isGroup ? 0 : static_cast<std::uint32_t>(at));
    Put32(out, part.isGroup ? kNone : static_cast<std::uint32_t>(part.data.size()));
    at = align(at + part.data.size());
  }
  for (const Written& part : m_parts) {
    if (part.isGroup)
      continue;
    out.resize(align(out.size()));
    Put(out, part.data);
  }
  return out;
}

void CopyMaterials(const std::vector<Part>& parts, PartWriter& out, int mesh) {
  const int group = Find(parts, 1, "MTRL");
  if (group < 0)
    return;
  const int to = out.Group("MTRL", mesh);
  for (const Part& part : parts) {
    if (part.parent != group)
      continue;
    if (part.name == "TXTR")
      out.Add(part.name, to, Bytes(part.data.begin(), part.data.end()));
    else if (part.name == "TXST" || part.name == "MTRL")
      out.Add(part.name, to, Turn(part.data));
    else if (part.name == "RNST")
      out.Add(part.name, to, Turn(Cut(part.data, 0, 4 + std::size_t{4} * std::min<std::size_t>(U32(part.data, 0), part.data.size()))));
  }
}

void CopyCollision(const std::vector<Part>& parts, PartWriter& out, int file) {
  const int group = Find(parts, 0, "COLL");
  if (group < 0)
    return;
  const int to = out.Group("COLL", file);
  if (const int names = Find(parts, group, "MTRL"); names >= 0) {
    const View data = parts[static_cast<std::size_t>(names)].data;
    out.Add("MTRL", to, Bytes(data.begin(), data.end()));
  }
  const int shape = Find(parts, group, "STAT");
  if (shape < 0)
    return;
  const int copy = out.Group("STAT", to);
  for (const Part& part : parts) {
    if (part.parent != shape)
      continue;
    const bool areNumbers = part.name == "Boun" || part.name == "Cent" || part.name == "SBou" || part.name == "Vect";
    Bytes data = areNumbers ? Turn(part.data) : Bytes(part.data.begin(), part.data.end());
    // The others begin with their size. What follows is packed, and the same everywhere.
    if (!areNumbers && part.name != "Ver." && data.size() >= 4)
      std::reverse(data.begin(), data.begin() + 4);
    out.Add(part.name, copy, std::move(data));
  }
}

void CopyTriangles(const std::vector<Part>& parts, PartWriter& out, int mesh, void (*putColor)(Bytes& out, View color)) {
  constexpr std::size_t kTriangle = 156, kColors = 40, kAfterColors = 52;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (parts[i].name != "AGEO")
      continue;
    const int number = static_cast<int>(i), piece = out.Group("AGEO", mesh);
    out.Add("SIZE", piece, Turn(Data(parts, number, "SIZE")));
    out.Add("MTRL", piece, Turn(Data(parts, number, "MTRL")));
    const View triangles = Data(parts, number, "TRIS");
    Bytes written;
    for (std::size_t at = 0; at + kTriangle <= triangles.size(); at += kTriangle) {
      Put(written, Turn(triangles.subspan(at, kColors)));
      for (std::size_t color = kColors; color < kAfterColors; color += 4)
        putColor(written, triangles.subspan(at + color, 4));
      Put(written, Turn(triangles.subspan(at + kAfterColors, kTriangle - kAfterColors)));
    }
    out.Add("TRIS", piece, std::move(written));
  }
}

void CopySkeleton(const std::vector<Part>& parts, PartWriter& out, int mesh) {
  constexpr std::size_t kBone = 52, kNumbers = 44;
  const int group = Find(parts, 1, "SKEL");
  Check(group >= 0, "the model has no skeleton");
  const int to = out.Group("SKEL", mesh);
  out.Add("HDR", to, Turn(Data(parts, group, "HDR")));
  const View bones = Data(parts, group, "BONE");
  Bytes data;
  for (std::size_t at = 0; at + kBone <= bones.size(); at += kBone) {
    Put(data, Turn(bones.subspan(at, kNumbers)));
    Put(data, Turn(bones.subspan(at + kNumbers, kBone - kNumbers), 2));
  }
  out.Add("BONE", to, std::move(data));
}

namespace {

// Drawing commands for the graphics chip of the GameCube
constexpr std::uint8_t kTriangles = 0x90, kStrip = 0x98;
constexpr std::size_t kMostCorners = 65535; // of one command. It can be divided by 3.

} // namespace

void ModelVertex::Set(std::size_t value, View data) {
  Check(data.size() == kSizes[value]);
  std::copy(data.begin(), data.end(), values[value].begin());
}

void ModelVertex::SetNormal(std::array<float, 3> normal) {
  for (std::size_t i = 0; i < normal.size(); ++i)
    values[kNormal][i] = static_cast<std::uint8_t>(static_cast<std::int8_t>(std::lround(std::clamp(normal[i], -1.0f, 1.0f) * 64)));
}

namespace {

// What the writer has to know about a material
struct MaterialUse {
  std::array<bool, 2> hasCoordinates{}; // which of the two sets its textures use
  bool isTransparent = false;
};
std::vector<MaterialUse> ReadUses(const std::vector<Part>& parts) {
  std::vector<std::size_t> sets;
  std::vector<std::array<bool, 2>> stages;
  std::vector<MaterialUse> uses;
  const int group = Find(parts, 1, "MTRL");
  for (const Part& part : parts) { // the parts of one kind come before those that name them
    if (group < 0 || part.parent != group)
      continue;
    if (part.name == "TXST") {
      sets.push_back(U32(part.data, 0) == 1 ? 1 : 0);
    } else if (part.name == "RNST") {
      auto& stage = stages.emplace_back();
      const std::size_t count = U32(part.data, 0);
      for (std::size_t i = 0; i < count; ++i) {
        const std::size_t layer = U32(part.data, 4 + i * 4);
        Check(layer < sets.size(), "the materials are damaged");
        stage[sets[layer]] = true;
      }
    } else if (part.name == "MTRL") {
      const std::size_t stage = U32(part.data, 16);
      Check(stage < stages.size(), "the materials are damaged");
      uses.push_back({stages[stage], U32(part.data, 8) == 2});
    }
  }
  return uses;
}

// The strips without the triangles of no size that connect them. What is long is cut.
std::vector<std::vector<std::uint32_t>> SplitStrips(const std::vector<std::vector<std::uint32_t>>& strips) {
  constexpr std::size_t kLongest = 64; // even, so that the next one turns the same way round
  std::vector<std::vector<std::uint32_t>> out;
  for (const auto& strip : strips) {
    const auto isFlat = [&](std::size_t i) { return strip[i] == strip[i + 1] || strip[i + 1] == strip[i + 2] || strip[i] == strip[i + 2]; };
    for (std::size_t i = 0; i + 2 < strip.size();) {
      if (isFlat(i)) {
        ++i;
        continue;
      }
      std::size_t end = i;
      while (end + 2 < strip.size() && end - i < kLongest && !isFlat(end))
        ++end;
      auto& part = out.emplace_back();
      if (i % 2 != 0)
        part.push_back(strip[i]); // every second triangle turns the other way round
      part.insert(part.end(), strip.begin() + static_cast<std::ptrdiff_t>(i), strip.begin() + static_cast<std::ptrdiff_t>(end + 2));
      i = end;
    }
  }
  return out;
}

// Joins triangles that lie next to each other into strips, which need fewer corners. What is left stays in `triangles`.
void JoinTriangles(ModelPiece& piece) {
  // The file can have the same vertex several times, so give each a number by what it holds.
  std::map<std::array<std::array<std::uint8_t, 12>, ModelVertex::kValues>, std::uint32_t> known;
  std::vector<std::uint32_t> corners;
  for (const std::uint32_t corner : piece.triangles)
    corners.push_back(known.emplace((*piece.vertices)[corner].values, corner).first->second);
  const std::size_t count = corners.size() / 3;
  std::multimap<std::pair<std::uint32_t, std::uint32_t>, std::size_t> sides; // from corner to corner: the triangle, and which corner is first
  for (std::size_t i = 0; i < count * 3; ++i)
    sides.emplace(std::pair(corners[i], corners[i / 3 * 3 + (i + 1) % 3]), i);
  std::vector<bool> isUsed(count);
  std::vector<std::size_t> taken, best;
  // The strip that begins with this corner of its triangle
  const auto follow = [&](std::size_t first) {
    const std::size_t start = first / 3 * 3;
    std::vector<std::uint32_t> strip = {corners[first], corners[start + (first + 1) % 3], corners[start + (first + 2) % 3]};
    taken = {first / 3};
    isUsed[first / 3] = true;
    for (bool isFound = true; isFound;) {
      isFound = false;
      const std::uint32_t before = strip[strip.size() - 2], last = strip.back();
      const auto side = strip.size() % 2 == 0 ? std::pair(before, last) : std::pair(last, before); // every second one turns the other way
      const auto [from, to] = sides.equal_range(side);
      for (auto i = from; i != to && !isFound; ++i) {
        const std::size_t triangle = i->second / 3;
        if (isUsed[triangle])
          continue;
        isUsed[triangle] = isFound = true;
        taken.push_back(triangle);
        strip.push_back(corners[triangle * 3 + (i->second + 2) % 3]);
      }
    }
    for (const std::size_t triangle : taken)
      isUsed[triangle] = false;
    return strip;
  };
  std::vector<std::uint32_t> single;
  for (std::size_t i = 0; i < count; ++i) {
    if (isUsed[i])
      continue;
    std::vector<std::uint32_t> longest;
    for (std::size_t corner = 0; corner < 3; ++corner) {
      auto strip = follow(i * 3 + corner);
      if (strip.size() > longest.size()) {
        longest = std::move(strip);
        best = taken;
      }
    }
    for (const std::size_t triangle : best)
      isUsed[triangle] = true;
    if (best.size() == 1)
      single.insert(single.end(), longest.begin(), longest.end());
    else
      piece.strips.push_back(std::move(longest));
  }
  piece.triangles = std::move(single);
}

// Cuts a large piece into smaller ones, each in a place of its own, as the GameCube has them. So what the camera cannot see
// does not have to be drawn.
std::vector<ModelPiece> SplitPiece(const ModelPiece& piece) {
  constexpr std::size_t kMost = 384; // corners
  struct Unit { // a strip or a triangle
    std::array<float, 3> middle{};
    std::vector<std::uint32_t> corners;
    bool isStrip = false;
  };
  std::vector<Unit> units;
  const auto add = [&](std::vector<std::uint32_t> corners, bool isStrip) {
    Unit unit{{}, std::move(corners), isStrip};
    for (const std::uint32_t corner : unit.corners) {
      Check(corner < piece.vertices->size(), "a piece of the model uses vertices that do not exist");
      const auto& place = (*piece.vertices)[corner].values[ModelVertex::kPlace];
      for (std::size_t axis = 0; axis < 3; ++axis) {
        const float value = std::bit_cast<float>(std::uint32_t{place[axis * 4]} << 24 | std::uint32_t{place[axis * 4 + 1]} << 16 |
                                                 std::uint32_t{place[axis * 4 + 2]} << 8 | place[axis * 4 + 3]);
        Check(std::isfinite(value));
        unit.middle[axis] += value / static_cast<float>(unit.corners.size());
      }
    }
    units.push_back(std::move(unit));
  };
  for (auto& strip : SplitStrips(piece.strips))
    add(std::move(strip), true);
  for (std::size_t i = 0; i + 3 <= piece.triangles.size(); i += 3)
    add({piece.triangles[i], piece.triangles[i + 1], piece.triangles[i + 2]}, false);

  std::vector<ModelPiece> out;
  std::vector<std::span<Unit>> open = {units};
  while (!open.empty()) {
    const std::span<Unit> part = open.back();
    open.pop_back();
    std::size_t corners = 0;
    std::array<float, 3> low, high;
    low.fill(std::numeric_limits<float>::max());
    high.fill(std::numeric_limits<float>::lowest());
    for (const Unit& unit : part) {
      corners += unit.corners.size();
      for (std::size_t axis = 0; axis < 3; ++axis) {
        low[axis] = std::min(low[axis], unit.middle[axis]);
        high[axis] = std::max(high[axis], unit.middle[axis]);
      }
    }
    if (corners > kMost && part.size() > 1) {
      std::size_t axis = 0;
      for (std::size_t other = 1; other < 3; ++other)
        if (high[other] - low[other] > high[axis] - low[axis])
          axis = other;
      const std::size_t half = part.size() / 2;
      std::nth_element(part.begin(), part.begin() + static_cast<std::ptrdiff_t>(half), part.end(),
                       [&](const Unit& a, const Unit& b) { return a.middle[axis] < b.middle[axis]; });
      open.push_back(part.subspan(half));
      open.push_back(part.first(half));
      continue;
    }
    ModelPiece& written = out.emplace_back(ModelPiece{piece.material, piece.vertices, {}, {}});
    for (Unit& unit : part) {
      if (unit.isStrip)
        written.strips.push_back(std::move(unit.corners));
      else
        written.triangles.insert(written.triangles.end(), unit.corners.begin(), unit.corners.end());
    }
    JoinTriangles(written);
  }
  return out;
}

} // namespace

void WritePieces(const std::vector<Part>& parts, PartWriter& out, int mesh, const std::vector<ModelPiece>& all) {
  const std::vector<MaterialUse> uses = ReadUses(parts);
  // The PlayStation 2 has many small pieces, because its chip has little memory. Put those that look the same together first. But
  // the order can be seen in what is transparent, so that stays as it is.
  std::vector<ModelPiece> joined;
  std::map<std::pair<std::uint32_t, const std::vector<ModelVertex>*>, std::size_t> places;
  const auto isTransparent = [&](const ModelPiece& piece) { return piece.material >= uses.size() || uses[piece.material].isTransparent; };
  for (const ModelPiece& piece : all) {
    if (!isTransparent(piece)) {
      const auto [place, isNew] = places.emplace(std::pair(piece.material, piece.vertices), joined.size());
      if (!isNew) {
        ModelPiece& first = joined[place->second];
        first.strips.insert(first.strips.end(), piece.strips.begin(), piece.strips.end());
        first.triangles.insert(first.triangles.end(), piece.triangles.begin(), piece.triangles.end());
        continue;
      }
    }
    joined.push_back(piece);
  }
  std::vector<ModelPiece> pieces;
  for (const ModelPiece& piece : joined) {
    if (isTransparent(piece))
      pieces.push_back(piece);
    else
      std::ranges::move(SplitPiece(piece), std::back_inserter(pieces));
  }
  constexpr std::uint8_t kFormat = 6;
  constexpr std::size_t kEnough = 2048; // values of one kind in a list
  static constexpr std::array<std::string_view, ModelVertex::kValues> kNames = {"POS", "NORM", "RGBA", "UV0", "UV1"};
  static constexpr std::array<std::size_t, ModelVertex::kValues> kOrder = {0, 3, 4, 2, 1}; // in the file
  using Value = std::array<std::uint8_t, 12>;
  struct List {
    std::array<std::map<Value, std::size_t>, ModelVertex::kValues> known;
    std::array<Bytes, ModelVertex::kValues> data;
    Bytes commands;
  };
  struct Drawn {
    std::uint32_t material, list;
    Bytes commands;
  };
  std::vector<Drawn> drawn;
  std::uint32_t listCount = 0;
  List list;
  const auto finish = [&](std::uint32_t material) {
    if (list.commands.empty())
      return;
    const int group = out.Group("VARY", mesh);
    Bytes id;
    Put32(id, ++listCount);
    out.Add("ID", group, std::move(id));
    for (const std::size_t value : kOrder) {
      Bytes written;
      if (value != ModelVertex::kNormal && value != ModelVertex::kColor)
        Put32(written, 0); // whole numbers instead of short ones
      Put32(written, static_cast<std::uint32_t>(list.known[value].size()));
      Put(written, list.data[value]);
      out.Add(kNames[value], group, std::move(written));
    }
    drawn.push_back({material, listCount, std::move(list.commands)});
    list = {};
  };
  const auto put = [&](const ModelPiece& piece, std::uint32_t number) {
    Check(number < piece.vertices->size(), "a piece of the model uses vertices that do not exist");
    ModelVertex vertex = (*piece.vertices)[number];
    for (std::size_t set = 0; set < 2; ++set)
      if (piece.material < uses.size() && !uses[piece.material].hasCoordinates[set])
        vertex.values[ModelVertex::kCoordinates + set] = {};
    for (std::size_t value = 0; value < ModelVertex::kValues; ++value) {
      const auto [found, isNew] = list.known[value].emplace(vertex.values[value], list.known[value].size());
      if (isNew)
        Put(list.data[value], View(vertex.values[value]).first(ModelVertex::kSizes[value]));
      Put16(list.commands, found->second);
    }
  };
  const auto isFull = [&] { return std::any_of(list.known.begin(), list.known.end(), [](const auto& known) { return known.size() >= kEnough; }); };

  for (const ModelPiece& piece : pieces) {
    for (const auto& strip : piece.strips) {
      Check(strip.size() <= kMostCorners / 2, "the file has too many parts");
      list.commands.push_back(kStrip | kFormat);
      Put16(list.commands, strip.size());
      for (const std::uint32_t number : strip)
        put(piece, number);
      if (isFull())
        finish(piece.material);
    }
    for (std::size_t first = 0; first < piece.triangles.size();) {
      const std::size_t head = list.commands.size();
      list.commands.push_back(kTriangles | kFormat);
      Put16(list.commands, 0);
      std::size_t count = 0;
      for (; first + count + 3 <= piece.triangles.size() && count < kMostCorners && !isFull(); count += 3)
        for (std::size_t corner = 0; corner < 3; ++corner)
          put(piece, piece.triangles[first + count + corner]);
      if (count == 0)
        break;
      list.commands[head + 1] = static_cast<std::uint8_t>(count >> 8);
      list.commands[head + 2] = static_cast<std::uint8_t>(count);
      first += count;
      if (isFull())
        finish(piece.material);
    }
    finish(piece.material);
  }
  for (Drawn& piece : drawn) {
    const int group = out.Group("GEOM", mesh);
    Bytes material;
    Put32(material, piece.material);
    Put32(material, piece.list);
    out.Add("MTRL", group, std::move(material));
    out.Add("STRP", group, std::move(piece.commands));
  }
}

Bytes WriteSkin(const std::vector<Part>& parts, const std::vector<SkinVertex>& all, const std::vector<SkinPiece>& pieces,
                const std::vector<SkinTarget>& targets) {
  constexpr std::uint32_t kBonesInBytes = 64;
  // The other consoles repeat many vertices. Each is moved in every frame, so keep only one of them.
  std::vector<SkinVertex> vertices;
  std::vector<std::uint32_t> same(all.size()); // the number of each in `vertices`
  std::map<std::array<std::uint32_t, 15>, std::uint32_t> known;
  for (std::size_t i = 0; i < all.size(); ++i) {
    const SkinVertex& vertex = all[i];
    std::array<std::uint32_t, 15> key;
    auto at = key.begin();
    for (const std::span<const float> values : {std::span<const float>(vertex.position), std::span<const float>(vertex.normal),
                                                std::span<const float>(vertex.coordinates), std::span<const float>(vertex.weights)})
      for (const float value : values)
        *at++ = std::bit_cast<std::uint32_t>(value);
    at = std::copy(vertex.bones.begin(), vertex.bones.end(), at);
    *at = static_cast<std::uint32_t>(vertex.moved);
    const auto [found, isNew] = known.emplace(key, static_cast<std::uint32_t>(vertices.size()));
    if (isNew)
      vertices.push_back(vertex);
    same[i] = found->second;
  }

  // The GameCube wants the vertices in groups that follow the same bones, first those with one bone. Those that expressions move
  // are in groups of their own.
  struct Key {
    std::size_t count;
    std::array<std::uint16_t, 3> bones;
    bool isMoved;
    auto operator<=>(const Key&) const = default;
  };
  std::map<Key, std::vector<std::uint32_t>> groups;
  std::vector<SkinVertex> sorted = vertices;
  for (std::uint32_t i = 0; i < sorted.size(); ++i) {
    SkinVertex& vertex = sorted[i];
    // The strongest bone first: it turns the normal
    std::array<std::pair<float, std::uint16_t>, 3> bones;
    for (std::size_t b = 0; b < 3; ++b)
      bones[b] = {vertex.weights[b], vertex.bones[b]};
    std::stable_sort(bones.begin(), bones.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::size_t count = 1;
    while (count < 3 && bones[count].first > 0)
      ++count;
    Key key{count, {}, vertex.moved >= 0 && !targets.empty()};
    for (std::size_t b = 0; b < 3; ++b) {
      vertex.weights[b] = bones[b].first;
      vertex.bones[b] = key.bones[b] = b < count ? bones[b].second : std::uint16_t{0};
    }
    groups[key].push_back(i);
  }
  std::vector<std::uint32_t> place(vertices.size()); // of each vertex in the new order
  std::vector<std::pair<std::size_t, const std::vector<std::uint32_t>*>> moved; // number of the group, and its vertices
  Bytes skin;
  Put16(skin, 0);
  Put16(skin, vertices.size());
  std::uint32_t next = 0;
  std::size_t groupNumber = 0;
  for (std::size_t count = 1; count <= 3; ++count) {
    Bytes heads, points;
    std::size_t groupCount = 0, first = 0;
    for (const auto& [key, members] : groups) {
      if (key.count != count)
        continue;
      if (key.isMoved)
        moved.emplace_back(groupNumber, &members);
      ++groupNumber;
      ++groupCount;
      for (std::size_t b = 0; b < count; ++b)
        Put16(heads, key.bones[b] * kBonesInBytes);
      for (std::size_t b = 0; b < count; ++b)
        Put16(heads, b == 0 ? members.size() : 0);
      Put32(heads, static_cast<std::uint32_t>(first));
      first += members.size();
      for (const std::uint32_t i : members) {
        place[i] = next++;
        for (const float value : sorted[i].position)
          PutFloat(points, value);
        for (const float value : sorted[i].normal)
          PutFloat(points, value);
        if (count > 1) {
          PutFloat(points, sorted[i].weights[0]);
          PutFloat(points, sorted[i].weights[1]);
        }
      }
    }
    Put16(skin, groupCount);
    if (groupCount == 0)
      continue;
    Put(skin, heads);
    Put16(skin, first);
    Put(skin, points);
  }

  PartWriter out;
  const int file = out.Group("FILE", -1), mesh = out.Group("MESH", file);
  out.Add("TYPE", mesh, Turn(Data(parts, 1, "TYPE")));
  CopySkeleton(parts, out, mesh);
  CopyMaterials(parts, out, mesh);
  Bytes coordinates(4 + 8 * vertices.size());
  {
    std::vector<std::array<float, 2>> ordered(vertices.size());
    for (std::size_t i = 0; i < vertices.size(); ++i)
      ordered[place[i]] = vertices[i].coordinates;
    coordinates.clear();
    Put32(coordinates, static_cast<std::uint32_t>(ordered.size()));
    for (const auto& pair : ordered)
      for (const float value : pair)
        PutFloat(coordinates, value);
  }
  out.Add("VRTS", mesh, std::move(coordinates));
  out.Add("OPS", mesh, std::move(skin));
  Bytes commands, list;
  Put16(list, pieces.size());
  for (const SkinPiece& piece : pieces) {
    const std::size_t start = commands.size();
    const auto put = [&](std::uint8_t kind, std::span<const std::uint32_t> numbers) {
      commands.push_back(kind);
      Put16(commands, numbers.size());
      for (const std::uint32_t vertex : numbers) {
        Check(vertex < same.size(), "a piece of the model uses vertices that do not exist");
        for (int use = 0; use < 3; ++use) // the place, the normal and the coordinates
          Put16(commands, place[same[vertex]]);
      }
    };
    for (const auto& strip : piece.strips)
      put(kStrip, strip);
    for (std::span<const std::uint32_t> rest = piece.triangles; !rest.empty();) {
      const std::size_t count = std::min(rest.size(), kMostCorners);
      put(kTriangles, rest.first(count));
      rest = rest.subspan(count);
    }
    commands.resize((commands.size() + 31) / 32 * 32);
    Put32(list, piece.material);
    Put32(list, static_cast<std::uint32_t>(commands.size() - start));
    Put32(list, static_cast<std::uint32_t>(start));
  }
  Bytes sized;
  Put32(sized, static_cast<std::uint32_t>(commands.size()));
  Put(sized, commands);
  out.Add("DLST", mesh, std::move(sized));
  out.Add("CNKS", mesh, std::move(list));

  if (!targets.empty() && !moved.empty()) {
    const int morph = out.Group("MORP", mesh);
    const std::size_t setCount = targets.size() * moved.size();
    Bytes sets;
    Put32(sets, static_cast<std::uint32_t>(targets.size()));
    Put32(sets, static_cast<std::uint32_t>(setCount));
    for (std::size_t target = 0; target < targets.size(); ++target)
      for (const auto& [number, members] : moved)
        Put16(sets, number);
    Put32(sets, static_cast<std::uint32_t>(targets.size()));
    for (std::size_t target = 0; target < targets.size(); ++target) {
      Put16(sets, moved.size());
      Put16(sets, target * moved.size());
    }
    for (std::size_t target = 0; target < targets.size(); ++target)
      Put16(sets, target);
    out.Add("TGTS", morph, std::move(sets));

    Bytes points, heads, ends;
    std::uint32_t count = 0;
    for (std::size_t target = 0; target < targets.size(); ++target) {
      for (const auto& [number, members] : moved) {
        Put16(heads, members->size());
        Put16(heads, 0);
        Put32(heads, count);
        for (const std::uint32_t i : *members) {
          const auto at = static_cast<std::size_t>(vertices[i].moved);
          Check(at < targets[target].moves.size(), "a target does not fit the vertices of the model");
          for (const float value : targets[target].moves[at])
            PutFloat(points, value);
          Put32(points, 0);
          ++count;
        }
      }
      Put16(ends, moved.size());
      Put16(ends, 0);
      Put32(ends, static_cast<std::uint32_t>(target * moved.size()));
    }
    Bytes data;
    PutFloat(data, 1.3f);
    Put16(data, count);
    Put(data, points);
    Put16(data, setCount);
    Put(data, heads);
    Put(data, ends);
    out.Add("TDAT", morph, std::move(data));
  }
  CopyCollision(parts, out, file);
  return out.Finish();
}

Bytes ToBlocks(std::size_t width, std::size_t height, const Bytes& rgba) {
  Bytes out;
  out.reserve((width + 3) / 4 * ((height + 3) / 4) * 64);
  for (std::size_t y = 0; y < height; y += 4) {
    for (std::size_t x = 0; x < width; x += 4) {
      const auto point = [&](std::size_t i) { return &rgba[(std::min(y + i / 4, height - 1) * width + std::min(x + i % 4, width - 1)) * 4]; };
      for (std::size_t i = 0; i < 16; ++i)
        out.insert(out.end(), {point(i)[3], point(i)[0]});
      for (std::size_t i = 0; i < 16; ++i)
        out.insert(out.end(), {point(i)[1], point(i)[2]});
    }
  }
  return out;
}

Bytes WritePicture(PictureFormat format, const std::vector<PictureLevel>& levels, bool hasLevels) {
  Check(!levels.empty() && levels.size() <= 11, "the texture has an impossible number of levels");
  Bytes body;
  if (hasLevels) {
    std::size_t at = (levels.size() * 8 + 31) / 32 * 32;
    for (const PictureLevel& level : levels) {
      Put32(body, static_cast<std::uint32_t>(at));
      Put16(body, level.width);
      Put16(body, level.height);
      at += level.data.size();
    }
    body.resize((body.size() + 31) / 32 * 32);
  }
  for (const PictureLevel& level : levels)
    Put(body, level.data);
  Bytes out(8);
  Put32(out, static_cast<std::uint32_t>(body.size()));
  Put32(out, 0); // no palette
  for (int twice = 0; twice < 2; ++twice) {
    Put16(out, levels[0].width);
    Put16(out, levels[0].height);
  }
  out.resize(32);
  out[0x1D] = static_cast<std::uint8_t>(format);
  out[0x1E] = 1;
  out[0x1F] = hasLevels ? static_cast<std::uint8_t>(levels.size()) : std::uint8_t{0};
  Put(out, body);
  return out;
}

namespace {

// Some links are only for some consoles, with a bit for each: 2 Xbox, 4 GameCube, 8 PlayStation 2; 0 is for all. Gives the console
// of this disc the bit of the GameCube, so that its own links work. In events all bits are one place further, and 1 means: never.
std::uint32_t TurnConsoles(std::uint32_t bits, Console console, bool isEvent) {
  constexpr std::uint32_t kXbox = 2, kGameCube = 4, kPlayStation2 = 8;
  const int shift = isEvent ? 1 : 0;
  const std::uint32_t never = isEvent ? bits & 1 : 0;
  if (bits == 0)
    return 0;
  const std::uint32_t own = (console == Console::Xbox ? kXbox : kPlayStation2) << shift;
  // Another bit stands for: not here
  return never | (((bits & own) != 0 ? kGameCube : kXbox) << shift);
}

// Whether the part `inner` of `outer` says for which consoles it is
bool HasConsoles(std::string_view outer, std::string_view inner) {
  const auto is = [](std::string_view name, std::string_view wanted) {
    return std::equal(name.begin(), name.end(), wanted.begin(), wanted.end(), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a - 'A' + 'a' : a) == b; });
  };
  return (is(outer, "cause") && is(inner, "cp")) || (is(outer, "event") && is(inner, "ef"));
}

// How somebody moves in a scene: see ReadMoments in performance.cpp. Only the numbers with 4 bytes are different.
Bytes TurnMoments(View stream) {
  constexpr std::uint8_t kHasMore = 1, kKind = 0xC0, kChanges = 0, kValues = 0x40, kMode = 0x40;
  Bytes out;
  std::size_t at = 0;
  while (at < stream.size()) {
    const std::uint8_t first = stream[at], second = (first & kHasMore) != 0 ? Cut(stream, at + 1, 1)[0] : std::uint8_t{0};
    const std::size_t head = (first & kHasMore) != 0 ? 2 : 1;
    if ((first & kKind) != kChanges && (first & kKind) != kValues)
      break;
    Put(out, Cut(stream, at, head));
    at += head;
    const std::size_t width = (first & kKind) == kValues ? 4 : 1;
    for (int i = 0; i < 6; ++i) {
      if (i < 5 ? (first & (32 >> i)) == 0 : (second & 128) == 0)
        continue;
      Put(out, Turn(Cut(stream, at, width), width));
      at += width;
    }
    if ((second & kMode) != 0)
      Put(out, Cut(stream, at++, 1));
  }
  Put(out, stream.subspan(at));
  return out;
}

// The parts of a compiled text: see compiled_text.hpp. `outer`: the name of the part that they are in
void TurnText(View data, Bytes& out, Console console, std::string_view outer = {}, int level = 0) {
  Check(level < 32, "the compiled text file is damaged");
  for (std::size_t at = 0; at < data.size();) {
    const std::uint8_t head = Cut(data, at, 2)[0];
    Put(out, data.subspan(at, 2));
    at += 2;
    const std::size_t sizeBytes = std::array<std::size_t, 4>{0, 1, 2, 4}[head >> 6];
    std::size_t size = 0;
    for (std::size_t i = 0; i < sizeBytes; ++i)
      size |= std::size_t{Cut(data, at + i, 1)[0]} << 8 * i;
    Put(out, Turn(Cut(data, at, sizeBytes), std::max<std::size_t>(sizeBytes, 1)));
    at += sizeBytes;
    if (head & 0x20) {
      Put(out, Turn(Cut(data, at, 2), 2));
      at += 2;
    }
    const std::size_t name = std::size_t{Cut(data, at, 1)[0]} + 2;
    Put(out, Cut(data, at, name));
    const std::string_view word(reinterpret_cast<const char*>(data.data() + at + 1), name - 2);
    at += name;
    const View contents = Cut(data, at, size);
    at += size;
    const int type = head & 0x1F;
    if (type >= 4 && type <= 9 && (size == 1 || size == 2 || size == 4) && HasConsoles(outer, word)) {
      std::uint32_t bits = 0;
      for (std::size_t i = 0; i < size; ++i)
        bits |= std::uint32_t{contents[i]} << 8 * i;
      bits = TurnConsoles(bits, console, word.front() == 'e' || word.front() == 'E');
      for (std::size_t i = size; i-- > 0;)
        out.push_back(static_cast<std::uint8_t>(bits >> 8 * i));
      continue;
    }
    switch (type) {
    case 3:
      Put(out, outer == "PERFORMANCE" && word == "STREAM" ? TurnMoments(contents) : Bytes(contents.begin(), contents.end()));
      break;
    case 1:
      TurnText(contents, out, console, word, level + 1);
      break;
    case 2: {
      const std::size_t text = std::size_t{Cut(contents, 0, 1)[0]} + 2;
      Put(out, Cut(contents, 0, text));
      TurnText(contents.subspan(text), out, console, word, level + 1);
      break;
    }
    case 6:
    case 9:
      Put(out, Turn(contents, 2));
      break;
    case 7:
    case 10:
      Put(out, Turn(contents, 4));
      break;
    default:
      Put(out, contents);
    }
  }
}

void Copy(Bytes& out, View data, std::size_t& at, std::size_t size, std::size_t width) {
  Put(out, Turn(Cut(data, at, size), width));
  at += size;
}

// Animations, facial expressions, fonts and moving textures: only the order of the bytes is different
Bytes TurnParts(const std::vector<Part>& parts) {
  PartWriter out;
  const std::string& root = parts[0].name;
  for (const Part& part : parts) {
    const View data = part.data;
    if (data.empty()) {
      out.Group(part.name, part.parent);
      continue;
    }
    Bytes copy;
    std::size_t at = 0;
    if (root == "ANIM" && part.name == "STRM") {
      Copy(copy, data, at, 4, 2);
      Copy(copy, data, at, 12, 4);
      Put(copy, data.subspan(at));
    } else if (root == "STRM" && part.name == "HDR") {
      Copy(copy, data, at, 8, 4);
      Copy(copy, data, at, 4, 2);
      Put(copy, Turn(data.subspan(at)));
    } else if (root == "STRM" && part.name == "CMPR") {
      Copy(copy, data, at, 4, 2);
      const std::size_t size = U32(data, 8);
      Copy(copy, data, at, 8, 4);
      Copy(copy, data, at, size, 1);
      Put(copy, Turn(data.subspan(at)));
    } else if (part.name == "ATXT") {
      const std::size_t count = U32(data, 8);
      Copy(copy, data, at, 12, 4);
      for (std::size_t i = 0; i <= count; ++i) {
        const std::size_t size = U32(data, at);
        Copy(copy, data, at, 4, 4);
        Copy(copy, data, at, size, 1);
      }
      Put(copy, data.subspan(at));
    } else if (part.name == "DATE" || part.name == "DOF" || part.name == "Txtr" || part.name == "TXTR" || part.name == "Ver.") {
      copy.assign(data.begin(), data.end());
    } else {
      copy = Turn(data);
    }
    out.Add(part.name, part.parent, std::move(copy));
  }
  return out.Finish();
}

Bytes Translate(Console console, std::string_view name, View file) {
  const bool isXbox = console == Console::Xbox;
  if (name.ends_with(".tgax") || name.ends_with(".bmp") || name.ends_with(".bmpx"))
    return isXbox ? XboxTexture(file) : Ps2Texture(file);
  if (name.ends_with(".mdf"))
    return Turn(file);
  if (name.ends_with(".atr") || name.ends_with(".ati")) {
    Check(file.size() >= 4 && file[0] == 1, "this is not a compiled text file");
    Bytes out(file.begin(), file.begin() + 4);
    TurnText(file.subspan(4), out, console);
    return out;
  }
  if (name.ends_with(".pg")) { // the same, without the four bytes at the front
    Bytes out;
    TurnText(file, out, console);
    return out;
  }
  const auto parts = ReadParts(file);
  Check(!parts.empty());
  if (parts.size() < 2 || parts[0].name != "FILE" || parts[1].name != "MESH")
    return TurnParts(parts);
  const std::uint32_t type = U32(Data(parts, 1, "TYPE"), 0);
  Check(type == 1 || type == 2, "this is not a model");
  if (type == 1)
    return isXbox ? XboxModel(parts) : Ps2Model(parts);
  return isXbox ? XboxSkin(parts) : Ps2Skin(parts);
}

} // namespace
} // namespace other

std::string_view GuessEnding(const std::vector<std::uint8_t>& file) {
  if (file.size() >= 4 && file[0] == 1 && file[1] == 'a' && file[2] == 't' && (file[3] == 'r' || file[3] == 'i'))
    return file[3] == 'r' ? ".atr" : ".ati";
  try {
    const auto parts = other::ReadParts(file);
    if (parts.size() > 1 && parts[0].parent == -1 && parts[0].name.size() >= 3)
      return ".mtf"; // or another file with parts, which are told apart by their contents
  } catch (const other::BadFile&) {
  }
  return "";
}

std::optional<std::vector<std::uint8_t>> ToGameCube(Console console, std::string_view name, std::vector<std::uint8_t> file, std::string& error) {
  static constexpr std::array<std::string_view, 13> kEndings = {".tgax", ".bmp", ".bmpx", ".mdf", ".atr", ".ati", ".pg", ".mtf", ".atf", ".anm", ".msf", ".fnt", ".atlx"};
  if (console == Console::GameCube || std::none_of(kEndings.begin(), kEndings.end(), [&](std::string_view ending) { return name.ends_with(ending); }))
    return file; // a text, which is the same everywhere
  try {
    return other::Translate(console, name, file);
  } catch (const other::BadFile& bad) {
    error = bad.message;
    return std::nullopt;
  }
}

} // namespace vexxed
