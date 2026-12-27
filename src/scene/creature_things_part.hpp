#pragma once

#include "scene/scene.hpp"

#include "creatures/creature.hpp"
#include "files/links.hpp"
#include "player/vexx.hpp"
#include "video/creature_things.hpp"

#include <cstddef>
#include <optional>

namespace vexxed {

Prey VexxAsPrey(const Vexx& vexx);
std::optional<CreatureThings::Owner> FindOwner(const Scene& scene, std::size_t object);
void SpawnThing(Scene& scene, std::size_t object, const LinkEvent& event, bool isThrown);
bool IsAttack(Vexx::Action action);
AttackKind KindOfAttack(Vexx::Action action);
void HoldInHands(Scene& scene, std::size_t creature);
void UpdateThings(Scene& scene, float passed);
void HurtByCreature(Scene& scene, std::size_t object, float damage, const std::optional<Vector>& thrown);
void StrikeVexx(Scene& scene, std::size_t object, const LinkEvent& event, const Matrix& place);

} // namespace vexxed
