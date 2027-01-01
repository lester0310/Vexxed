#include "scene/creature_things_part.hpp"

#include "animation/pose.hpp"
#include "collision/solid_model.hpp"
#include "files/character.hpp"
#include "files/model.hpp"
#include "player/find_water.hpp"
#include "player/vexx_modes.hpp"
#include "scene/assets.hpp"
#include "scene/characters.hpp"
#include "scene/creature_behavior.hpp"
#include "scene/creature_looks.hpp"
#include "scene/draw_scene.hpp"
#include "scene/game_values.hpp"
#include "scene/reactions_part.hpp"
#include "scene/small_game_part.hpp"
#include "scene/stage_part.hpp"
#include "scene/vexx_effects.hpp"
#include "scene/vexx_part.hpp"
#include "video/camera.hpp"
#include "video/material.hpp"
#include "video/picture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace vexxed {

vexxed::Prey VexxAsPrey(const vexxed::Vexx& vexx) {
  const bool isSneaking = vexx.action == vexxed::Vexx::Action::Move && vexx.averageSpeed < 2;
  // Each field by its name: a list in the order of the fields put the values into the wrong ones when fields were added in the middle.
  return {.position = vexx.position,
          .yaw = vexx.yaw,
          .canBeHurt = !vexx.SeemsHurt(),
          .isThere = !vexx.IsDying(),
          .isTarget = vexx.IsTarget(),
          .isInvincible = vexx.isInvincible,
          .passes = vexx.IsFlying(),
          .isInWater = vexx.IsUnderWater() || vexx.IsAtSurface(),
          .isSneaking = isSneaking,
          .isHanging = vexx.IsHanging(),
          .canBounce = vexx.IsFallingDown(),
          .isOnGround = vexx.onGround};
}

std::optional<vexxed::CreatureThings::Owner> FindOwner(const Scene& scene, std::size_t object) {
  if (!scene.creatures)
    return std::nullopt;
  const auto& shows = scene.creatures->shows;
  const auto show = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == object; });
  if (show == shows.end())
    return std::nullopt;
  const vexxed::Creature& creature = scene.creatures->all.Get(static_cast<std::size_t>(show - shows.begin()));
  if (creature.IsGone())
    return std::nullopt;
  return vexxed::CreatureThings::Owner{object, creature.Settings().species, creature.position, scene.reactions->Links().Get(object).IsDrawn(), creature.IsStriking()};
}

// It takes something into its hand, or spits it. `isThrown`: it throws what it holds.
void SpawnThing(Scene& scene, std::size_t object, const vexxed::LinkEvent& event, bool isThrown) {
  const auto owner = FindOwner(scene, object);
  if (!owner || !scene.vexx)
    return;
  const vexxed::Vector target = scene.vexx->play.Get().position;
  auto& things = *scene.creatures->things;
  if (isThrown)
    things.Throw(*owner, event, target);
  else
    things.Spawn(*owner, event, scene.reactions->PlaceOfHotPoint(object, event.hotPointName), target);
}

bool IsAttack(vexxed::Vexx::Action action) {
  using Action = vexxed::Vexx::Action;
  return (action >= Action::Slash1 && action <= Action::GroundBlast) || action == Action::Dive;
}

vexxed::AttackKind KindOfAttack(vexxed::Vexx::Action action) {
  using Action = vexxed::Vexx::Action;
  switch (action) {
  case Action::Slash1:
  case Action::Stab:
  case Action::LastStab: return vexxed::AttackKind::Slash1;
  case Action::Slash2: return vexxed::AttackKind::Slash2;
  case Action::Slash3: return vexxed::AttackKind::Slash3;
  case Action::Smash:
  case Action::ChargedSmash: return vexxed::AttackKind::Slam;
  case Action::Launch:
  case Action::Uppercut: return vexxed::AttackKind::Uppercut;
  case Action::FlareKick: return vexxed::AttackKind::Kick;
  case Action::GroundBlast: return vexxed::AttackKind::Pound;
  default: return vexxed::AttackKind::None;
  }
}

// The connection between the hot points of the first Sumo and of Vexx, whom he has picked up
void HoldInHands(Scene& scene, std::size_t creature) {
  constexpr float kReaches = 0.1f; // seconds, from his links
  const auto& sumo = scene.creatures->all.Get(creature);
  auto& play = scene.vexx->play;
  const vexxed::Matrix hands = scene.reactions->PlaceOfHotPoint(scene.creatures->shows[creature].object, "PickupPlayer");
  const vexxed::Vector place = play.Get().position;
  vexxed::Vector goal = {hands[0][3], hands[1][3], hands[2][3]};
  if (const auto head = scene.vexxEffects ? VexxHotPointPlace(scene, "stun_head") : std::nullopt)
    for (std::size_t i = 0; i < 3; ++i)
      goal[i] += place[i] - (*head)[i][3];
  const bool isNew = sumo.Mode() == vexxed::CreatureMode::PickUp && sumo.ModeTime() < kReaches;
  for (std::size_t i = 0; isNew && i < 3; ++i)
    goal[i] = place[i] + (goal[i] - place[i]) * (sumo.ModeTime() / kReaches);
  play.Face(sumo.yaw + 3.14159265f);
  play.HangAt(goal, sumo.ShowsPunch() ? vexxed::Vexx::Grip::Punched : vexxed::Vexx::Grip::PickedUp);
}

// What the creatures hold and throw. After PoseCreatures
void UpdateThings(Scene& scene, float passed) {
  auto& play = scene.vexx->play;
  const vexxed::Prey prey = VexxAsPrey(play.Get());
  for (const auto& hit : scene.creatures->things->Update(passed, *scene.reactions, scene.solids, &prey, [&](std::size_t object) { return FindOwner(scene, object); }))
    if (play.Get().CanBeHurt() && !play.Get().IsDying())
      play.Hurt(scene.vexx->settings, hit.source, hit.damage);
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  for (std::size_t i = 0; i < shows.size(); ++i) {
    if (all.Get(i).HasInHands())
      HoldInHands(scene, i);
    if (all.Get(i).IsSeizing()) { // it has him in its mouth, by the head
      constexpr float kHead = 0.45f;
      const vexxed::Matrix mouth = scene.reactions->PlaceOfHotPoint(shows[i].object, "Mouth");
      play.HangAt({mouth[0][3], mouth[1][3] - kHead, mouth[2][3]});
    }
    const bool isYabu = all.Get(i).IsYabu();
    if (all.Get(i).IsHolding() && !all.Get(i).IsGone() && (!isYabu || all.Get(i).Mode() == vexxed::CreatureMode::Inhibit))
      things->Strike(shows[i].object, *scene.reactions, {}, play.Get().position, passed);
    if (constexpr float kFirst = 0.833f; isYabu && all.Get(i).Mode() == vexxed::CreatureMode::Scream && all.Get(i).ClipTime() > kFirst)
      things->Strike(shows[i].object, *scene.reactions, shows[i].object, {}, passed, true);
    if (const std::size_t other = all.PartnerOf(i); other != vexxed::Creatures::kNone)
      things->Strike(shows[i].object, *scene.reactions, shows[other].object, {}, passed);
  }
}

// CPlayerAttack::ApplyCreatureAttack: he is hurt, and the links of the creature make the sparks for that.
void HurtByCreature(Scene& scene, std::size_t object, float damage, const std::optional<vexxed::Vector>& thrown) {
  auto& play = scene.vexx->play;
  const float before = play.Get().health;
  play.Hurt(scene.vexx->settings, scene.reactions->Links().Get(object).position, damage, thrown);
  const auto& self = scene.links->objects[object];
  TellVexxDamage(scene, self.kinds.value_or(self.type ? self.type->kinds : 0));
  vexxed::LinkTrigger trigger;
  trigger.kind = vexxed::CauseKind::HitByCreature;
  trigger.other = vexxed::LevelLinks::OtherOf(scene.vexxEffects->object);
  constexpr std::uint32_t kDamage = 1, kNoDamage = 2;
  trigger.bits = play.Get().health < before ? kDamage : kNoDamage;
  trigger.number = 1; // CPlayerAttack::kDefaultAttack
  scene.reactions->Tell(object, trigger);
}

void StrikeVexx(Scene& scene, std::size_t object, const vexxed::LinkEvent& event, const vexxed::Matrix& place) {
  if (!scene.creatures || !scene.vexx)
    return;
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  const auto show = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == object; });
  if (show == shows.end())
    return;
  const auto creature = static_cast<std::size_t>(show - shows.begin());
  const bool isDamage = event.kind == vexxed::EventKind::Damage;
  const float damage = static_cast<float>(event.parameters.Number(isDamage ? "damage" : "d"));
  const float radius = static_cast<float>(event.parameters.Number(isDamage ? "radius" : "radi"));
  if (isDamage && damage > 0 && radius > 0 && scene.reactions)
    scene.reactions->DamageInRadius({place[0][3], place[1][3], place[2][3]}, radius, damage, object);
  const auto& vexx = scene.vexx->play.Get();
  constexpr float kBody = 0.3f, kHalf = 0.3f; // he is as high as three balls
  vexxed::Vector way = vexxed::vector_math::operator-(vexx.position, {place[0][3], place[1][3], place[2][3]});
  way[1] = std::max(std::fabs(way[1]) - kHalf, 0.0f);
  if (damage <= 0 || all.Get(creature).IsHarmless() || (scene.reactions && !scene.reactions->Links().Harms(object)) || !vexx.CanBeHurt() || vexxed::vector_math::Length(way) > radius + kBody)
    return;
  const auto& settings = all.Get(creature).Settings();
  std::optional<vexxed::Vector> thrown;
  if (settings.throwsBack != 0 || settings.throwsUp != 0) {
    const vexxed::Vector from = all.Get(creature).position;
    const float x = vexx.position[0] - from[0], z = vexx.position[2] - from[2], length = std::max(std::hypot(x, z), 0.01f);
    thrown = vexxed::Vector{x / length * settings.throwsBack, settings.throwsUp, z / length * settings.throwsBack};
  }
  HurtByCreature(scene, object, damage, thrown);
  all.HasHit(creature);
}

} // namespace vexxed
