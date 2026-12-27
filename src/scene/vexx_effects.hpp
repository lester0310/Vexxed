#pragma once

#include "scene/scene.hpp"

#include "files/game_files.hpp"
#include "game/link_runner.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace vexxed {

extern const std::string kBlastShot;
inline constexpr const char* kBlastEffects[] = {
    "data\\particle\\jinx\\ground_blast\\ekhitground.eff",
    "data\\particle\\jinx\\ground_blast\\poof_out_blast.eff",
};

void LoadVexxEffects(GameFiles& files, TextureCache& cache, Scene& scene);
void StrikeAll(Scene& scene, const Blow& blow);
void UpdateVexxEffects(Scene& scene, float passed);
std::optional<Matrix> VexxHotPointPlace(const Scene& scene, std::string_view name);

} // namespace vexxed
