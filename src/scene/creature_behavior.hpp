#pragma once

#include "scene/scene.hpp"

#include "creatures/creature.hpp"
#include "creatures/creatures.hpp"

#include <cstddef>
#include <optional>
#include <string>

namespace vexxed {

inline constexpr char kMonsterYabu[] = "Bosses: MonsterYabu";
inline constexpr char kSecondYabu[] = "Bosses: NormalYabu2";

void TellAboutHit(Scene& scene, std::size_t object, const Creatures::Event& event);
void PrepareYabu(Scene& scene, std::size_t creature);
void PrepareMummy(Scene& scene, Scene::Creatures::Show& show, std::size_t creature);
void ShowBall(Scene& scene, const Scene::Creatures::Show& show, const Creature& mummy);
std::optional<std::size_t> BringToLife(Scene& scene, std::size_t object, const Vector& place, float yaw);
void SummonWraith(Scene& scene, const Creatures::Event& event);
void BringGoo(Scene& scene, const std::string& file, const Vector& place, float yaw, Creatures::Brood brood);
void BearGoo(Scene& scene);
void UpdateGenerators(Scene& scene, float passed);
void ShowMonster(Scene& scene, std::size_t yabu, const Vector& place);
void SpitFire(Scene& scene, const Creatures::Event& event);
void CarryBurden(Scene& scene, float passed);
void BlastGround(Scene& scene, float passed);
void UpdateCreatures(Scene& scene, float passed, bool isJumpHeld);

} // namespace vexxed
