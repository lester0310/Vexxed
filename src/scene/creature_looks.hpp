#pragma once

#include "scene/scene.hpp"

#include "creatures/creature.hpp"
#include "creatures/creature_settings.hpp"
#include "files/game_files.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace vexxed {

std::optional<CreatureSettings> ReadCreature(GameFiles* files, const LinkedLevel::Object& object,
                                             const LinkedLevel::Type& type, const Vector& scale,
                                             std::size_t bones, Scene& scene);
Vector ScaleAs(const LinkedLevel::Object& object, const LinkedLevel::Type& type);
void LoadCreatures(GameFiles& files, TextureCache& cache, const std::vector<std::vector<std::size_t>>& characters, Scene& scene);
bool TurnInto(Scene& scene, std::size_t number, const std::shared_ptr<const LinkedLevel::Type>& type, float yaw);
void ChangeCreatures(Scene& scene);
bool IsInView(const Matrix& view, const Vector& place, float radius, int fieldOfView);
void BringBackCreatures(Scene& scene, float passed);
void BendNeck(const Character& character, const Creature::NeckBend& bend, const Vector& from, const Matrix& parent,
              float passed, float& neck, Matrix& own);
void TurnHead(const Character& character, const Creature::HeadTurn& head, const Vector& from, const Matrix& parent,
              const std::function<Vector(const Vector&)>& turned, float passed, float& down, float& aside, Matrix& own);
void PoseCreatures(Scene& scene, float passed);
// Remembers the camera of this picture, for PoseCreatures. Call it when the projection is set for `view`.
void KeepDrawnCamera(Scene& scene, const Mtx view);

} // namespace vexxed
