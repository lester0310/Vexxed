// Tests of the files of the PlayStation 2 and Xbox, with small files made here, so that no game file is needed.
#include "files/compiled_text.hpp"
#include "files/disc_folders.hpp"
#include "files/model.hpp"
#include "files/other_consoles.hpp"
#include "files/other_consoles_parts.hpp"
#include "files/sound.hpp"
#include "files/texture.hpp"
#include "files/tree_archive.hpp"
#include "part_builder.hpp"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
#include <set>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void Little(Bytes& out, std::uint32_t value, std::size_t size = 4) {
  for (std::size_t i = 0; i < size; ++i)
    out.push_back(static_cast<std::uint8_t>(value >> 8 * i));
}
static void Little(Bytes& out, float value) { Little(out, std::bit_cast<std::uint32_t>(value)); }
static void SetLittle(Bytes& out, std::size_t at, std::uint32_t value, std::size_t size = 4) {
  for (std::size_t i = 0; i < size; ++i)
    out[at + i] = static_cast<std::uint8_t>(value >> 8 * i);
}
static void SetText(Bytes& out, std::size_t at, const std::string& text) { std::copy(text.begin(), text.end(), out.begin() + static_cast<std::ptrdiff_t>(at)); }
template <typename... Values>
static Bytes LittleData(Values... values) {
  Bytes out;
  (Little(out, values), ...);
  return out;
}

// A part file of the other consoles: no SWAP, little-endian, and names backwards
static Bytes LittleParts(const Builder& builder) {
  Bytes out, contents;
  Little(out, static_cast<std::uint32_t>(builder.items.size()));
  for (const Builder::Item& item : builder.items) {
    for (std::size_t i = 4; i-- > 0;)
      out.push_back(i < item.name.size() ? static_cast<std::uint8_t>(item.name[i]) : std::uint8_t{0});
    Little(out, item.parent);
    Little(out, 0xFFFFFFFFu);
    Little(out, 0xFFFFFFFFu);
    Little(out, static_cast<std::uint32_t>(4 + builder.items.size() * 24 + contents.size()));
    Little(out, item.data.empty() ? 0xFFFFFFFFu : static_cast<std::uint32_t>(item.data.size()));
    contents.insert(contents.end(), item.data.begin(), item.data.end());
  }
  out.insert(out.end(), contents.begin(), contents.end());
  return out;
}

static DiscFolders::Reader ReaderOf(const Bytes& image) {
  return [&image](std::uint64_t offset, void* out, std::size_t size) {
    if (offset > image.size() || size > image.size() - offset)
      return false;
    std::memcpy(out, image.data() + offset, size);
    return true;
  };
}

static void AddIsoEntry(Bytes& image, std::size_t& at, const std::string& name, std::uint32_t sector, std::uint32_t size, bool isFolder) {
  const std::size_t length = (33 + name.size() + 1) / 2 * 2;
  image[at] = static_cast<std::uint8_t>(length);
  SetLittle(image, at + 2, sector);
  SetLittle(image, at + 10, size);
  image[at + 25] = isFolder ? 2 : 0;
  image[at + 32] = static_cast<std::uint8_t>(name.size());
  SetText(image, at + 33, name);
  at += length;
}

static void TestDiscs() {
  constexpr std::size_t kSector = 2048;
  {
    Bytes image(22 * kSector);
    image[16 * kSector] = 1;
    SetText(image, 16 * kSector + 1, "CD001");
    std::size_t at = 16 * kSector + 156;
    AddIsoEntry(image, at, std::string(1, '\0'), 18, kSector, true);
    at = 18 * kSector;
    AddIsoEntry(image, at, std::string(1, '\0'), 18, kSector, true);
    AddIsoEntry(image, at, std::string(1, '\1'), 18, kSector, true);
    AddIsoEntry(image, at, "GAME.TXT;1", 20, 5, false);
    AddIsoEntry(image, at, "DATA", 19, kSector, true);
    at = 19 * kSector;
    AddIsoEntry(image, at, std::string(1, '\0'), 19, kSector, true);
    AddIsoEntry(image, at, std::string(1, '\1'), 18, kSector, true);
    AddIsoEntry(image, at, "A.TRE;1", 21, 7, false);
    const auto disc = DiscFolders::Read(ReaderOf(image));
    CHECK(disc && disc->console == Console::PlayStation2 && disc->files.size() == 2);
    const auto* file = disc ? disc->Find("data/a.tre") : nullptr;
    CHECK(file && file->offset == 21 * kSector && file->size == 7);
    CHECK(disc && disc->Find("game.txt") && !disc->Find("missing"));
    // A folder that contains itself must not go on for ever.
    SetLittle(image, 19 * kSector + 2, 18);
    DiscFolders::Read(ReaderOf(image));
  }
  {
    Bytes image(36 * kSector);
    SetText(image, 32 * kSector, "MICROSOFT*XBOX*MEDIA");
    SetLittle(image, 32 * kSector + 20, 33);
    SetLittle(image, 32 * kSector + 24, kSector);
    SetText(image, 32 * kSector + 0x7EC, "MICROSOFT*XBOX*MEDIA");
    const auto add = [&](std::size_t at, std::uint32_t left, std::uint32_t right, std::uint32_t sector, std::uint32_t size, std::uint8_t flags, const std::string& name) {
      SetLittle(image, at, left / 4, 2);
      SetLittle(image, at + 2, right / 4, 2);
      SetLittle(image, at + 4, sector);
      SetLittle(image, at + 8, size);
      image[at + 12] = flags;
      image[at + 13] = static_cast<std::uint8_t>(name.size());
      SetText(image, at + 14, name);
    };
    add(33 * kSector, 40, 80, 35, 9, 0, "default.xbe");
    add(33 * kSector + 40, 0, 0, 34, kSector, 16, "data");
    add(33 * kSector + 80, 0, 0, 35, 3, 0, "supertree0.tre");
    add(34 * kSector, 0, 0, 35, 4, 0, "sound0.tre");
    const auto disc = DiscFolders::Read(ReaderOf(image));
    CHECK(disc && disc->console == Console::Xbox && disc->files.size() == 3);
    const auto* file = disc ? disc->Find("DATA/Sound0.tre") : nullptr;
    CHECK(file && file->offset == 35 * kSector && file->size == 4);
    SetLittle(image, 34 * kSector, 0, 2);
    SetLittle(image, 33 * kSector + 40, 40 / 4, 2); // its own neighbour
    DiscFolders::Read(ReaderOf(image));
  }
  CHECK(!DiscFolders::Read(ReaderOf(Bytes(100))));
}

static void TestArchives() {
  const auto pack = [](const std::string& name, const std::string& text) {
    return [bytes = [&] {
      Bytes out = LittleData(1u, 20u, static_cast<std::uint32_t>(text.size()), Crc32(name.data(), name.size()), Crc32(text.data(), text.size()));
      out.insert(out.end(), text.begin(), text.end());
      return out;
    }()](std::uint32_t offset, void* out, std::uint32_t size) {
      if (offset > bytes.size() || size > bytes.size() - offset)
        return false;
      std::memcpy(out, bytes.data() + offset, size);
      return true;
    };
  };
  std::string error;
  const auto read = [](const TreeArchive& archive, const char* name) {
    const auto* entry = archive.Find(name);
    const auto data = entry ? archive.Read(*entry) : std::nullopt;
    return data ? std::string(data->begin(), data->end()) : "nothing";
  };
  const auto ps2 = TreeArchive::Open(pack("data\\a.txt", "one"), 23, error, Console::PlayStation2);
  CHECK(ps2 && read(*ps2, "Data/A.txt") == "one");
  std::vector<TreeArchive> archives;
  for (const char* const name : {"a", "b", "a"}) {
    auto archive = TreeArchive::Open(pack(std::string("d:\\data\\") + name, archives.size() == 2 ? "new" : "old"), 23, error, Console::Xbox);
    CHECK(archive.has_value());
    if (archive)
      archives.push_back(std::move(*archive));
  }
  auto all = TreeArchive::Join(std::move(archives), error);
  CHECK(all && read(*all, "data\\a") == "old" && read(*all, "data\\b") == "old" && all->MadeFor() == Console::Xbox);
  if (all) {
    const auto beside = [](std::uint32_t offset, void* out, std::uint32_t size) {
      if (offset > 4 || size > 4 - offset)
        return false;
      std::memcpy(out, &"side"[offset], size);
      return true;
    };
    CHECK(all->Add("data\\c", beside, 4) && read(*all, "data\\c") == "side" && read(*all, "data\\b") == "old");
    CHECK(!all->Add("data\\c", beside, 4));
  }
  CHECK(!TreeArchive::Join({}, error));
}

static void TestTexts() {
  std::string error;
  const Bytes text = Text("*PR = \"a\"");
  CHECK(ToGameCube(Console::Xbox, "a.pcl", text, error) == text);
  CHECK(ToGameCube(Console::GameCube, "a.tgax", text, error) == text);
  // A part with a number of 32 bits: head (type 7, size in one byte), size, length of the name, the name, 0, the number
  const auto file = [](bool isLittle) {
    Bytes out = {1, 'a', 't', 'r', 0x47, 0, 4, 3, 'k', 'e', 'y', 0};
    isLittle ? Little(out, 1.5f) : Put(out, 1.5f);
    return out;
  };
  CHECK(ToGameCube(Console::PlayStation2, "a.atr", file(true), error) == file(false));
  CHECK(!ToGameCube(Console::PlayStation2, "a.atr", {1, 'a', 't', 'r', 0x47, 0, 200, 3}, error) && !error.empty());
  // A list of texts (type 12): each has its length of 16 bits in front
  const auto texts = [](bool isLittle) {
    const std::uint8_t first = isLittle ? 2 : 0, second = isLittle ? 0 : 2;
    return Bytes{1, 'a', 't', 'r', 0x4C, 0, 8, 3, 'k', 'e', 'y', 0, first, second, 'h', 'i', 0, 0, 0, 0};
  };
  const auto turned = ToGameCube(Console::Xbox, "a.atr", texts(true), error);
  CHECK(turned && *turned == texts(false));
  const auto parsed = turned ? ParseCompiledText(*turned, error) : std::nullopt;
  CHECK(parsed && parsed->size() == 1 && (*parsed)[0].texts == std::vector<std::string>({"hi", ""}));
  // How somebody moves in a scene: a stream with a number of 32 bits, then a change of one byte. The file has no head.
  const auto performance = [](bool isLittle) {
    Bytes stream = {0x40 | 32};
    isLittle ? Little(stream, 1.5f) : Put(stream, 1.5f);
    stream.insert(stream.end(), {32, 7});
    Bytes part = {0x43, 0, static_cast<std::uint8_t>(stream.size()), 6, 'S', 'T', 'R', 'E', 'A', 'M', 0};
    part.insert(part.end(), stream.begin(), stream.end());
    Bytes out = {0x41, 0, static_cast<std::uint8_t>(part.size()), 11, 'P', 'E', 'R', 'F', 'O', 'R', 'M', 'A', 'N', 'C', 'E', 0};
    out.insert(out.end(), part.begin(), part.end());
    return out;
  };
  CHECK(ToGameCube(Console::PlayStation2, "a.pg", performance(true), error) == performance(false));
  CHECK(ToGameCube(Console::Xbox, "a.pg", performance(true), error) == performance(false));
  // A cause that is only for one console: a group with a text, and in it the number cp
  const auto cause = [](std::uint8_t consoles) {
    return Bytes{1, 'a', 't', 'r', 0x42, 0, 9, 5, 'c', 'a', 'u', 's', 'e', 0, 1, 'x', 0, 0x44, 1, 1, 2, 'c', 'p', 0, consoles};
  };
  const auto marked = [&](Console console, std::uint8_t consoles) {
    Bytes input = cause(consoles);
    input[6] = static_cast<std::uint8_t>(input.size() - 14);
    const auto output = ToGameCube(console, "a.atr", input, error);
    return output ? output->back() : 0xFF;
  };
  CHECK(marked(Console::Xbox, 0) == 0 && marked(Console::Xbox, 2) == 4 && marked(Console::Xbox, 10) == 4);
  CHECK((marked(Console::Xbox, 12) & 4) == 0 && (marked(Console::Xbox, 4) & 4) == 0);
  CHECK(marked(Console::PlayStation2, 8) == 4 && marked(Console::PlayStation2, 12) == 4 && (marked(Console::PlayStation2, 6) & 4) == 0);
  CHECK(marked(Console::GameCube, 2) == 2);
  CHECK(GuessEnding(file(true)) == ".atr" && GuessEnding(text).empty());
}

static Bytes TextureHead(std::uint32_t size, std::uint32_t palette, std::uint32_t width, std::uint32_t height, std::uint8_t format) {
  Bytes out(32);
  SetLittle(out, 8, size);
  SetLittle(out, 12, palette);
  SetLittle(out, 16, width, 2);
  SetLittle(out, 18, height, 2);
  out[0x1D] = format;
  return out;
}

static void TestTextures() {
  std::string error;
  {
    Bytes file = TextureHead(8, 0, 4, 4, 48);
    file.insert(file.end(), {0x34, 0x12, 0x78, 0x56, 0b00011011, 0, 0xFF, 0b11100100});
    const auto data = ToGameCube(Console::Xbox, "a.tgax", file, error);
    const auto texture = data ? Texture::Parse(*data, error) : std::nullopt;
    CHECK(texture && texture->width == 4 && texture->pixels.size() == 32);
    if (texture)
      CHECK(std::equal(texture->pixels.begin(), texture->pixels.begin() + 8, Bytes{0x12, 0x34, 0x56, 0x78, 0b11100100, 0, 0xFF, 0b00011011}.begin()));
    file.pop_back();
    CHECK(!ToGameCube(Console::Xbox, "a.tgax", file, error));
  }
  {
    // Z-order: right of the first point is number 1, below it number 2.
    Bytes file = TextureHead(64, 0, 4, 4, 42);
    for (std::uint8_t i = 0; i < 16; ++i)
      file.insert(file.end(), {static_cast<std::uint8_t>(i + 100), static_cast<std::uint8_t>(i + 50), i, 200});
    const auto data = ToGameCube(Console::Xbox, "a.tgax", file, error);
    const auto texture = data ? Texture::Parse(*data, error) : std::nullopt;
    CHECK(texture && texture->pixels.size() == 64);
    if (texture) {
      CHECK(texture->pixels[0] == 200 && texture->pixels[1] == 0 && texture->pixels[3] == 1 && texture->pixels[9] == 2);
      CHECK(texture->pixels[34] == 51 && texture->pixels[35] == 101);
    }
  }
  {
    // Too small to be stored in another order. The colour 1 is half transparent.
    Bytes file = TextureHead(8, 64, 4, 4, 0);
    file.insert(file.end(), {0x10, 0, 0, 0, 0, 0, 0, 0});
    for (std::uint8_t i = 0; i < 16; ++i)
      file.insert(file.end(), {i, static_cast<std::uint8_t>(i + 50), 7, static_cast<std::uint8_t>(i == 1 ? 64 : 128)});
    const auto data = ToGameCube(Console::PlayStation2, "a.tgax", file, error);
    const auto texture = data ? Texture::Parse(*data, error) : std::nullopt;
    CHECK(texture && texture->pixels.size() == 64);
    if (texture)
      CHECK(texture->pixels[0] == 255 && texture->pixels[2] == 128 && texture->pixels[3] == 1 && texture->pixels[34] == 51);
  }
}

// A triangle, as the Xbox stores it
static Bytes XboxTriangle(std::uint32_t lastVertex) {
  Builder file;
  const auto root = file.Add(0xFFFFFFFFu, "FILE"), mesh = file.Add(root, "MESH");
  file.Add(mesh, "TYPE", LittleData(1u));
  const auto materials = file.Add(mesh, "MTRL");
  file.Add(materials, "TXTR", Text(std::string("data\\a.tga") + '\0'));
  Bytes layer(80);
  SetLittle(layer, 16, std::bit_cast<std::uint32_t>(1.0f));
  SetLittle(layer, 20, 1);
  SetLittle(layer, 36, std::bit_cast<std::uint32_t>(1.0f));
  SetLittle(layer, 40, std::bit_cast<std::uint32_t>(1.0f));
  file.Add(materials, "TXST", layer);
  file.Add(materials, "RNST", LittleData(1u, 0u));
  file.Add(materials, "MTRL", LittleData(0u, 1.0f, 0u, 1u, 0u));
  Bytes vertices = LittleData(0u, 28u, 3u);
  for (std::uint32_t i = 0; i < 3; ++i)
    for (const std::uint32_t value : {std::bit_cast<std::uint32_t>(static_cast<float>(i == 1)), std::bit_cast<std::uint32_t>(static_cast<float>(i == 2)), 0u, 0u,
                                      0xFF102030u, 0u, 0u})
      Little(vertices, value);
  const auto lists = file.Add(mesh, "VBFS");
  file.Add(lists, "VBUF", vertices);
  const auto node = file.Add(mesh, "NODE");
  file.Add(node, "BBOX", LittleData(0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f));
  const auto geometry = file.Add(node, "GEOM");
  file.Add(geometry, "INFO", LittleData(0u, 0u, 0u));
  file.Add(geometry, "PBUF", LittleData(28u, 1u << 18 | 0x17FC, 6u, 1u << 18 | 0x1800, 0u | 1u << 16, 1u << 18 | 0x1808, lastVertex, 0u));
  return LittleParts(file);
}

static void TestModels() {
  std::string error;
  const auto data = ToGameCube(Console::Xbox, "a.mtf", XboxTriangle(2), error);
  CHECK(data.has_value());
  const auto model = data ? Model::Parse(*data, error) : std::nullopt;
  CHECK(model && model->strips.size() == 1 && model->vertices.size() == 1);
  if (model && model->vertices.size() == 1) {
    // Each value only once
    CHECK(model->vertices[0].positions.size() == 36 && model->vertices[0].colors.size() == 4);
    // The model reader makes colours brighter, so only their order is the same: red first.
    const Bytes& colors = model->vertices[0].colors;
    CHECK(colors.size() == 4 && colors[0] < colors[1] && colors[1] < colors[2] && colors[3] == 0xFF);
  }
  CHECK(!ToGameCube(Console::Xbox, "a.mtf", XboxTriangle(3), error));
  CHECK(!ToGameCube(Console::Xbox, "a.mtf", {}, error));
  // No damage may crash it.
  const Bytes good = XboxTriangle(2);
  for (std::size_t size = 0; size < good.size(); size += 3)
    ToGameCube(Console::Xbox, "a.mtf", Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)), error);
  for (std::size_t at = 0; at < good.size(); ++at) {
    for (const std::uint8_t value : {0x00, 0x7F, 0xFF}) {
      Bytes bad = good;
      bad[at] = value;
      for (const Console console : {Console::Xbox, Console::PlayStation2})
        if (const auto changed = ToGameCube(console, "a.mtf", bad, error))
          Model::Parse(*changed, error);
    }
  }
}

// A large piece is cut into smaller ones, and its triangles become strips. None may get lost, or turn round.
static void TestPieces() {
  constexpr std::uint32_t kSide = 40;
  std::vector<other::ModelVertex> vertices;
  for (std::uint32_t i = 0; i < kSide * kSide; ++i) {
    auto& vertex = vertices.emplace_back();
    vertex.Set(other::ModelVertex::kPlace, Data(static_cast<float>(i % kSide), static_cast<float>(i / kSide), 0.0f));
  }
  other::ModelPiece triangles{0, &vertices, {}, {}}, strips = triangles;
  for (std::uint32_t y = 0; y + 1 < kSide; ++y) {
    auto& strip = strips.strips.emplace_back();
    for (std::uint32_t x = 0; x < kSide; ++x) {
      strip.insert(strip.end(), {y * kSide + x, (y + 1) * kSide + x});
      if (x + 1 == kSide)
        continue;
      const std::uint32_t a = y * kSide + x, b = a + kSide, c = a + 1, d = b + 1;
      triangles.triangles.insert(triangles.triangles.end(), {a, b, c, c, b, d});
    }
  }
  // The strips of the Xbox are connected by triangles of no size.
  std::vector<std::uint32_t> connected;
  for (const auto& strip : strips.strips) {
    if (!connected.empty())
      connected.insert(connected.end(), {connected.back(), strip.front()});
    connected.insert(connected.end(), strip.begin(), strip.end());
  }
  strips.strips = {connected};

  std::string error;
  const Bytes source = XboxTriangle(2);
  for (const other::ModelPiece& piece : {triangles, strips}) {
    const std::vector<other::Part> parts = other::ReadParts(source);
    other::PartWriter out;
    const int file = out.Group("FILE", -1), mesh = out.Group("MESH", file);
    out.Add("TYPE", mesh, Data(1u));
    other::CopyMaterials(parts, out, mesh);
    out.Add("BBOX", out.Group("NODE", mesh), Data(0.0f, 0.0f, 0.0f, 40.0f, 40.0f, 0.0f));
    other::WritePieces(parts, out, mesh, {piece});
    const auto model = Model::Parse(out.Finish(), error);
    CHECK(model && model->strips.size() > 4);
    if (!model)
      continue;
    std::multiset<std::array<std::uint32_t, 3>> found;
    std::size_t corners = 0;
    for (const auto& drawn : model->strips) {
      const Bytes& positions = model->vertices[drawn.vertices].positions;
      const auto number = [&](std::size_t at) {
        const std::size_t vertex = static_cast<std::size_t>(drawn.commands[at] << 8 | drawn.commands[at + 1]) * 12;
        const auto value = [&](std::size_t from) {
          return static_cast<std::uint32_t>(std::bit_cast<float>(std::uint32_t{positions[from]} << 24 | std::uint32_t{positions[from + 1]} << 16));
        };
        return value(vertex + 4) * kSide + value(vertex);
      };
      for (std::size_t at = 0; at + 3 <= drawn.commands.size() && drawn.commands[at] != 0;) {
        const bool isStrip = drawn.commands[at] >> 3 == 0x98 >> 3;
        const std::size_t count = static_cast<std::size_t>(drawn.commands[at + 1] << 8 | drawn.commands[at + 2]);
        at += 3;
        for (std::size_t i = 0; i + 2 < count; i += isStrip ? 1 : 3) {
          std::array<std::uint32_t, 3> triangle = {number(at + i * 10), number(at + (i + 1) * 10), number(at + (i + 2) * 10)};
          if (triangle[0] == triangle[1] || triangle[1] == triangle[2] || triangle[0] == triangle[2])
            continue;
          if (isStrip && i % 2 != 0)
            std::swap(triangle[0], triangle[1]);
          std::rotate(triangle.begin(), std::min_element(triangle.begin(), triangle.end()), triangle.end());
          found.insert(triangle);
        }
        at += count * 10;
        corners += count;
      }
    }
    std::multiset<std::array<std::uint32_t, 3>> wanted;
    for (std::size_t i = 0; i < triangles.triangles.size(); i += 3) {
      std::array<std::uint32_t, 3> triangle = {triangles.triangles[i], triangles.triangles[i + 1], triangles.triangles[i + 2]};
      std::rotate(triangle.begin(), std::min_element(triangle.begin(), triangle.end()), triangle.end());
      wanted.insert(triangle);
    }
    CHECK(found == wanted);
    CHECK(corners < triangles.triangles.size() * 2 / 3);
  }
}

static void TestSounds() {
  std::string error;
  Bytes xbox = Text("RIFF");
  Little(xbox, 100u);
  for (const char letter : std::string("WAVEfmt "))
    xbox.push_back(static_cast<std::uint8_t>(letter));
  Little(xbox, 20u);
  Little(xbox, 0x69, 2);
  Little(xbox, 1, 2);
  Little(xbox, 12000u);
  Little(xbox, 6750u);
  for (const std::uint32_t value : {36u, 4u, 2u, 64u})
    Little(xbox, value, 2);
  for (const char letter : std::string("data"))
    xbox.push_back(static_cast<std::uint8_t>(letter));
  Little(xbox, 36u);
  Little(xbox, 1000, 2);
  Little(xbox, 0, 2);
  xbox.resize(xbox.size() + 32);
  xbox[xbox.size() - 32] = 0x04; // up by 7 / 8 + 7, and all others by 7 / 8: 0
  const auto first = Sound::ParseXbox(xbox, error);
  CHECK(first && first->rate == 12000 && first->channels == 1 && first->samples.size() == 64);
  if (first)
    CHECK(first->samples[0] == 1000 && first->samples[1] == 1007);

  Bytes ps2 = Text("VAGp");
  ps2.resize(48);
  ps2[15] = 48;   // bytes
  ps2[18] = 0x1F; // 8000 samples a second
  ps2[19] = 0x40;
  ps2.insert(ps2.end(), {0x00, 0, 0x71}); // no guess: 1 and 7, times 4096
  ps2.resize(48 + 32);
  ps2[48 + 16 + 1] = 7; // the end
  ps2.resize(48 + 48);
  const auto second = Sound::ParsePlayStation2(ps2, error);
  CHECK(second && second->rate == 8000 && second->samples.size() == 28);
  if (second)
    CHECK(second->samples[0] == 4096 && second->samples[1] == 7 * 4096 && second->samples[2] == 0);
  for (const Bytes& sound : {xbox, ps2}) {
    for (std::size_t size = 0; size < sound.size(); ++size) {
      const Bytes cut(sound.begin(), sound.begin() + static_cast<std::ptrdiff_t>(size));
      Sound::ParseXbox(cut, error);
      Sound::ParsePlayStation2(cut, error);
    }
  }
}

int main() {
  TestDiscs();
  TestArchives();
  TestTexts();
  TestTextures();
  TestModels();
  TestPieces();
  TestSounds();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
