#include "mods/glb_materials.hpp"

#include "mods/picture_file.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>

namespace vexxed::glb {
namespace {

using Layer = MaterialSet::Layer;
using Factor = std::array<float, 4>;
constexpr Factor kWhite = {1, 1, 1, 1};

// glTF gives colours as amounts of light. Pictures, and the game, use steps that look even.
std::uint8_t ToStep(float light) {
  light = std::clamp(light, 0.0f, 1.0f);
  return static_cast<std::uint8_t>(std::lround(255 * (light <= 0.0031308f ? light * 12.92f : 1.055f * std::pow(light, 1 / 2.4f) - 0.055f)));
}
float ToLight(std::uint8_t step) {
  const float value = static_cast<float>(step) / 255;
  return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
}
std::uint8_t ToByte(float value) { return static_cast<std::uint8_t>(std::lround(255 * std::clamp(value, 0.0f, 1.0f))); }

void Tint(PictureFile& picture, const Factor& factor) {
  std::array<std::array<std::uint8_t, 256>, 4> table;
  for (std::size_t c = 0; c < 4; ++c)
    for (std::size_t i = 0; i < 256; ++i)
      table[c][i] = c == 3 ? ToByte(static_cast<float>(i) / 255 * factor[c]) : ToStep(ToLight(static_cast<std::uint8_t>(i)) * factor[c]);
  for (std::size_t i = 0; i < picture.pixels.size(); ++i)
    picture.pixels[i] = table[i % 4][picture.pixels[i]];
}

// "my%20picture.png" and so on
std::string DecodeAddress(const std::string& text) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto isHex = [&](std::size_t at) { return at < text.size() && std::isxdigit(static_cast<unsigned char>(text[at])); };
    if (text[i] == '%' && isHex(i + 1) && isHex(i + 2)) {
      out += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else {
      out += text[i];
    }
  }
  return out;
}

// The path of a picture beside the .glb, or nothing if it is somewhere else: a mod must not read other files of the player.
std::optional<std::filesystem::path> PathBeside(const std::string& address) {
  const std::string text = DecodeAddress(address);
  const std::filesystem::path path(std::u8string(text.begin(), text.end()));
  if (text.empty() || text.find_first_of(":\\") != std::string::npos || path.is_absolute() || path.has_root_path() ||
      std::find(path.begin(), path.end(), "..") != path.end())
    return std::nullopt;
  return path;
}

// Reads the pictures of the file, each once and only if something uses it.
class PictureReader {
public:
  PictureReader(const Document& document, const GlbPictures& from, Materials& out, std::vector<std::string>& warnings)
      : m_document(document), m_from(from), m_out(out), m_warnings(warnings) {}

  // `use`: a part of a material that names a texture. Returns the number of its image.
  std::optional<std::size_t> Find(const Json& use) const {
    const auto texture = GetIndex(use, "index");
    return texture ? GetIndex(Get(Get(m_document.json, "textures"), *texture), "source") : std::nullopt;
  }

  // Null if it cannot be read.
  const PictureFile* Read(std::size_t image) {
    const auto [place, isNew] = m_images.try_emplace(image);
    if (isNew) {
      const Json& from = Get(Get(m_document.json, "images"), image);
      std::string error;
      if (const auto file = ReadFile(from, error))
        place->second = PictureFile::Read(file->first, error);
      if (!place->second)
        m_warnings.push_back("The picture " + NameOf(from, "without a name") + " cannot be used: " + error + ".");
    }
    return place->second ? &*place->second : nullptr;
  }

  // The number of this picture among the textures, in this colour. `opacity`: a picture of the game that gives its own, if this one has none
  std::optional<int> Add(std::size_t image, const Factor& factor, const std::string& name = {}, const Texture* opacity = nullptr) {
    const auto [place, isNew] = m_added.try_emplace({image, factor, opacity ? name : std::string()});
    if (const PictureFile* picture = isNew ? Read(image) : nullptr) {
      PictureFile tinted = *picture;
      if (factor != kWhite)
        Tint(tinted, factor);
      if (opacity)
        tinted.TakeOpacity(*opacity);
      place->second = AddTexture(tinted.ToTexture(), "picture");
    }
    return place->second;
  }

  // A picture that a material names itself: one of the file, by its name, or else a file beside it.
  std::optional<int> AddNamed(const std::string& name) {
    const Json& images = Get(m_document.json, "images");
    for (std::size_t i = 0; images.is_array() && i < images.size(); ++i)
      if (const std::string other = GetText(images[i], "name"); other == name || other == name.substr(0, name.rfind('.')))
        return Add(i, kWhite);
    const auto [place, isNew] = m_named.try_emplace(name);
    if (isNew) {
      std::string error;
      std::optional<PictureFile> picture;
      if (const auto file = ReadFile(Json{{"uri", name}}, error))
        picture = PictureFile::Read(file->first, error);
      if (picture)
        place->second = AddTexture(picture->ToTexture(), "picture");
      else
        m_warnings.push_back("The picture " + name + " cannot be used: " + error + ".");
    }
    return place->second;
  }

  int AddColor(const Factor& factor) {
    return AddTexture(SolidColorTexture({ToStep(factor[0]), ToStep(factor[1]), ToStep(factor[2]), ToByte(factor[3])}), "color");
  }

private:
  using File = std::pair<std::span<const std::uint8_t>, std::vector<std::uint8_t>>; // the second one owns the first, if it is not in the .glb

  std::optional<File> ReadFile(const Json& image, std::string& error) {
    if (const auto view = GetIndex(image, "bufferView")) {
      if (const auto bytes = m_document.ReadView(*view))
        return File{*bytes, {}};
      error = "it is missing in the file";
      return std::nullopt;
    }
    const auto path = PathBeside(GetText(image, "uri"));
    if (!path || m_from.folder.empty()) {
      error = "it is not inside the file";
      return std::nullopt;
    }
    auto bytes = ReadWholeFile(m_from.folder / *path, error);
    if (!bytes)
      return std::nullopt;
    m_out.files.push_back(*path);
    File out{{}, std::move(*bytes)};
    out.first = out.second;
    return out;
  }

  int AddTexture(Texture texture, const char* kind) {
    const auto number = static_cast<int>(m_out.set.textureNames.size());
    m_out.set.textureNames.push_back("glb " + std::string(kind) + " " + std::to_string(number)); // no file of the game has a space there
    m_out.pictures.push_back(Film{{std::move(texture)}, 0});
    return number;
  }

  const Document& m_document;
  const GlbPictures& m_from;
  Materials& m_out;
  std::vector<std::string>& m_warnings;
  std::map<std::size_t, std::optional<PictureFile>> m_images;
  std::map<std::tuple<std::size_t, Factor, std::string>, std::optional<int>> m_added;
  std::map<std::string, std::optional<int>> m_named;
};

// Vexxed Explorer calls the materials of a character material_0 and so on, and those of other models by the name of the model. Blender
// adds .001 if a name is used twice.
std::optional<std::size_t> FindOrigin(std::string name, const MaterialSet& original, const std::string& stem, bool isCharacter) {
  const auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
  if (name.size() > 4 && name[name.size() - 4] == '.' && std::all_of(name.end() - 3, name.end(), isDigit))
    name.resize(name.size() - 4);
  const std::size_t line = name.rfind('_');
  if (line == std::string::npos || line + 1 == name.size() || name.size() - line > 6 ||
      !std::all_of(name.begin() + static_cast<std::ptrdiff_t>(line) + 1, name.end(), isDigit))
    return std::nullopt;
  const std::string first = name.substr(0, line);
  const auto isSame = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
  if (!(isCharacter && first == "material") && !std::equal(first.begin(), first.end(), stem.begin(), stem.end(), isSame))
    return std::nullopt;
  const std::size_t number = std::stoul(name.substr(line + 1));
  return number < original.materials.size() ? std::optional(number) : std::nullopt;
}

Placement ReadPlacement(const Json& use) {
  Placement out;
  const Json& change = Get(Get(use, "extensions"), "KHR_texture_transform");
  out.from = std::min<std::size_t>(GetIndex(change, "texCoord").value_or(GetIndex(use, "texCoord").value_or(0)), 1);
  const auto read = [&](const char* key, std::array<float, 2>& values) {
    if (const Json& from = Get(change, key); from.is_array() && from.size() == 2)
      values = {from[0].get<float>(), from[1].get<float>()};
  };
  read("offset", out.move);
  read("scale", out.scale);
  if (const Json& turn = Get(change, "rotation"); turn.is_number())
    out.turn = turn.get<float>();
  return out;
}

Factor ReadFactor(const Json& values) {
  Factor out = kWhite;
  if (values.is_array() && values.size() == 4)
    for (std::size_t i = 0; i < 4; ++i)
      out[i] = std::clamp(values[i].get<float>(), 0.0f, 1.0f);
  return out;
}

// The layers that Vexxed Explorer wrote, for a model that takes the place of another one. The numbers of their pictures are only right as
// long as no other program has saved the file.
std::vector<Layer> ReadLayers(const Json& material, const Json& textures, PictureReader& reader) {
  std::vector<Layer> out;
  for (const Json& entry : Get(Get(material, "extras"), "layers")) {
    if (!entry.is_array() || entry.size() < 6)
      continue;
    std::array<float, 6> values;
    for (std::size_t i = 0; i < values.size(); ++i)
      values[i] = entry[i].get<float>();
    const auto image = values[1] >= 0 && values[1] < 65536 ? GetIndex(Get(textures, static_cast<std::size_t>(values[1])), "source") : std::nullopt;
    const auto texture = image ? reader.Add(*image, kWhite) : std::nullopt;
    if (!texture)
      continue;
    Layer& layer = out.emplace_back();
    layer.kind = static_cast<std::uint32_t>(std::clamp(values[0], 0.0f, 255.0f));
    layer.texture = *texture;
    layer.coordinates = values[2] == 1 ? 1 : 0;
    layer.opacity = values[3];
    layer.scaleU = values[4];
    layer.scaleV = values[5];
  }
  return out;
}

// A custom property of a material, "vexxed_reflection", names a picture of the surroundings that the material reflects. A reflection
// that the material has already gets this picture instead.
void AddReflection(MaterialSet::Material& material, const Json& from, PictureReader& reader, std::vector<std::string>& warnings) {
  const std::string name = GetText(Get(from, "extras"), "vexxed_reflection");
  if (name.empty())
    return;
  const auto texture = reader.AddNamed(name);
  if (!texture)
    return;
  bool isThere = false;
  for (Layer& layer : material.layers)
    if (layer.kind == Layer::kReflection || layer.kind == Layer::kReflection2 || layer.kind == Layer::kReflection3) {
      layer.texture = *texture;
      isThere = true;
    }
  if (isThere)
    return;
  if (material.layers.size() >= 4) {
    warnings.push_back("The material " + GetText(from, "name") + " is full, so it cannot reflect as well.");
    return;
  }
  Layer& layer = material.layers.emplace_back();
  layer.texture = *texture;
  layer.kind = Layer::kReflection;
}

} // namespace

std::array<float, 2> Placement::Apply(const std::array<float, 2>& at) const {
  const float u = at[0] * scale[0], v = at[1] * scale[1], c = std::cos(turn), s = std::sin(turn);
  return {move[0] + c * u + s * v, move[1] - s * u + c * v};
}

std::size_t Materials::White() {
  if (!m_white) {
    m_white = set.materials.size();
    set.textureNames.push_back("glb white");
    pictures.push_back(Film{{SolidColorTexture({255, 255, 255, 255})}, 0});
    set.materials.emplace_back().layers.emplace_back().texture = static_cast<int>(pictures.size()) - 1;
    origins.emplace_back();
    placements.emplace_back();
  }
  return *m_white;
}

void Materials::RemoveUnused() {
  std::vector<int> numbers(pictures.size(), -1);
  std::vector<std::string> names;
  std::vector<std::optional<Film>> used;
  for (auto& material : set.materials)
    for (Layer& layer : material.layers) {
      if (layer.texture < 0)
        continue;
      const auto old = static_cast<std::size_t>(layer.texture);
      if (numbers[old] < 0) {
        numbers[old] = static_cast<int>(names.size());
        names.push_back(std::move(set.textureNames[old]));
        used.push_back(std::move(pictures[old]));
      }
      layer.texture = numbers[old];
    }
  set.textureNames = std::move(names);
  pictures = std::move(used);
}

Materials ReadMaterials(const Document& document, const MaterialSet& original, const std::string& stem, bool isCharacter, const GlbPictures& from,
                        std::vector<std::string>& warnings) {
  Materials out;
  out.set = original;
  out.pictures.resize(out.set.textureNames.size());
  out.origins.resize(out.set.materials.size());
  out.placements.resize(out.set.materials.size());
  PictureReader reader(document, from, out, warnings);
  std::map<std::string, std::optional<Texture>> disc;
  // Puts an image of the file in the place of the layer's picture, unless it is still the same.
  // `isSolid`: the opacity of the picture does not make holes, but tells where it shines. Other programs do not show that, so it is easily lost.
  const auto replace = [&](Layer& layer, std::size_t image, const Factor& factor, bool isSolid) {
    std::string name;
    const Texture* own = nullptr;
    if (layer.texture >= 0 && from.readOriginal) {
      name = original.textureNames[static_cast<std::size_t>(layer.texture)];
      const auto [place, isNew] = disc.try_emplace(name);
      if (isNew)
        place->second = from.readOriginal(name);
      own = place->second ? &*place->second : nullptr;
      const PictureFile* picture = own && factor == kWhite ? reader.Read(image) : nullptr;
      if (picture && picture->ShowsSame(*own))
        return;
    }
    if (const auto texture = reader.Add(image, factor, name, isSolid ? own : nullptr)) // if not, the game's own stays
      layer.texture = *texture;
  };

  const bool isOurs = GetText(Get(document.json, "asset"), "generator") == "vexxed-files";
  for (const Json& from : Get(document.json, "materials")) {
    MaterialSet::Material material;
    const std::string mode = GetText(from, "alphaMode");
    const auto blending = mode == "MASK" ? MaterialSet::Blending::Holes : mode == "BLEND" ? MaterialSet::Blending::Transparent : MaterialSet::Blending::Solid;
    const Json& surface = Get(from, "pbrMetallicRoughness");
    const Json& main = Get(surface, "baseColorTexture");
    const Json& glowing = Get(from, "emissiveTexture");
    const auto image = reader.Find(main), glow = reader.Find(glowing);
    const Factor factor = ReadFactor(Get(surface, "baseColorFactor"));
    Placement placement = ReadPlacement(main);
    const auto origin = FindOrigin(GetText(from, "name"), original, stem, isCharacter);
    if (origin) {
      material = original.materials[*origin];
      const auto picture = material.MainPicture(), light = material.Glow();
      const bool isSolid = blending == MaterialSet::Blending::Solid && material.blending == blending;
      placement.to = picture ? static_cast<std::size_t>(material.layers[*picture].coordinates) : 0;
      placement.from = std::max(placement.from, placement.to); // older files of Vexxed Explorer do not tell the second set
      if (picture && image)
        replace(material.layers[*picture], *image, factor, isSolid);
      else if (picture && main.is_null()) // the picture has been taken away
        material.layers[*picture].texture = reader.AddColor(factor);
      if (light && light != picture && glow)
        replace(material.layers[*light], *glow, kWhite, isSolid);
    } else {
      if (isOurs)
        material.layers = ReadLayers(from, Get(document.json, "textures"), reader);
      if (material.layers.empty()) {
        const auto texture = image ? reader.Add(*image, factor) : std::nullopt;
        material.layers.emplace_back().texture = texture ? *texture : reader.AddColor(factor);
        if (glow && glow != image)
          if (const auto shining = reader.Add(*glow, kWhite)) {
            Layer& layer = material.layers.emplace_back();
            layer.texture = *shining;
            layer.kind = Layer::kGlow;
          }
      }
    }
    AddReflection(material, from, reader, warnings);
    material.twoSided = Get(from, "doubleSided") == true;
    material.blending = blending;
    if (origin && !out.origins[*origin]) {
      out.numbers.push_back(*origin);
    } else { // new, or a copy
      out.numbers.push_back(out.set.materials.size());
      out.set.materials.emplace_back();
      out.origins.emplace_back();
      out.placements.emplace_back();
    }
    const std::size_t number = out.numbers.back();
    out.set.materials[number] = std::move(material);
    out.origins[number] = origin;
    out.placements[number] = placement;
  }
  return out;
}

} // namespace vexxed::glb
