#pragma once

#include "scene/game_values.hpp"
#include "scene/scene.hpp"

#include "files/game_files.hpp"
#include "files/links.hpp"
#include "game/level_links.hpp"

#include <dolphin/mtx.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

LevelLinks::Output::Stuns CountStuns(const Scene& scene, std::size_t object);
std::size_t FindObject(const LinkedLevel& level, std::string_view name);
void SetSumoBody(Scene& scene, bool isSolid);
void HandleCamera(Scene& scene, std::size_t object, const LinkEvent& event);
void SetVexx(Scene& scene, const LinkParameters& parameters);
void ShowExpression(Scene& scene, std::size_t object, const LinkParameters& values);
void ChangeFeatures(Scene& scene, std::uint32_t actions);
void PrepareCamera(Scene& scene);
std::string PerformanceName(const LinkParameters& parameters);
void LoadPerformances(GameFiles& files, Scene& scene);
void Perform(Scene& scene, const LinkParameters& parameters);
void LoadReactions(GameFiles& files, TextureCache& cache, const std::vector<std::vector<std::size_t>>& objects,
                   const std::vector<std::vector<std::size_t>>& characters, const std::vector<PlacedSolid>& solids,
                   const LevelLinks::SavedValues& saved, Scene& scene);
void UpdateReactions(Scene& scene, float passed, const Mtx& view);

} // namespace vexxed
