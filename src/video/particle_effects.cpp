#include "particle_effects.hpp"

#include "video/fog.hpp"
#include "video/material.hpp"
#include "video/picture.hpp"
#include "video/picture_effects.hpp"

#include <dolphin/gx.h>

#include <algorithm>
#include <cstdio>
#include <span>

namespace vexxed {
namespace {

using Quad = ParticleWorld::Quad;
constexpr std::size_t kMost = 16000; // in one drawing command: GXBegin counts the corners with 16 bits

// Follows quad_renderer.cpp of Vexx Decompiled: the depth is compared but not changed, both sides are seen, and there is no light.
void SetUpParticles(const Mtx view) {
  GXLoadPosMtxImm(view, GX_PNMTX0);
  GXSetCurrentMtx(GX_PNMTX0);
  GXSetNumChans(1);
  GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  GXSetNumTexGens(1);
  GXSetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
  GXSetNumTevStages(1);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
  GXSetTevOp(GX_TEVSTAGE0, GX_MODULATE);
  GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
  GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
  GXSetCullMode(GX_CULL_NONE);
  GXClearVtxDesc();
  GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
  GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
  GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
}

void SetBlend(Particle::Blend blend) {
  if (blend == Particle::Blend::Subtract)
    GXSetBlendMode(GX_BM_SUBTRACT, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
  else // the original does not know the other two, and no file uses them
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, blend == Particle::Blend::Add ? GX_BL_ONE : GX_BL_INVSRCALPHA, GX_LO_CLEAR);
}

void SetBlend(TrailSettings::Blend blend) {
  using Blend = TrailSettings::Blend;
  SetBlend(blend == Blend::Subtract ? Particle::Blend::Subtract : blend == Blend::Add ? Particle::Blend::Add : Particle::Blend::Normal);
}

void DrawQuads(std::span<const ParticleWorld::TrailQuad> quads) {
  GXBegin(GX_QUADS, GX_VTXFMT0, static_cast<u16>(quads.size() * 4));
  for (const auto& one : quads) {
    for (const Trail::Quad::Corner& corner : one.quad.corners) {
      GXPosition3f32(corner.place[0], corner.place[1], corner.place[2]);
      GXColor4u8(corner.color[0], corner.color[1], corner.color[2], corner.color[3]);
      GXTexCoord2f32(corner.x, corner.y);
    }
  }
  GXEnd();
}

void DrawQuads(std::span<const Quad> quads) {
  GXBegin(GX_QUADS, GX_VTXFMT0, static_cast<u16>(quads.size() * 4));
  for (const Quad& quad : quads) {
    const std::array<std::array<float, 2>, 4> spots = {{{quad.left, quad.bottom}, {quad.right, quad.bottom}, {quad.right, quad.top}, {quad.left, quad.top}}};
    for (std::size_t i = 0; i < 4; ++i) {
      GXPosition3f32(quad.corners[i][0], quad.corners[i][1], quad.corners[i][2]);
      GXColor4u8(quad.color[0], quad.color[1], quad.color[2], quad.color[3]);
      GXTexCoord2f32(spots[i][0], spots[i][1]);
    }
  }
  GXEnd();
}

} // namespace

std::size_t ParticleEffects::Load(const std::string& name, const Files& files, std::string& error) {
  const std::size_t effect = m_library.Load(name, files.read, error);
  std::string problem;
  while (m_pictures.size() < m_library.Pictures().size()) {
    const std::string& picture = m_library.Pictures()[m_pictures.size()];
    auto texture = files.texture(picture, problem);
    if (!texture)
      std::fprintf(stderr, "WARNING: The particle %s is drawn white: %s\n", picture.c_str(), problem.c_str());
    m_pictures.push_back(texture ? std::move(*texture) : WhiteTexture());
  }
  while (m_models.size() < m_library.Models().size()) {
    const std::string& file = m_library.Models()[m_models.size()];
    auto model = files.model(file, problem);
    if (!model)
      std::fprintf(stderr, "WARNING: The particle %s is missing: %s\n", file.c_str(), problem.c_str());
    m_models.push_back(model ? std::move(*model) : PlacedModel{});
  }
  return effect;
}

std::optional<std::pair<Vector, Vector>> ParticleEffects::FindBox(std::size_t effect) const {
  ParticleWorld world(m_library);
  ParticleWorld::Camera camera;
  camera.position = {0, 2, 10};
  camera.view[1][3] = -2;
  camera.view[2][3] = -10;
  world.Start(effect, kNoChange);
  std::optional<std::pair<Vector, Vector>> box;
  const auto add = [&box](const Vector& place) {
    if (!box)
      box.emplace(place, place);
    for (std::size_t i = 0; i < 3; ++i) {
      box->first[i] = std::min(box->first[i], place[i]);
      box->second[i] = std::max(box->second[i], place[i]);
    }
  };
  for (int frame = 0; frame < 120; ++frame) {
    world.Update(1 / 30.0f, camera);
    for (const Quad& quad : world.Quads())
      std::for_each(quad.corners.begin(), quad.corners.end(), add);
    for (const auto& trail : world.TrailQuads()) {
      for (const auto& corner : trail.quad.corners)
        add(corner.place);
    }
    for (const auto& model : world.Models())
      add({model.place[0][3], model.place[1][3], model.place[2][3]});
  }
  return box;
}

void ParticleEffects::Update(float passed, const Mtx view) {
  ParticleWorld::Camera camera;
  std::array<f32, 7> projection; // its kind, then the numbers of the camera that has been set up
  GXGetProjectionv(projection.data());
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(view[row], 4, camera.view[row].data());
  // The way back: the camera only turns and moves.
  for (std::size_t i = 0; i < 3; ++i)
    camera.position[i] = -(view[0][i] * view[0][3] + view[1][i] * view[1][3] + view[2][i] * view[2][3]);
  camera.area = ViewArea(projection[1], projection[2], projection[3], projection[4], camera.view);
  // Only the start at a later moment is longer than one frame.
  constexpr float kLongest = 0.1f, kStep = 1 / 60.0f;
  if (passed > kLongest) {
    for (; passed > kStep; passed -= kStep)
      m_world.Update(kStep, camera);
  }
  m_world.Update(passed, camera);
}

void ParticleEffects::Draw(const Mtx view, float seconds, bool everything) {
  const std::span<const Quad> all = m_world.Quads();
  const auto bending = std::find_if(all.begin(), all.end(), [](const Quad& quad) { return quad.bends; });
  const auto quads = all.first(static_cast<std::size_t>(bending - all.begin()));
  if (!quads.empty() || (everything && !m_pictures.empty()))
    SetUpParticles(view);
  if (everything) { // each picture and each way of mixing once, without a visible result
    for (std::size_t i = 0; i < std::max<std::size_t>(m_pictures.size(), m_pictures.empty() ? 0 : 3); ++i) {
      SetBlend(static_cast<Particle::Blend>(i % 3));
      UseTexture(m_pictures[i % m_pictures.size()], 0, false);
      const Quad nothing{};
      DrawQuads(std::span(&nothing, 1));
    }
  }
  for (std::size_t first = 0, end = 0; first < quads.size(); first = end) {
    for (end = first + 1; end < quads.size() && end - first < kMost && quads[end].picture == quads[first].picture && quads[end].blend == quads[first].blend;)
      ++end;
    SetBlend(quads[first].blend);
    UseFog(quads[first].blend == Particle::Blend::Normal ? FogUse::Usual : FogUse::Black);
    UseTexture(m_pictures[quads[first].picture], 0, false);
    DrawQuads(quads.subspan(first, end - first));
  }
  DrawTrails(view, everything);
  DrawModels(view, seconds, everything);
  DrawHotAir(all.subspan(quads.size()), view);
}

void ParticleEffects::DrawModels(const Mtx view, float seconds, bool everything) {
  if (m_models.empty())
    return;
  for (PlacedModel& model : m_models) {
    model.places.clear();
    model.opacities.clear();
  }
  for (const auto& [model, place, opacity] : m_world.Models()) {
    m_models[model].places.push_back(place);
    m_models[model].opacities.push_back(opacity);
  }
  vexxed::DrawModels(m_models, {}, view, seconds, everything);
}

void ParticleEffects::DrawHotAir(std::span<const Quad> quads, const Mtx view) {
  if (quads.empty())
    return;
  std::vector<const ReadablePicture*> pictures;
  for (const Quad& quad : quads)
    pictures.push_back(&m_readable.try_emplace(quad.picture, m_pictures[quad.picture]).first->second);
  std::array<f32, 7> before; // the kind of the projection, then its numbers
  GXGetProjectionv(before.data());
  HotAir::Projection projection;
  std::copy_n(before.begin() + 1, projection.size(), projection.begin());
  Matrix camera;
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(view[row], 4, camera[row].data());
  const auto grids = HotAir::Bend(quads, pictures, camera, projection);
  if (grids.empty())
    return;

  UseFinishedPicture({1, 1, 1}, 255); // the fog is in it already
  UseFog(FogUse::None);
  const Mtx44 same = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
  GXSetProjection(same, GX_ORTHOGRAPHIC);
  GXSetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
  GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
  constexpr std::size_t kSide = HotAir::kCells + 1;
  for (const HotAir::Grid& grid : grids) {
    GXBegin(GX_QUADS, GX_VTXFMT0, HotAir::kCells * HotAir::kCells * 4);
    for (std::size_t i = 0; i < HotAir::kCells * HotAir::kCells; ++i) {
      const std::size_t first = i / HotAir::kCells * kSide + i % HotAir::kCells;
      for (const std::size_t at : {first, first + 1, first + kSide + 1, first + kSide}) {
        GXPosition3f32(grid[at].x, grid[at].y, grid[at].depth);
        GXTexCoord2f32(grid[at].right, grid[at].down);
      }
    }
    GXEnd();
  }
  GXSetProjectionv(before.data());
}

void ParticleEffects::DrawTrails(const Mtx view, bool everything) {
  const auto& quads = m_world.TrailQuads();
  if (quads.empty() && !(everything && !m_library.Trails().empty()))
    return;
  SetUpParticles(view);
  UseFog(FogUse::Black); // whatever their blending, as in SwooshRender.cpp
  const auto use = [&](std::size_t picture, TrailSettings::Blend blend) {
    SetBlend(blend);
    UseTexture(picture == ParticleLibrary::kNone ? m_white : m_pictures[picture], 0, true);
  };
  if (everything) {
    for (const auto& trail : m_library.Trails()) {
      use(trail.firstPicture, trail.settings.blend);
      const ParticleWorld::TrailQuad nothing{};
      DrawQuads(std::span(&nothing, 1));
    }
  }
  for (std::size_t first = 0, end = 0; first < quads.size(); first = end) {
    for (end = first + 1; end < quads.size() && end - first < kMost && quads[end].picture == quads[first].picture && quads[end].blend == quads[first].blend;)
      ++end;
    use(quads[first].picture, quads[first].blend);
    DrawQuads(std::span(quads).subspan(first, end - first));
  }
}

} // namespace vexxed
