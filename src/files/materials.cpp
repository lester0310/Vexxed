#include "materials.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace vexxed {

std::array<float, 2> MaterialSet::Layer::Move(float seconds) const {
  if (motion == Motion::None)
    return {moveU, 0};
  std::array<float, 2> move{};
  for (std::size_t i = 0; i < 2; ++i) {
    if (periods[i] == 0)
      continue;
    float part = std::fmod(seconds, std::fabs(periods[i])) / periods[i]; // from 0 to 1
    if (periods[i] < 0)
      part += 1;
    if (motion == Motion::Backward)
      part = 1 - part;
    else if (motion == Motion::ThereAndBack)
      part = 2 * std::min(part, 1 - part);
    else if (motion == Motion::Wave)
      part = (std::sin(part * 6.2831855f) + 1) / 2;
    move[i] = part * amplitude - offset;
  }
  move[0] += moveU;
  return move;
}

std::optional<std::size_t> MaterialSet::Material::MainPicture() const {
  for (std::size_t i = 0; i < layers.size(); ++i) {
    const std::uint32_t kind = layers[i].kind;
    if (layers[i].texture >= 0 && (kind == Layer::kPicture || kind == Layer::kPicture2 || kind == Layer::kShinyPicture || kind == Layer::kGlow || kind == Layer::kGlow2))
      return i;
  }
  return std::nullopt;
}

std::optional<std::size_t> MaterialSet::Material::Glow() const {
  for (std::size_t i = 0; i < layers.size(); ++i)
    if (layers[i].texture >= 0 && (layers[i].kind == Layer::kGlow || layers[i].kind == Layer::kGlow2))
      return i;
  return std::nullopt;
}

bool ReadMaterials(const std::vector<Part>& parts, MaterialSet& set) {
  const Part* group = FindPart(parts, 1, "MTRL");
  if (group == nullptr)
    return true;
  const int parent = static_cast<int>(group - parts.data());
  std::vector<MaterialSet::Layer> layers;
  std::vector<std::vector<MaterialSet::Layer>> stages;
  // The parts name each other by number, so read them in this order.
  const auto each = [&](std::string_view name, auto&& read) {
    return std::all_of(parts.begin(), parts.end(),
                       [&](const Part& part) { return part.parent != parent || part.name != name || read(part); });
  };
  return each("TXTR", [&](const Part& part) {
    set.textureNames.push_back(part.data ? NameOnDisc(part.data, part.size) : "");
    return true;
  }) && each("TXST", [&](const Part& part) {
    if (part.size < 44)
      return false;
    MaterialSet::Layer layer;
    layer.coordinates = Big32(part.data) == 1 ? 1 : 0;
    layer.texture = static_cast<std::int32_t>(Big32(part.data + 4));
    layer.opacity = BigFloat(part.data + 16);
    layer.kind = Big32(part.data + 20);
    layer.scaleU = BigFloat(part.data + 36);
    layer.scaleV = BigFloat(part.data + 40);
    if (part.size >= 80 && Big32(part.data + 44) == 1) {
      layer.motion = static_cast<MaterialSet::Layer::Motion>(Big32(part.data + 48));
      layer.periods = {BigFloat(part.data + 60), BigFloat(part.data + 64)};
      layer.amplitude = BigFloat(part.data + 72);
      layer.offset = BigFloat(part.data + 76);
      if (layer.motion > MaterialSet::Layer::Motion::Wave || !std::isfinite(layer.periods[0]) || !std::isfinite(layer.periods[1]) ||
          !std::isfinite(layer.amplitude) || !std::isfinite(layer.offset))
        return false;
    }
    layers.push_back(layer);
    return layer.texture >= -1 && layer.texture < static_cast<int>(set.textureNames.size()) &&
           std::isfinite(layer.opacity) && std::isfinite(layer.scaleU) && std::isfinite(layer.scaleV);
  }) && each("RNST", [&](const Part& part) {
    const std::size_t count = part.size >= 4 ? Big32(part.data) : 0;
    if (count > 4 || part.size < 4 + count * 4)
      return false;
    auto& stage = stages.emplace_back();
    for (std::size_t i = 0; i < count; ++i) {
      const std::size_t number = Big32(part.data + 4 + i * 4);
      if (number >= layers.size())
        return false;
      stage.push_back(layers[number]);
    }
    return true;
  }) && each("MTRL", [&](const Part& part) {
    if (part.size < 20 || Big32(part.data + 8) > 2 || Big32(part.data + 12) == 0 || Big32(part.data + 16) >= stages.size())
      return false;
    const std::uint32_t flags = Big32(part.data);
    const float rawOpacity = BigFloat(part.data + 4);
    const float opacity = std::isfinite(rawOpacity) ? std::clamp(rawOpacity, 0.0f, 1.0f) : 1.0f;
    set.materials.push_back({(flags & 1) != 0, static_cast<MaterialSet::Blending>(Big32(part.data + 8)),
                             stages[Big32(part.data + 16)], (flags & 128) != 0, (flags & 256) != 0, opacity});
    return true;
  });
}

bool CheckStrips(const std::vector<std::uint8_t>& commands, int vertexFormat, const std::size_t* limits, std::size_t lists) {
  constexpr std::uint8_t kNothing = 0;
  const auto strip = static_cast<std::uint8_t>(0x98 | vertexFormat), triangles = static_cast<std::uint8_t>(0x90 | vertexFormat);
  const std::size_t vertexSize = 2 * lists;
  for (std::size_t at = 0; at < commands.size();) {
    if (commands[at] == kNothing) {
      ++at;
      continue;
    }
    if ((commands[at] != strip && commands[at] != triangles) || commands.size() - at < 3)
      return false;
    const std::size_t count = Big16(&commands[at + 1]);
    at += 3;
    if (count > (commands.size() - at) / vertexSize)
      return false;
    for (std::size_t i = 0; i < count * lists; ++i, at += 2) {
      if (Big16(&commands[at]) >= limits[i % lists])
        return false;
    }
  }
  return true;
}

} // namespace vexxed
