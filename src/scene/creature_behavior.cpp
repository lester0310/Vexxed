#include "scene/creature_behavior.hpp"

#include "animation/pose.hpp"
#include "collision/solid_model.hpp"
#include "files/character.hpp"
#include "files/model.hpp"
#include "player/find_water.hpp"
#include "player/vexx_modes.hpp"
#include "scene/assets.hpp"
#include "scene/characters.hpp"
#include "scene/creature_looks.hpp"
#include "scene/creature_things_part.hpp"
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

void TellAboutHit(Scene& scene, std::size_t object, const vexxed::Creatures::Event& event) {
  vexxed::LinkTrigger trigger;
  trigger.other = vexxed::LevelLinks::OtherOf(object);
  trigger.number = static_cast<int>(event.attack);
  const float health = scene.creatures->all.Get(event.creature).health;
  trigger.kind = vexxed::CauseKind::HitByVexx;
  constexpr std::uint32_t kDamage = 1, kNoDamage = 2, kCreature = 4;
  trigger.bits = (event.amount > 0 ? kDamage : kNoDamage) | kCreature;
  scene.reactions->Tell(scene.vexxEffects->object, trigger); // CPlayerAttack tells both: the sparks, the sound and the power are his links
  trigger.other = vexxed::LevelLinks::OtherOf(scene.vexxEffects->object);
  scene.reactions->Tell(object, trigger);
  if (event.amount > 0 && health > 0 && event.attack == vexxed::AttackKind::Slash1) // CPlayerObject::HandleCreatureAttacked
    scene.vexx->play.HasStruck(scene.creatures->all.Get(event.creature).position);
  // What feels nothing throws him back. The ground blast and the kick in the air do not have the setting `pbb` for that.
  if (event.amount <= 0 && health > 0 && event.attack != vexxed::AttackKind::Pound && event.attack != vexxed::AttackKind::Kick)
    scene.vexx->play.BounceBack(scene.creatures->all.Get(event.creature).position);
  if (event.amount > 0) {
    trigger.kind = vexxed::CauseKind::Damaged;
    trigger.health = health;
    scene.reactions->Tell(object, trigger);
  }
}

// Yabu knows his places from the start, and the monster that he becomes is not there yet.
void PrepareYabu(Scene& scene, std::size_t creature) {
  auto& all = scene.creatures->all;
  const auto find = [&](const std::string& name) {
    std::array<vexxed::Vector, vexxed::Creature::kYabuPoints> points{};
    for (std::size_t i = 0; i < points.size(); ++i)
      if (const std::size_t point = FindObject(*scene.links, name + std::to_string(i + 1)); point != vexxed::LinkedLevel::kNone)
        points[i] = scene.links->objects[point].position;
    return points;
  };
  if (const std::size_t citadel = FindObject(*scene.links, "CitadelBounds"); citadel != vexxed::LinkedLevel::kNone)
    all.SetRing(creature, {scene.links->objects[citadel].position, scene.links->objects[citadel].scale[0] / 2});
  all.SetPoints(creature, find("ReappearPoint"));
  if (all.Get(creature).IsLastYabu())
    return all.SetPillars(creature, find("PillarPoint"));
  for (std::size_t i = 0; i < scene.links->objects.size(); ++i)
    if (const std::string& code = scene.links->objects[i].type->code; code == kMonsterYabu || code == kSecondYabu)
      scene.reactions->Conceal(i, true);
}

// The Mummy knows its arena, and its ball waits with it.
void PrepareMummy(Scene& scene, Scene::Creatures::Show& show, std::size_t creature) {
  const auto& links = *scene.links;
  if (const std::size_t arena = FindObject(links, "ArenaBounds"); arena != vexxed::LinkedLevel::kNone)
    scene.creatures->all.SetRing(creature, {links.objects[arena].position, links.objects[arena].scale[0] / 2});
  show.ball = scene.reactions->Spawn(std::string(vexxed::Creature::kBallFile), show.position);
}

// Its ball is seen only while it rolls, and a mark on the ground where it will land.
void ShowBall(Scene& scene, const Scene::Creatures::Show& show, const vexxed::Creature& mummy) {
  constexpr float kDegrees = 180 / 3.14159265f;
  auto& reactions = *scene.reactions;
  const auto ball = mummy.Ball();
  const vexxed::Vector place = ball ? ball->place : mummy.position;
  reactions.MoveCreature(show.ball, place, {ball ? ball->angle * kDegrees : 0, mummy.yaw * kDegrees, 0}, 1, !ball);
  if (const std::size_t cursor = reactions.Links().SpawnedBy(show.ball); cursor != vexxed::LinkedLevel::kNone)
    reactions.MoveCreature(cursor, mummy.Cursor().value_or(place), {}, 1, !mummy.Cursor());
}

// This spare has just appeared here, and begins to live if it is a creature. Returns its number in `creatures`, or nothing.
std::optional<std::size_t> BringToLife(Scene& scene, std::size_t object, const vexxed::Vector& place, float yaw) {
  if (!scene.creatures)
    return std::nullopt;
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  const auto show = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == object; });
  if (show == shows.end())
    return std::nullopt;
  const auto number = static_cast<std::size_t>(show - shows.begin());
  all.Replace(number, vexxed::CreatureSettings(all.Get(number).Settings()), place, yaw);
  scene.movements[show->character].bones.clear();
  *show = {object, show->character, nullptr, {}, 0, {}, {}, 0, place, std::nullopt, 0};
  return number;
}

void SummonWraith(Scene& scene, const vexxed::Creatures::Event& event) {
  const std::size_t object = scene.reactions->Spawn(std::string(event.name), event.push);
  if (const auto wraith = BringToLife(scene, object, event.push, event.amount))
    scene.creatures->all.Serve(*wraith, event.creature);
}

// A small Goo Beast, or a big one in its place
void BringGoo(Scene& scene, const std::string& file, const vexxed::Vector& place, float yaw, vexxed::Creatures::Brood brood) {
  auto& all = scene.creatures->all;
  if (const auto goo = BringToLife(scene, scene.reactions->Spawn(file, place), place, yaw))
    all.Raise(*goo, brood);
  else
    all.Lose(brood);
}

// The drops that have fallen to the ground: each looks where it flew.
void BearGoo(Scene& scene) {
  for (const auto& [owner, file, place] : std::exchange(scene.births, {})) {
    const auto& shows = scene.creatures->shows;
    const auto mother = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == owner; });
    if (mother == shows.end())
      continue;
    const auto number = static_cast<std::size_t>(mother - shows.begin());
    const vexxed::Vector from = scene.creatures->all.Get(number).position;
    BringGoo(scene, file, place, std::atan2(from[0] - place[0], from[2] - place[2]), scene.creatures->all.TakeUnborn(number));
  }
}

// CGenerator::Generate
void UpdateGenerators(Scene& scene, float passed) {
  if (!scene.generators || !scene.vexx)
    return;
  const vexxed::Matrix view = scene.vexx->play.View();
  const auto eye = vexxed::Invert(view).value_or(vexxed::kNoChange);
  const vexxed::Generators::Camera camera{{eye[0][3], eye[1][3], eye[2][3]}, [&](const vexxed::Vector& place, float radius) { return IsInView(view, place, radius, scene.Graphics().fieldOfView); }};
  auto& reactions = *scene.reactions;
  if (scene.creatures) // the spares that the night has changed are again as they were, or they would not be found
    for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i) {
      const std::size_t object = scene.creatures->shows[i].object;
      const auto& self = scene.links->objects[object];
      if (self.isSpare && self.spareType && self.type != self.spareType && reactions.Links().Get(object).isRemoved)
        TurnInto(scene, i, self.spareType, 0);
    }
  scene.generators->Update(passed, reactions.Links(), scene.vexx->play.Get().position, camera, [&](std::size_t generator, const std::string& file, const vexxed::Vector& place) {
    const std::size_t object = reactions.Spawn(file, place);
    if (object == vexxed::LinkedLevel::kNone)
      return object;
    // It does not come back after its death. At night it would begin again where it was made.
    scene.links->objects[object].position = place;
    if (const auto creature = BringToLife(scene, object, place, 0))
      scene.creatures->all.LetDieForever(*creature);
    vexxed::LinkTrigger spawned;
    spawned.kind = vexxed::CauseKind::Spawned;
    spawned.other = vexxed::LevelLinks::OtherOf(generator);
    reactions.Tell(generator, spawned);
    return object;
  });
}

// TransformIntoMonsterYabu
void ShowMonster(Scene& scene, std::size_t yabu, const vexxed::Vector& place) {
  constexpr float kHeight = 2.75f, kDegrees = 180 / 3.14159265f;
  const auto& objects = scene.links->objects;
  const auto monster = std::find_if(objects.begin(), objects.end(), [](const auto& object) { return object.type->code == kMonsterYabu; });
  if (monster == objects.end())
    return;
  const auto number = static_cast<std::size_t>(monster - objects.begin());
  const vexxed::Vector out = {place[0], place[1] + kHeight, place[2]};
  scene.reactions->Conceal(number, false);
  const float yaw = std::atan2(out[0], out[2]); // to the middle
  scene.reactions->MoveCreature(number, out, {0, yaw * kDegrees, 0}, 1, false);
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (shows[i].object == number) {
      all.Replace(i, vexxed::CreatureSettings(all.Get(i).Settings()), out, yaw);
      all.SetRing(i, all.Get(yabu).PlaceToFight());
      shows[i].position = out;
    }
}

// The message LaunchFireball: it reaches the place in 0.22 seconds.
void SpitFire(Scene& scene, const vexxed::Creatures::Event& event) {
  using namespace vexxed::vector_math;
  constexpr float kFlight = 0.22f, kAbove = 1;
  const vexxed::Creature& monster = scene.creatures->all.Get(event.creature);
  const vexxed::Matrix mouth = scene.reactions->PlaceOfHotPoint(scene.creatures->shows[event.creature].object, "inhale");
  const vexxed::Vector from = {mouth[0][3], mouth[1][3], mouth[2][3]};
  const vexxed::Vector to = {event.push[0], monster.PlaceToFight().middle[1] + kAbove, event.push[2]};
  scene.reactions->Spawn(std::string(vexxed::Creature::kFireballFile), from, (to - from) * (1 / kFlight));
}

// What Vexx carries goes with his hands. See src/game/carried_things.cpp
void CarryBurden(Scene& scene, float passed) {
  if (!scene.reactions)
    return;
  auto& play = scene.vexx->play;
  const vexxed::Vexx& vexx = play.Get();
  if (!vexx.Carries())
    return scene.reactions->DropBurden(vexx.position, vexx.yaw, vexx.Threw());
  if (!scene.reactions->Links().HasBurden())
    return play.LoseBurden();
  const bool isLifting = vexx.action == vexxed::Vexx::Action::Lift;
  scene.reactions->MoveBurden(vexx.position, vexx.yaw, vexx.ActionTime(), isLifting ? std::nullopt : VexxHotPointPlace(scene, "CarryingObject"), passed);
}

// The shot of the ground blast: what its particle does when it hits something
void BlastGround(Scene& scene, float passed) {
  std::vector<vexxed::GroundBlast::Target> targets;
  if (scene.creatures)
    for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i)
      if (const vexxed::Creature& creature = scene.creatures->all.Get(i);
          !creature.IsHarmless() && !creature.IsHidden() && scene.reactions->Links().Get(scene.creatures->shows[i].object).IsActive())
        targets.push_back({creature.Middle(), creature.Settings().radius});
  auto& effects = *scene.vexxEffects;
  const auto place = effects.blast.Update(passed, scene.solids, targets);
  if (!place)
    return;
  vexxed::Blow blow;
  blow.kind = vexxed::AttackKind::Pound;
  blow.way = vexxed::Blow::Way::FromPoint;
  blow.damage = vexxed::GroundBlast::kDamage;
  blow.radius = vexxed::GroundBlast::kRadius;
  blow.back = vexxed::GroundBlast::kBack;
  blow.up = vexxed::GroundBlast::kUp;
  blow.from = blow.to = *place;
  blow.number = effects.attack;
  StrikeAll(scene, blow);
  vexxed::Matrix there = vexxed::kNoChange;
  for (std::size_t axis = 0; axis < 3; ++axis)
    there[axis][3] = (*place)[axis];
  for (const char* const file : kBlastEffects)
    if (const auto found = effects.numbers.find(vexxed::CleanFileName(file)); found != effects.numbers.end() && found->second != vexxed::ParticleLibrary::kNone)
      scene.effects->Start(found->second, there);
}

// `passed`: seconds since the last frame. After MoveVexx
void UpdateCreatures(Scene& scene, float passed, bool isJumpHeld) {
  const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Movement);
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  auto& play = scene.vexx->play;
  auto& reactions = *scene.reactions;
  const auto& links = reactions.Links();
  for (std::size_t i = 0; i < shows.size(); ++i) // a link may have moved it, such as that of a Podling's attack
    if (const auto& position = links.Get(shows[i].object).position; position != shows[i].position)
      all.Carry(i, vexxed::vector_math::operator-(position, std::exchange(shows[i].position, position)));

  const auto& settings = scene.vexx->settings;
  for (std::size_t i = 0; i < shows.size(); ++i)
    all.SetTool(i, links.Counter(shows[i].object, 1));
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (all.Get(i).IsGhost()) {
      if (all.Get(i).IsHidden())
        reactions.SetOpacity(shows[i].object, 0);
      all.SetOpacity(i, links.Get(shows[i].object).opacity);
    }
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (all.Get(i).Settings().species == vexxed::Species::Sumo)
      if (const std::size_t ring = FindObject(*scene.links, "RingBounds"); ring != vexxed::LinkedLevel::kNone)
        all.SetRing(i, {links.Get(ring).position, links.Get(ring).scale[0] / 2});
  for (std::size_t i = 0; i < shows.size(); ++i)
    if ((all.Get(i).IsYabu() || all.Get(i).IsLastYabu()) && !all.Get(i).HasPoints())
      PrepareYabu(scene, i);
    else if (all.Get(i).IsAwake() && !all.Get(i).IsGone() && !links.Get(shows[i].object).IsActive())
      reactions.Conceal(shows[i].object, false);
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (all.Get(i).Settings().leashedToRegion && !all.Get(i).HasHomeRegion())
      if (const std::size_t region = links.SmallestRegionAt(all.Get(i).position); region != vexxed::LevelLinks::kNone)
        all.SetHomeRegion(i, [&links, region](const vexxed::Vector& point) { return links.IsInRegion(region, point); });
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (all.Get(i).IsMummy() && shows[i].ball == vexxed::LinkedLevel::kNone)
      PrepareMummy(scene, shows[i], i);
  play.Guard(false); // the creatures may still hurt him
  vexxed::Prey prey = VexxAsPrey(play.Get());
  const vexxed::Matrix view = play.View();
  prey.view = vexxed::vector_math::Direction({-view[2][0], -view[2][1], -view[2][2]}, prey.view);
  prey.breaksFree = play.BreaksFree();
  prey.isStone = play.Get().power == vexxed::Vexx::Power::Stone;
  prey.isStabbing = play.Get().action == vexxed::Vexx::Action::Stab || play.Get().action == vexxed::Vexx::Action::LastStab;
  prey.attack = IsAttack(play.Get().action) ? scene.vexxEffects->attack : 0;
  prey.attackKind = KindOfAttack(play.Get().action);
  if (scene.vexxEffects)
    prey.blows = scene.vexxEffects->lasting.Covers(play.Get().position, play.Get().yaw);
  using Kind = vexxed::Creature::Event::Kind;
  bool hasBounced = false;
  vexxed::Vector shoved{};
  const auto setBurdens = [&](bool areSolid) {
    for (std::size_t i = 0; i < shows.size(); ++i)
      if (all.Get(i).Settings().species == vexxed::Species::Sumo)
        reactions.SetBurdenSolid(shows[i].object, areSolid);
  };
  setBurdens(false);
  all.SetBrainDead(scene.cheats && scene.cheats->brainDeadCreatures);
  for (const auto& event : all.Update(passed, scene.solids, &prey, [&](std::size_t i) { return links.Get(shows[i].object).IsActive(); })) {
    const std::size_t object = shows[event.creature].object;
    const vexxed::Creature& creature = all.Get(event.creature);
    vexxed::LinkTrigger trigger;
    trigger.other = vexxed::LevelLinks::OtherOf(scene.vexxEffects->object);
    switch (event.kind) {
    case Kind::ModeChange:
      reactions.SetCreatureMode(object, vexxed::NameOf(event.to));
      if (event.to == vexxed::CreatureMode::FirstKnockout || event.to == vexxed::CreatureMode::SecondKnockout)
        SetSumoBody(scene, false);
      if (shows[event.creature].ball != vexxed::LinkedLevel::kNone)
        reactions.SetCreatureMode(shows[event.creature].ball, creature.Ball() ? vexxed::NameOf(event.to) : "");
      break;
    case Kind::Hit: TellAboutHit(scene, object, event); break;
    case Kind::Burnt:
      trigger.kind = vexxed::CauseKind::Damaged;
      trigger.health = creature.health;
      reactions.Tell(object, trigger);
      break;
    case Kind::Died:
      trigger.kind = vexxed::CauseKind::Died;
      reactions.Tell(object, trigger);
      trigger.kind = vexxed::CauseKind::KilledByVexx;
      reactions.Tell(object, trigger);
      {
        vexxed::LinkTrigger killed;
        killed.kind = vexxed::CauseKind::KilledByVexx;
        killed.other = vexxed::LevelLinks::OtherOf(object);
        reactions.Tell(scene.vexxEffects->object, killed);
      }
      if (constexpr std::uint32_t kUsual = 32, kBoss = 64; (scene.links->objects[object].type->kinds & (kUsual | kBoss)) == kUsual)
        reactions.Spawn(vexxed::LinkedLevel::kHealth, creature.position); // CCreature::HandleDeath
      break;
    case Kind::Gone:
      if (creature.Settings().species == vexxed::Species::Sumo) {
        auto values = links.Saved();
        values[{kGameValues, kSumoRound}] = values[{kGameValues, kSumoRoundsWon}] = values[{kGameValues, kSumoRoundsLost}] = 0;
        reactions.ShareSaved(values);
      }
      reactions.RemoveCreature(object);
      break;
    case Kind::Splits: // a drop flies out, and it says where the small one comes
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = "SpawnMiniGooBeast";
      reactions.Tell(object, trigger);
      break;
    case Kind::Grows:
      BringGoo(scene, std::string(vexxed::Creature::kGooFile), creature.position, creature.yaw, scene.creatures->all.BroodOf(event.creature));
      break;
    case Kind::Lost:
    case Kind::HitWater:
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = event.kind == Kind::Lost ? "DespawnLostCreature" : "CreatureHitWater";
      trigger.other = vexxed::LevelLinks::OtherOf(object);
      reactions.Tell(object, trigger);
      reactions.Tell(scene.vexxEffects->object, trigger);
      break;
    case Kind::Says:
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = event.name;
      if (event.name == "RestoreUserControl") // the first Sumo begins a round
        SetSumoBody(scene, true);
      reactions.Tell(object, trigger);
      break;
    case Kind::BallSays:
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = event.name;
      if (shows[event.creature].ball != vexxed::LinkedLevel::kNone)
        reactions.Tell(shows[event.creature].ball, trigger);
      break;
    case Kind::Shocks: play.Shock(); break;
    case Kind::Seizes: break; // see UpdateThings
    case Kind::Touched: break; // TODO: the cause Collided
    case Kind::Hurt:
      HurtByCreature(scene, object, event.amount, event.isThrown ? std::optional(event.push) : std::nullopt);
      scene.vexx->isSwallowed = creature.Settings().species == vexxed::Species::Rex;
      break;
    case Kind::Bounced:
      if (std::exchange(hasBounced, true))
        break;
      play.Bounce(settings, isJumpHeld);
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = "vexxbounce";
      reactions.Tell(object, trigger);
      break;
    case Kind::Pushed: play.Push(event.push); break;
    case Kind::Shoved: shoved = event.push; break;
    case Kind::Pulled:
      for (std::size_t axis = 0; axis < 3; ++axis)
        shoved[axis] += event.push[axis];
      break;
    case Kind::Loosens: play.DropFromLedge(); break;
    case Kind::Tossed: play.Knock(settings, creature.position, event.push); break;
    case Kind::Scores:
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = event.name;
      if (const std::size_t board = FindObject(*scene.links, "sumo interface history controller"); board != vexxed::LinkedLevel::kNone)
        reactions.Tell(board, trigger);
      break;
    case Kind::Restarts: {
      auto values = links.Saved();
      values[{kGameValues, kSumoRound}] = 1;
      values[{kGameValues, kSumoRoundsWon}] = values[{kGameValues, kSumoRoundsLost}] = 0;
      reactions.ShareSaved(values);
      break;
    }
    case Kind::WonRound:
    case Kind::LostRound: { // EndRound of CSumo
      auto values = links.Saved();
      ++values[{kGameValues, event.kind == Kind::WonRound ? kSumoRoundsLost : kSumoRoundsWon}];
      if (event.amount == 0) // it was not the last one
        ++values[{kGameValues, kSumoRound}];
      reactions.ShareSaved(values);
      break;
    }
    case Kind::Summons: SummonWraith(scene, event); break;
    case Kind::Calls:
      scene.vexxRuns = creature.IsYabu() && creature.IsGone() ? Scene::Run{event.push} : Scene::Run{creature.PlaceToFight().middle, event.push};
      break;
    case Kind::Becomes: ShowMonster(scene, event.creature, event.push); break;
    case Kind::Spits: SpitFire(scene, event); break;
    case Kind::Raises:
    case Kind::Topples: { // the links of the level do the rest
      const std::string name = "pillar" + std::to_string(static_cast<int>(event.amount) + 1);
      trigger.kind = event.kind == Kind::Raises ? vexxed::CauseKind::Name : vexxed::CauseKind::Died;
      trigger.name = name;
      if (const std::size_t pillar = FindObject(*scene.links, name); pillar != vexxed::LinkedLevel::kNone)
        reactions.Tell(pillar, trigger);
      break;
    }
    case Kind::Bursts:
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = "Explode";
      if (const std::size_t ball = links.SpawnedBy(object); ball != vexxed::LinkedLevel::kNone)
        reactions.Tell(ball, trigger);
      break;
    case Kind::Ended:
      if (creature.Settings().species == vexxed::Species::Sumo) {
        auto values = links.Saved();
        values[{kGameValues, kSumoRound}] = values[{kGameValues, kSumoRoundsWon}] = values[{kGameValues, kSumoRoundsLost}] = 0;
        reactions.ShareSaved(values);
      }
      if (creature.Mode() == vexxed::CreatureMode::Knockout) {
        // The links of the Sumo's last fall take the controller away and never give it back. Their scene lasts 5 s.
        // TODO: what does it in the original was not found.
        constexpr float kScene = 5;
        scene.vexxFreeIn = std::max(kScene - creature.ModeTime(), 0.01f);
      }
      trigger.kind = vexxed::CauseKind::AnimationEnded;
      reactions.Tell(object, trigger);
      break;
    }
  }
  if (scene.vexxFreeIn > 0 && (scene.vexxFreeIn -= passed) <= 0) {
    scene.vexxFreeIn = 0;
    reactions.Links().LetVexxListen();
  }
  if (shoved != vexxed::Vector{} && !play.Get().IsDying()) {
    constexpr float kBody = 0.3f;
    const vexxed::Vector from = play.Get().position, to = scene.solids.Slide(from, shoved, kBody, false); // along walls, but not up
    vexxed::Matrix change = vexxed::kNoChange;
    for (std::size_t axis = 0; axis < 3; ++axis)
      change[axis][3] = to[axis] - from[axis];
    play.Carry(change);
  }
  setBurdens(true);
  play.Guard(all.IsAnyGuarding());
  constexpr float kDegrees = 180 / 3.14159265f;
  std::vector<vexxed::LevelLinks::Rider> riders;
  for (std::size_t i = 0; i < shows.size(); ++i)
    if (const auto ground = all.Get(i).Ground(); ground && !all.Get(i).IsGone())
      riders.push_back({shows[i].object, *ground, all.Get(i).position});
  reactions.SetRiders(std::move(riders));
  for (std::size_t i = 0; i < shows.size(); ++i) {
    if (shows[i].ball != vexxed::LinkedLevel::kNone)
      ShowBall(scene, shows[i], all.Get(i));
    if (all.Get(i).IsGone())
      continue;
    // One of the events above has put it somewhere else, such as the end of a round of the Sumo. It goes there with its next step.
    if (const auto& position = links.Get(shows[i].object).position; position != shows[i].position) {
      all.Carry(i, vexxed::vector_math::operator-(position, std::exchange(shows[i].position, position)));
      continue;
    }
    const auto shown = all.Show(i);
    vexxed::Vector degrees = links.Get(shows[i].object).degrees;
    degrees[1] = shown.yaw * kDegrees;
    if (all.Get(i).Pitches())
      degrees[0] = shown.pitch * kDegrees;
    if (all.Get(i).Leans())
      degrees[2] = shown.lean * kDegrees;
    reactions.MoveCreature(shows[i].object, shown.position, degrees, shown.height, all.Get(i).IsHidden());
    constexpr float kReach = 0.05f; // solid things keep its body away
    reactions.TouchByCreature(shows[i].object, all.Get(i).Middle(), all.Get(i).Settings().radius + kReach, passed);
    if (const auto fire = all.Get(i).BallOfFire())
      if (const std::size_t ball = links.SpawnedBy(shows[i].object); ball != vexxed::LinkedLevel::kNone)
        reactions.MoveCreature(ball, *fire, {}, 1, false);
    shows[i].position = shown.position;
  }
}

} // namespace vexxed
