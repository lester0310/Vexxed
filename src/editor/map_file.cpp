#include "map_file.hpp"

#include "project.hpp" // ReadWholeFile

#include "files/mods.hpp"
#include "mods/glb_loader.hpp"
#include "mods/glb_parse.hpp"
#include "mods/picture_file.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;
using glb::Get;
using glb::GetIndex;
using glb::Json;
using Bytes = std::vector<std::uint8_t>;

static_assert(MapFile::kMostTriangles == kMostGlbTriangles);

void Little(Bytes& out, std::size_t value) {
  for (int i = 0; i < 4; ++i)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

// Calls `use(node, primitive, points, triangles)` for each part of the map, always in the same order.
template <class Use> void ForEachPart(const glb::Document& document, const Use& use) {
  for (const glb::MeshNode& node : glb::FindNodes(document.json).meshes) {
    for (const Json& primitive : Get(Get(Get(document.json, "meshes"), node.mesh), "primitives")) {
      const auto points = glb::ReadPoints(document, primitive);
      if (!points)
        continue;
      auto triangles = glb::ReadTriangles(document, primitive, points->positions.size());
      if (!triangles.empty())
        use(node, primitive, *points, std::move(triangles));
    }
  }
}

std::string MaterialName(const Json& document, std::optional<std::size_t> material) {
  const std::string name = material ? glb::GetText(Get(Get(document, "materials"), *material), "name") : "";
  return !name.empty() ? name : material ? "Material " + std::to_string(*material + 1) : "Without a material";
}

// Only names are read, no ways out of the folder.
std::optional<std::filesystem::path> PathOf(const std::string& uri, std::string& plain) {
  plain.clear();
  for (std::size_t i = 0; i < uri.size(); ++i) {
    const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    const bool isCode = uri[i] == '%' && i + 2 < uri.size() && digit(uri[i + 1]) >= 0 && digit(uri[i + 2]) >= 0;
    plain += isCode ? static_cast<char>(digit(uri[i + 1]) * 16 + digit(uri[i + 2])) : uri[i];
    i += isCode ? 2 : 0;
  }
  const std::filesystem::path name = TextToPath(plain);
  return name.is_relative() && std::find(name.begin(), name.end(), "..") == name.end() ? std::optional(name) : std::nullopt;
}

bool IsWhite(const std::uint8_t* pixel) { return std::min({pixel[0], pixel[1], pixel[2]}) >= 240; }

// The share of its pixels that are white. Nothing: some are see-through already
std::optional<float> ShareOfWhite(const PictureFile& picture) {
  std::size_t white = 0;
  for (std::size_t i = 0; i < picture.pixels.size(); i += 4) {
    if (picture.pixels[i + 3] < 250)
      return std::nullopt;
    white += IsWhite(&picture.pixels[i]);
  }
  return static_cast<float>(white) / static_cast<float>(std::max<std::size_t>(picture.pixels.size() / 4, 1));
}

// White becomes see-through. It gets the colour of the rest, so that nothing shines at the edges.
void ClearWhite(PictureFile& picture) {
  std::array<std::size_t, 3> sum{};
  std::size_t others = 1;
  for (std::size_t i = 0; i < picture.pixels.size(); i += 4) {
    if (IsWhite(&picture.pixels[i]))
      continue;
    ++others;
    for (std::size_t part = 0; part < 3; ++part)
      sum[part] += picture.pixels[i + part];
  }
  for (std::size_t i = 0; i < picture.pixels.size(); i += 4) {
    if (!IsWhite(&picture.pixels[i]))
      continue;
    for (std::size_t part = 0; part < 3; ++part)
      picture.pixels[i + part] = static_cast<std::uint8_t>(sum[part] / others);
    picture.pixels[i + 3] = 0;
  }
}

glb::Mat4 ToMat4(const Matrix& from) {
  glb::Mat4 out = glb::kIdentity;
  for (std::size_t row = 0; row < 3; ++row)
    for (std::size_t column = 0; column < 4; ++column)
      out[column * 4 + row] = from[row][column];
  return out;
}

std::optional<PictureFile> ReadImage(const glb::Document& document, const std::filesystem::path& folder, const Json& image) {
  std::string plain, ignored;
  if (const auto view = GetIndex(image, "bufferView")) {
    const auto data = document.ReadView(*view);
    return data ? PictureFile::Read(*data, ignored) : std::nullopt;
  }
  const auto name = PathOf(glb::GetText(image, "uri"), plain);
  const auto data = name ? ReadWholeFile(folder / *name, ignored) : std::nullopt;
  return data ? PictureFile::Read({reinterpret_cast<const std::uint8_t*>(data->data()), data->size()}, ignored) : std::nullopt;
}

// Puts together a new file with only what it needs of another one.
class Writer {
public:
  Writer(const glb::Document& from, const std::filesystem::path& folder, const std::set<std::string>& clear) : m_from(from), m_folder(folder), m_clear(clear) {
    for (const char* const list : {"nodes", "meshes", "materials", "accessors", "bufferViews", "textures", "images"})
      m_out[list] = Json::array();
    m_out["asset"] = {{"version", "2.0"}, {"generator", "Vexxed Level Editor"}};
    for (const char* const kept : {"samplers", "extensionsUsed", "extensionsRequired"})
      if (from.json.contains(kept))
        m_out[kept] = from.json[kept];
  }

  void AddPart(const glb::Mat4& place, const std::string& name, const Json& primitive, std::span<const glb::Triangle> triangles) {
    Json part{{"attributes", Json::object()}, {"mode", 4}};
    for (const char* const kept : {"POSITION", "NORMAL", "TEXCOORD_0", "TEXCOORD_1", "COLOR_0"})
      if (const auto accessor = GetIndex(Get(primitive, "attributes"), kept))
        part["attributes"][kept] = CopyAccessor(*accessor);
    if (const auto material = GetIndex(primitive, "material"))
      part["material"] = CopyMaterial(*material);
    Bytes numbers;
    for (const glb::Triangle& triangle : triangles)
      for (const std::uint32_t corner : triangle)
        Little(numbers, corner);
    part["indices"] = m_out["accessors"].size();
    m_out["accessors"].push_back({{"bufferView", AddView(numbers)}, {"componentType", 5125}, {"count", triangles.size() * 3}, {"type", "SCALAR"}});
    m_out["nodes"].push_back({{"name", name}, {"matrix", place}, {"mesh", m_out["meshes"].size()}});
    m_out["meshes"].push_back({{"name", name}, {"primitives", {std::move(part)}}});
  }

  std::optional<Bytes> Finish(std::string& error) {
    if (!m_problem.empty()) {
      error = m_problem;
      return std::nullopt;
    }
    Json roots = Json::array();
    for (std::size_t i = 0; i < m_out["nodes"].size(); ++i)
      roots.push_back(i);
    m_out["scene"] = 0;
    m_out["scenes"] = {{{"nodes", std::move(roots)}}};
    m_out["buffers"] = {{{"byteLength", m_data.size()}}};
    for (const char* const list : {"materials", "textures", "images"}) // must not be empty
      if (m_out[list].empty())
        m_out.erase(list);
    std::string text = m_out.dump(-1, ' ', false, Json::error_handler_t::replace);
    text.resize((text.size() + 3) / 4 * 4, ' ');
    Bytes out;
    Little(out, 0x46546C67);
    Little(out, 2);
    Little(out, 28 + text.size() + m_data.size());
    Little(out, text.size());
    Little(out, 0x4E4F534A);
    out.insert(out.end(), text.begin(), text.end());
    Little(out, m_data.size());
    Little(out, 0x004E4942);
    out.insert(out.end(), m_data.begin(), m_data.end());
    return out;
  }

private:
  using Numbers = std::map<std::size_t, std::size_t>; // from the old to the new place in a list

  std::size_t AddView(std::span<const std::uint8_t> data) {
    m_out["bufferViews"].push_back({{"buffer", 0}, {"byteOffset", m_data.size()}, {"byteLength", data.size()}});
    m_data.insert(m_data.end(), data.begin(), data.end());
    m_data.resize((m_data.size() + 3) / 4 * 4);
    return m_out["bufferViews"].size() - 1;
  }

  // Changes the number of a view in `object` to that of its copy.
  void MoveView(Json& object) {
    const auto old = GetIndex(object, "bufferView");
    if (!old)
      return;
    const auto [known, isNew] = m_views.try_emplace(*old);
    if (isNew) {
      const auto data = m_from.ReadView(*old);
      known->second = AddView(data.value_or(std::span<const std::uint8_t>()));
      const Json& from = Get(Get(m_from.json, "bufferViews"), *old);
      if (from.contains("byteStride"))
        m_out["bufferViews"].back()["byteStride"] = from["byteStride"];
    }
    object["bufferView"] = known->second;
  }

  std::size_t CopyAccessor(std::size_t old) {
    const auto [known, isNew] = m_accessors.try_emplace(old, m_out["accessors"].size());
    if (isNew) {
      Json copy = Get(Get(m_from.json, "accessors"), old);
      MoveView(copy);
      if (copy.contains("sparse"))
        for (const char* const part : {"indices", "values"})
          if (copy["sparse"].contains(part))
            MoveView(copy["sparse"][part]);
      m_out["accessors"].push_back(std::move(copy));
    }
    return known->second;
  }

  std::size_t CopyMaterial(std::size_t old) {
    const auto [known, isNew] = m_materials.try_emplace(old, m_out["materials"].size());
    if (isNew) {
      Json copy = Get(Get(m_from.json, "materials"), old);
      if (!copy.is_object())
        copy = Json::object();
      m_clears = m_clear.contains(MaterialName(m_from.json, old));
      if (m_clears) {
        copy["alphaMode"] = "MASK";
        copy["alphaCutoff"] = 0.5;
      }
      MoveTextures(copy);
      m_out["materials"].push_back(std::move(copy));
    }
    return known->second;
  }

  // Everything whose name ends with Texture is one, also in the parts of extensions.
  void MoveTextures(Json& object) {
    for (auto& [name, part] : object.items()) {
      if (!part.is_object())
        continue;
      if (const auto old = name.ends_with("Texture") ? GetIndex(part, "index") : std::nullopt)
        part["index"] = CopyTexture(*old);
      MoveTextures(part);
    }
  }

  std::size_t CopyTexture(std::size_t old) {
    const auto [known, isNew] = m_textures.try_emplace(old * 2 + m_clears, m_out["textures"].size());
    if (isNew) {
      Json copy = Get(Get(m_from.json, "textures"), old);
      if (!copy.is_object())
        copy = Json::object();
      MoveImages(copy);
      m_out["textures"].push_back(std::move(copy));
    }
    return known->second;
  }

  void MoveImages(Json& texture) {
    if (const auto old = GetIndex(texture, "source"))
      texture["source"] = CopyImage(*old);
    if (texture.contains("extensions"))
      for (auto& [name, part] : texture["extensions"].items())
        if (part.is_object())
          MoveImages(part);
  }

  std::size_t CopyImage(std::size_t old) {
    const auto [known, isNew] = m_images.try_emplace(old * 2 + m_clears, m_out["images"].size());
    if (!isNew)
      return known->second;
    Json copy = Get(Get(m_from.json, "images"), old);
    if (!copy.is_object())
      copy = Json::object();
    if (m_clears) {
      if (auto picture = ReadImage(m_from, m_folder, copy)) {
        ClearWhite(*picture);
        copy = Json{{"mimeType", "image/png"}, {"bufferView", AddView(picture->WritePng())}};
      }
    }
    if (!m_clears || copy.contains("uri"))
      MoveView(copy);
    if (const std::string uri = glb::GetText(copy, "uri"); !uri.empty() && !uri.starts_with("data:")) {
      // The map can be sent to somebody else only if its pictures go with it.
      std::string plain, ignored;
      const auto name = PathOf(uri, plain);
      if (const auto data = name ? ReadWholeFile(m_folder / *name, ignored) : std::nullopt) {
        copy.erase("uri");
        copy["bufferView"] = AddView({reinterpret_cast<const std::uint8_t*>(data->data()), data->size()});
        copy["mimeType"] = plain.ends_with(".png") || plain.ends_with(".PNG") ? "image/png" : "image/jpeg";
      } else {
        m_problem = "the picture " + plain + " is not beside the map";
      }
    }
    m_out["images"].push_back(std::move(copy));
    return known->second;
  }

  const glb::Document& m_from;
  const std::filesystem::path& m_folder;
  const std::set<std::string>& m_clear;
  bool m_clears = false; // the material that is copied now
  Json m_out = Json::object();
  Bytes m_data;
  Numbers m_views, m_accessors, m_materials, m_textures, m_images;
  std::string m_problem;
};

} // namespace

std::shared_ptr<const MapFile> MapFile::Open(const std::filesystem::path& path, std::string& error) {
  const auto data = ReadWholeFile(path, error);
  if (!data)
    return nullptr;
  return Parse({data->begin(), data->end()}, path.parent_path(), error);
}

std::shared_ptr<const MapFile> MapFile::Parse(std::vector<std::uint8_t> file, const std::filesystem::path& folder, std::string& error) {
  auto out = std::make_shared<MapFile>();
  out->file = std::move(file);
  out->folder = folder;
  try {
    const auto document = glb::Document::Parse(out->file, error);
    if (!document)
      return nullptr;
    std::map<std::optional<std::size_t>, std::uint32_t> materials;
    bool isGood = true;
    ForEachPart(*document, [&](const glb::MeshNode& node, const Json& primitive, const glb::Points& points, std::vector<glb::Triangle> triangles) {
      const auto material = GetIndex(primitive, "material");
      const auto [known, isNew] = materials.try_emplace(material, static_cast<std::uint32_t>(out->materials.size()));
      if (isNew)
        out->materials.push_back(MaterialName(document->json, material));
      for (glb::Triangle& triangle : triangles) {
        if (glb::IsMirrored(node.place))
          std::swap(triangle[1], triangle[2]);
        Face face{{}, known->second};
        for (std::size_t i = 0; i < 3; ++i) {
          face.corners[i] = glb::MovePoint(node.place, points.positions[triangle[i]]);
          isGood = isGood && std::isfinite(Dot(face.corners[i], face.corners[i]));
        }
        out->faces.push_back(face);
      }
    });
    if (out->faces.empty() || !isGood) {
      error = isGood ? "it has no triangles" : "some of its points have no valid place";
      return nullptr;
    }
  } catch (const std::exception&) {
    error = "it is damaged: a value in its text has the wrong type";
    return nullptr;
  }
  out->low = out->high = out->faces.front().corners[0];
  for (const Face& face : out->faces)
    for (const Vector& corner : face.corners)
      for (std::size_t i = 0; i < 3; ++i) {
        out->low[i] = std::min(out->low[i], corner[i]);
        out->high[i] = std::max(out->high[i], corner[i]);
      }
  return out;
}

std::vector<std::vector<std::uint8_t>> MapFile::Write(const Matrix& place, std::string& error, std::size_t mostTriangles, const std::set<std::string>& clear) const {
  std::vector<Bytes> out;
  try {
    const auto document = glb::Document::Parse(file, error);
    if (!document)
      return {};
    const glb::Mat4 whole = ToMat4(place);
    std::optional<Writer> writer;
    std::size_t room = 0;
    bool isGood = true;
    const auto finish = [&] {
      auto one = writer ? writer->Finish(error) : std::nullopt;
      isGood = isGood && (one || !writer);
      if (one)
        out.push_back(std::move(*one));
      writer.reset();
    };
    ForEachPart(*document, [&](const glb::MeshNode& node, const Json& primitive, const glb::Points&, std::vector<glb::Triangle> triangles) {
      for (std::span<const glb::Triangle> rest = triangles; !rest.empty();) {
        if (room == 0) {
          finish();
          writer.emplace(*document, folder, clear);
          room = mostTriangles;
        }
        const std::size_t count = std::min(room, rest.size());
        writer->AddPart(glb::Multiply(whole, node.place), node.name, primitive, rest.first(count));
        room -= count;
        rest = rest.subspan(count);
      }
    });
    finish();
    if (!isGood)
      return {};
  } catch (const std::exception&) {
    error = "it is damaged: a value in its text has the wrong type";
    return {};
  }
  return out;
}

std::vector<std::string> MapFile::FindWhite() const {
  constexpr float kLeast = 0.03f, kMost = 0.97f; // of the picture
  std::vector<std::string> out;
  std::string error;
  try {
    const auto document = glb::Document::Parse(file, error);
    if (!document)
      return out;
    const Json& all = Get(document->json, "materials");
    std::map<std::size_t, bool> known; // by image
    for (std::size_t i = 0; i < all.size(); ++i) {
      const std::string mode = glb::GetText(all[i], "alphaMode"), name = MaterialName(document->json, i);
      const auto texture = GetIndex(Get(Get(all[i], "pbrMetallicRoughness"), "baseColorTexture"), "index");
      const auto image = texture ? GetIndex(Get(Get(document->json, "textures"), *texture), "source") : std::nullopt;
      if (!image || mode == "MASK" || mode == "BLEND" || std::find(materials.begin(), materials.end(), name) == materials.end())
        continue;
      const auto [found, isNew] = known.try_emplace(*image, false);
      if (isNew) {
        const auto picture = ReadImage(*document, folder, Get(Get(document->json, "images"), *image));
        const auto share = picture ? ShareOfWhite(*picture) : std::nullopt;
        found->second = share && *share > kLeast && *share < kMost;
      }
      if (found->second && std::find(out.begin(), out.end(), name) == out.end())
        out.push_back(name);
    }
  } catch (const std::exception&) {
    out.clear();
  }
  return out;
}

std::filesystem::path FindMapFile(const std::string& name, const std::filesystem::path& beside) {
  const std::filesystem::path path = TextToPath(name);
  std::error_code problem;
  if (std::filesystem::exists(path, problem) || beside.empty())
    return path;
  // Both kinds of slashes, because it can come from another system
  const std::filesystem::path other = beside / TextToPath(name.substr(name.find_last_of("/\\") + 1));
  return std::filesystem::exists(other, problem) ? other : path;
}

std::string WriteNames(const std::set<std::string>& names) { return names.empty() ? std::string() : Json(names).dump(-1, ' ', false, Json::error_handler_t::replace); }

std::set<std::string> ReadNames(const std::string& text) {
  std::set<std::string> out;
  const Json list = Json::parse(text, nullptr, false);
  if (list.is_array())
    for (const Json& name : list)
      if (name.is_string())
        out.insert(name.get<std::string>());
  return out;
}

} // namespace vexxed::editor
