// The particle effects of a scene with everything that is needed to draw them.
#pragma once

#include "files/texture.hpp"
#include "particles/hot_air.hpp"
#include "particles/particle_library.hpp"
#include "particles/particle_world.hpp"
#include "video/material.hpp"
#include "video/model.hpp"

#include <dolphin/mtx.h>

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {

class ParticleEffects {
public:
  // How the files of the game are read. Each returns nothing, and a message, if that is not possible.
  struct Files {
    ParticleLibrary::ReadFile read;
    std::function<std::optional<Texture>(const std::string& name, std::string& error)> texture;
    std::function<std::optional<PlacedModel>(const std::string& name, std::string& error)> model; // without places
  };

  // Like the functions of ParticleLibrary and ParticleWorld. Load also reads the textures and models. It must not be used
  // between the drawing and the end of a frame.
  std::size_t Load(const std::string& name, const Files& files, std::string& error);
  ParticleWorld::Handle Start(std::size_t effect, const Matrix& place, bool follows = false, ParticleWorld::FindPoint findPoint = {},
                              std::size_t owner = ParticleWorld::kNobody) {
    return m_world.Start(effect, place, follows, std::move(findPoint), owner);
  }
  ParticleWorld& World() { return m_world; }
  const ParticleWorld& World() const { return m_world; }
  const ParticleLibrary& Library() const { return m_library; }

  // The corners of the box in which the effect is during its first seconds. Nothing if it shows nothing.
  std::optional<std::pair<Vector, Vector>> FindBox(std::size_t effect) const;

  // `view`: a camera that has been set up. `passed`: seconds
  void Update(float passed, const Mtx view);
  // Everything else that can be seen must have been drawn before. `everything`: see DrawModels.
  void Draw(const Mtx view, float seconds, bool everything);

private:
  void DrawTrails(const Mtx view, bool everything);
  void DrawModels(const Mtx view, float seconds, bool everything);
  void DrawHotAir(std::span<const ParticleWorld::Quad> quads, const Mtx view);

  ParticleLibrary m_library;
  ParticleWorld m_world{m_library};
  std::vector<Texture> m_pictures; // as in the library
  std::map<std::uint32_t, ReadablePicture> m_readable; // of those that bend the picture
  std::vector<PlacedModel> m_models;
  Texture m_white = WhiteTexture();

public:
  ParticleEffects() = default;
  ParticleEffects(const ParticleEffects&) = delete; // m_world knows where m_library is
  ParticleEffects& operator=(const ParticleEffects&) = delete;
};

} // namespace vexxed
