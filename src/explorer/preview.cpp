#include "preview.hpp"

#include "scene/assets.hpp"
#include "tools/triangles.hpp"
#include "video/material.hpp"

#include <cmath>
#include <utility>

namespace vexxed::explorer {
namespace {

template <std::size_t N>
void AddStrips(Preview& out, const std::vector<std::uint8_t>& commands, std::size_t first) {
  for (const auto& triangle : ReadTriangles<std::array<std::uint16_t, N>>(commands))
    out.triangles.push_back({first + triangle[0][0], first + triangle[1][0], first + triangle[2][0]});
}

void AddFixed(Preview& out, const Model& model) {
  std::vector<std::size_t> offsets;
  for (const auto& vertices : model.vertices) {
    offsets.push_back(out.positions.size());
    for (std::size_t i = 0; i < vertices.Count(); ++i)
      out.positions.push_back(vertices.Position(i));
  }
  for (const auto& strips : model.strips)
    AddStrips<5>(out, strips.commands, offsets[strips.vertices]);
  for (const auto& triangle : model.triangles) {
    const auto first = out.positions.size();
    for (const auto& corner : triangle.corners)
      out.positions.push_back(corner.position);
    out.triangles.push_back({first, first + 1, first + 2});
  }
}

} // namespace

void Preview::ShowTextures(bool show) {
  if (m_textured == show || (!model && !character))
    return;
  auto& materials = model ? model->materials : character->materials;
  // Keep the original layers intact. Replacing every picture with white would also add white reflections.
  if (m_alternate.empty()) {
    m_alternate.resize(materials.size());
    for (std::size_t i = 0; i < materials.size(); ++i)
      m_alternate[i].twoSided = materials[i].twoSided;
  }
  materials.swap(m_alternate);
  m_textured = show;
}

Preview Preview::Read(GameFiles& files, const std::string& path, std::stop_token stop) {
  Preview out;
  const auto data = files.Read(path, out.error);
  if (!data || stop.stop_requested())
    return out;
  if (path.ends_with(".atf")) {
    out.character = Character::Parse(*data, out.error);
    if (!out.character)
      return out;
    if (ExpressionTargets::HasTargets(*data)) {
      std::string targetError;
      out.targets = ExpressionTargets::Parse(*data, targetError);
      if (!out.targets && !targetError.empty())
        out.warning = "Facial expressions unavailable: " + targetError;
    }
    for (const auto& vertex : out.character->vertices)
      out.positions.push_back(vertex.position);
    for (const auto& piece : out.character->pieces)
      AddStrips<3>(out, piece.commands, 0);
  } else {
    out.model = Model::Parse(*data, out.error);
    if (!out.model)
      return out;
    AddFixed(out, *out.model);
  }
  for (const auto& point : out.positions)
    for (const float n : point)
      if (!std::isfinite(n)) {
        out.error = "This model has an invalid vertex position.";
        return out;
      }
  for (const auto& name : out.model ? out.model->textureNames : out.character->textureNames) {
    if (stop.stop_requested())
      return {};
    std::string error;
    auto film = LoadFilm(files, name, error);
    if (!film) {
      if (!out.warning.empty())
        out.warning += "\n";
      out.warning += name + " is shown in white. " + error;
      film = Film{{WhiteTexture()}, 0};
    }
    out.textures.push_back(std::move(*film));
  }
  return out;
}

Clip Clip::Read(GameFiles& files, const std::string& model, const std::string& animation,
                const ExpressionTargets* targets, const ExpressionNames& expressions, std::stop_token stop) {
  Clip out{model, animation, {}, {}, std::nullopt, {}};
  const auto data = files.Read(animation, out.error);
  if (!data || stop.stop_requested())
    return out;
  out.animation = Animation::Parse(*data, out.error);
  if (!out.animation || stop.stop_requested())
    return out;
  if (targets && !expressions.IsEmpty()) {
    const auto read = [&](const std::string& name, std::string& error) {
      return stop.stop_requested() ? std::nullopt : files.Read(name, error);
    };
    const auto warn = [&](const std::string& message) {
      if (!out.warning.empty())
        out.warning += "\n";
      out.warning += message;
    };
    out.face = FaceClip::Load(expressions, *targets, read, warn);
  }
  return out;
}

} // namespace vexxed::explorer
