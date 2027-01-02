#include "scene/vexx_part.hpp"

#include "animation/pose.hpp"
#include "collision/solid_model.hpp"
#include "files/character.hpp"
#include "files/model.hpp"
#include "game/heart_choice.hpp"
#include "menu/touch_texts.hpp"
#include "player/find_water.hpp"
#include "player/vexx_body.hpp"
#include "player/vexx_modes.hpp"
#include "scene/assets.hpp"
#include "scene/characters.hpp"
#include "scene/creature_behavior.hpp"
#include "scene/creature_looks.hpp"
#include "scene/creature_things_part.hpp"
#include "scene/draw_scene.hpp"
#include "scene/game_values.hpp"
#include "scene/reactions_part.hpp"
#include "scene/small_game_part.hpp"
#include "scene/stage_part.hpp"
#include "scene/vexx_effects.hpp"
#include "scene/vexx_looks.hpp"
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

// Loads everything that the player needs to move Vexx.
bool LoadVexx(vexxed::GameFiles& files, TextureCache& cache, Scene& scene, std::string& error) {
  constexpr char kSettings[] = "data/actors/jinx/jinx.atr";
  const auto data = files.Read(kSettings, error);
  const auto parts = data ? vexxed::ParseCompiledText(*data, error) : std::nullopt;
  auto settings = parts ? vexxed::VexxSettings::Read(*parts, error, files.Main().IsPs2Prototype(),
                                                          scene.links && scene.links->ownVexx ? &*scene.links->ownVexx : nullptr) : std::nullopt;
  auto loaded = settings ? LoadSkinnedModel(files, settings->model, cache, error) : std::nullopt;
  if (!loaded)
    return false;
  auto& [character, textures, targets] = *loaded;
  vexxed::VexxAnimator::Animations animations;
  for (std::size_t i = 0; i < animations.size(); ++i) {
    auto& clip = settings->clips[i];
    const auto file = files.Read(clip.file, error);
    auto animation = file ? vexxed::Animation::Parse(*file, error) : std::nullopt;
    if (!animation)
      return false;
    if (animation->bones != character.bones.size()) {
      error = "This animation does not belong to Vexx: " + clip.file;
      return false;
    }
    clip.length = animation->Length();
    animations[i] = std::move(*animation);
  }
  vexxed::SetLedgeMoves(*settings, character, animations);
  float lowest = scene.levelLow[1];
  for (const auto& object : scene.solids.Objects())
    lowest = std::min(lowest, object.low[1]);
  constexpr float kBelow = 20; // he falls out of the level for a moment before he starts again
  constexpr float kRadians = 3.14159265f / 180;
  std::optional<Face> face;
  if (targets)
    face.emplace(std::move(*targets));
  std::array<vexxed::FaceClip, vexxed::kClips> faceClips;
  if (face) {
    LoadBlink(files, *face, settings->blink);
    for (std::size_t i = 0; i < faceClips.size(); ++i)
      faceClips[i] = LoadFaceClip(files, *face, settings->clips[i].expressions);
  }
  scene.hits.Looks().Load([&](const std::string& name) { std::string message; return files.Read(name, message); },
                        [&](const std::vector<std::string>& names) { return LoadTextures(files, names, cache); });
  auto vertices = character.vertices;
  scene.vexx = Scene::Vexx{std::move(*settings), std::move(animations), {}, {}, std::move(face), std::move(faceClips), scene.levelCharacters.size(),
                           vexxed::Play(scene.start->position, scene.start->degrees * kRadians, scene.lowest.value_or(lowest - kBelow))};
  scene.levelCharacters.push_back({std::move(character), std::move(vertices), std::move(textures), {vexxed::kNoChange}});
  scene.movements.push_back({std::nullopt, 1, true, {}, std::nullopt}); // MoveVexx does it
  LoadLooks(files, cache, scene);
  return true;
}

// CVexxCinemaAI, CVexxJumpingCinemaAI and CVexxYabuCinemaAI: he runs by himself, until he is there
void RunVexx(Scene& scene, vexxed::CameraControls& controls, float passed) {
  constexpr float kNear = 0.5f, kNearToStand = 0.2f, kStands = 18.5f, kCheckEvery = 0.25f, kLeastWay = 0.1f, kJumps = 0.2f;
  using namespace vexxed::vector_math;
  Scene::Run& run = *scene.vexxRuns;
  vexxed::Play& play = scene.vexx->play;
  vexxed::Vector way = run.goal - play.Get().position;
  way[1] = 0;
  controls = {};
  if (play.Get().IsDying() || (run.timeLeft > 0 && (run.timeLeft -= passed) <= 0))
    return scene.vexxRuns.reset();
  if (run.stood > 0 || Length(way) < (run.looksAt ? kNearToStand : kNear)) {
    if (!run.looksAt)
      return scene.vexxRuns.reset();
    const vexxed::Vector look = *run.looksAt - play.Get().position;
    play.Face(vexxed::vexx_body::YawOf(look));
    if ((run.stood += passed) > kStands)
      scene.vexxRuns.reset();
    return;
  }
  if (run.canJump && (run.sinceCheck += passed) > kCheckEvery) { // he jumps over what stops him, and out of a ledge
    const float left = Dot(way, way);
    const bool isStopped = play.Get().IsHanging() || (run.wayLeft >= 0 && std::fabs(run.wayLeft - left) < kLeastWay);
    controls.jump = isStopped;
    run.jumpsFor = isStopped ? kJumps : 0;
    run.sinceCheck = 0;
    run.wayLeft = left;
  }
  controls.jumpHeld = (run.jumpsFor -= passed) > 0;
  way = Direction(way, {});
  const vexxed::Vector ahead = vexxed::vexx_body::ForwardOf(play.SteeringYaw());
  controls.forward = Dot(way, ahead);
  controls.right = Dot(way, {-ahead[2], 0, ahead[0]});
}

// The links of Vexx that belong to his modes make the wings, fix them to him, and take them away. They do what he does.
// With the cheat he has them too. In the original he flies without.
void MoveWings(Scene& scene) {
  constexpr char kWings[] = "data\\actors\\jinx\\powerups\\glidepowerup\\glidepowerup.atr";
  if (!scene.vexxEffects || !scene.reactions)
    return;
  auto& wings = scene.vexx->wings;
  auto& reactions = *scene.reactions;
  const vexxed::Vexx& vexx = scene.vexx->play.Get();
  const auto place = VexxHotPointPlace(scene, "GlideMount");
  const bool hasWings = vexx.IsFlying() || vexx.power == vexxed::Vexx::Power::Glide || vexx.action == vexxed::Vexx::Action::GetGlide;
  if (hasWings && wings == vexxed::LevelLinks::kNone)
    wings = reactions.Spawn(kWings, vexx.position);
  if (wings == vexxed::LevelLinks::kNone || !place)
    return;
  if (!hasWings) {
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::Name;
    trigger.name = "RemoveGlidePowerup";
    reactions.Tell(wings, trigger);
    wings = vexxed::LevelLinks::kNone;
    return;
  }
  reactions.MoveCreature(wings, {(*place)[0][3], (*place)[1][3], (*place)[2][3]}, vexxed::DegreesOf(*place), 1, false);
  const std::string_view mode = vexx.IsFlying() ? "glide" : vexx.IsGliding() ? vexxed::ModeName(vexx.action) : "idle";
  if (!vexxed::SameName(reactions.Links().Get(wings).mode, mode))
    reactions.SetCreatureMode(wings, mode);
}

void LetClawsBurn(Scene& scene, bool burn) {
  auto values = scene.reactions->Links().Saved();
  values[{kGameValues, kClawsBurn}] = burn ? 1 : 0;
  scene.reactions->ShareSaved(values);
}

// AttemptToHandleMightyGauntlets. The other thing that it can do, a great blast, never happens in the original: nothing sets the value that it asks for.
void PressClaws(Scene& scene) {
  if (!scene.reactions || scene.vexx->play.IsFlying())
    return;
  const auto& links = scene.reactions->Links();
  if (links.Saved(kGameValues, kClawsBurn) != 0)
    LetClawsBurn(scene, false);
  else if (links.Saved(kGameValues, kPower) >= links.Saved(kGameValues, kMostPower))
    scene.vexx->play.Ignite();
}

// The balls that he throws, and the power that all this costs. After Play::Update
void UpdateClawFire(Scene& scene, float passed) {
  if (!scene.reactions)
    return;
  using Action = vexxed::Vexx::Action;
  using vexxed::ClawFire;
  constexpr std::uint32_t kUsual = 32; // creatures, but not bosses
  ClawFire& fire = scene.vexx->fire;
  const vexxed::Play& play = scene.vexx->play;
  auto& reactions = *scene.reactions;
  auto& links = reactions.Links();
  std::vector<ClawFire::Target> targets;
  if (scene.creatures)
    for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i) {
      const vexxed::Creature& creature = scene.creatures->all.Get(i);
      const std::size_t object = scene.creatures->shows[i].object;
      if (!creature.IsHarmless() && !creature.IsHidden() && links.Get(object).IsActive() && (scene.links->objects[object].type->kinds & kUsual) != 0)
        targets.push_back({i, creature.position, creature.Middle(), creature.Settings().radius});
    }
  for (const auto& [from, to, onGround] : play.Changes()) {
    if (from == Action::Ignite && !play.Get().IsDying()) { // IgniteGauntletsExit: also if something disturbs him
      fire.Light();
      LetClawsBurn(scene, true);
    }
    // Out of a dive he only makes the movement.
    const bool throws = to == Action::ThrowFire || (to == Action::ThrowFireInAir && from != Action::Dive);
    const int power = links.Saved(kGameValues, kPower);
    if (throws && fire.Throw(power, play.Get().position, play.Get().yaw, targets)) {
      links.SetSaved(kGameValues, kPower, power - ClawFire::kCost);
      fire.Balls().back().object = reactions.Spawn(vexxed::LinkedLevel::kClawFire, fire.Balls().back().position);
    }
  }
  if (links.Saved(kGameValues, kClawsBurn) != 0 && !(scene.cheats && scene.cheats->infinitePower)) {
    const int left = fire.Burn(links.Saved(kGameValues, kPower), passed);
    links.SetSaved(kGameValues, kPower, left);
    if (left == 0)
      LetClawsBurn(scene, false);
  }
  const auto move = [&](const ClawFire::Ball& ball) {
    if (ball.object != vexxed::LevelLinks::kNone)
      reactions.MoveCreature(ball.object, ball.position, {}, 1, false);
  };
  for (const auto& [ball, creature, isOver] : fire.Update(passed, scene.solids, targets)) {
    move(ball);
    if (isOver || ball.object == vexxed::LevelLinks::kNone)
      continue; // its own links remove it
    vexxed::LinkTrigger trigger; // they make the explosion, too
    trigger.kind = vexxed::CauseKind::Collided;
    reactions.Tell(ball.object, trigger);
    if (creature != ClawFire::kNone)
      scene.creatures->all.Burn(creature, ClawFire::kDamage);
  }
  for (const auto& ball : fire.Balls())
    move(ball);
}

// Like the wings, his links make the fire on his claws. It goes out by itself when the saved value changes.
void MoveClawFlames(Scene& scene) {
  constexpr char kFlames[] = "data\\actors\\jinx\\powerups\\gauntletcharged\\gauntletcharged.atr";
  constexpr const char* kPoints[] = {"middle_hand_L", "middle_hand_R"};
  if (!scene.vexxEffects || !scene.reactions)
    return;
  auto& reactions = *scene.reactions;
  const bool burn = scene.vexx->play.Get().action == vexxed::Vexx::Action::Ignite || reactions.Links().Saved(kGameValues, kClawsBurn) != 0;
  for (std::size_t i = 0; i < scene.vexx->burning.size(); ++i) {
    std::size_t& flames = scene.vexx->burning[i];
    const auto place = VexxHotPointPlace(scene, kPoints[i]);
    if (!burn)
      flames = vexxed::LevelLinks::kNone;
    if (!burn || !place)
      continue;
    const vexxed::Vector position = {(*place)[0][3], (*place)[1][3], (*place)[2][3]};
    if (flames == vexxed::LevelLinks::kNone)
      flames = reactions.Spawn(kFlames, position);
    if (flames != vexxed::LevelLinks::kNone)
      reactions.MoveCreature(flames, position, vexxed::DegreesOf(*place), 1, false);
  }
}

vexxed::TouchHints ButtonHints(const Scene& scene) {
  using vexxed::TouchIcon;
  vexxed::TouchHints out;
  if (!scene.vexx)
    return out;
  const vexxed::Play& play = scene.vexx->play;
  const vexxed::Vexx& vexx = play.Get();
  out = vexx.ButtonHints(scene.vexx->settings);
  out.hasVexx = true;
  if (scene.stage)
    out.answers = scene.stage->Answers();
  out.isWatching = !scene.PlayerMovesVexx() && !scene.smallGame.HoldsVexx(); // a small game takes him away, but is played
  using Deed = vexxed::Play::Deed;
  const bool listens = scene.PlayerMovesVexx() && !play.IsLooking();
  out.jumpFaded = out.jumpFaded || !listens || !play.May(Deed::Jump);
  out.attackFaded = out.attackFaded || !listens || !play.May(Deed::Attack);
  out.crouchFaded = out.crouchFaded || !listens || !play.May(Deed::Crouch);
  out.canFlick = out.canFlick && listens && play.May(Deed::Crouch);
  out.canFly = scene.cheats && scene.cheats->flyMode;
  out.isFlying = play.IsFlying();
  if (out.isFlying && listens) { // up, faster and down
    out.jump = TouchIcon::HighJump, out.attack = TouchIcon::DashUppercut, out.crouch = TouchIcon::Dive;
    out.jumpFaded = out.attackFaded = out.crouchFaded = out.canFlick = false;
  }
  auto slide = scene.widgets ? scene.widgets->TaughtSlide() : std::nullopt;
  if (const vexxed::Message* const message = scene.stage ? scene.stage->Now() : nullptr; message && !slide)
    slide = vexxed::SlideIn(message->file, message->number);
  out.teachesSlideToJump = slide == vexxed::TouchButton::Jump;
  out.teachesSlideToAttack = slide == vexxed::TouchButton::Attack;
  if (!scene.reactions)
    return out;
  const auto& links = scene.reactions->Links();
  if (out.isWatching && links.StickSteers() && !(scene.stage && scene.stage->HasController())) {
    out.isWatching = false; // the stick turns a sundial, and Jump gets him off it
    out.jumpFaded = !links.OthersFeel(vexxed::MenuButton::kA);
    out.attackFaded = !links.OthersFeel(vexxed::MenuButton::kB);
  }
  if (listens && vexx.CanLift() && links.FindCarriable(vexx.position, vexx.yaw) != vexxed::LevelLinks::kNone) // as in MoveVexx
    out.attack = TouchIcon::Lift, out.attackFaded = false;
  else if (listens && vexx.CanUse() && links.FindUsable(vexx.position, vexx.Forward()) != vexxed::LevelLinks::kNone)
    out.attack = TouchIcon::Use, out.attackFaded = false;
  constexpr int kPerPart = 100; // CPowerBar
  const int most = links.Saved(kGameValues, kMostPower), power = links.Saved(kGameValues, kPower);
  out.powerParts = std::max(most / kPerPart, 1);
  out.power = static_cast<float>(power) / kPerPart;
  out.isBurning = links.Saved(kGameValues, kClawsBurn) != 0;
  out.powerFaded = !scene.PlayerMovesVexx() || !play.May(Deed::Claws) || play.IsFlying() || most <= 0;
  out.canIgnite = !out.powerFaded && !out.isBurning && power >= most; // PressClaws
  return out;
}

// ManageInhibitedState and SumoGrabAdvance: his links show how much still holds him, with a glow at his hands and the stick to shake.
static void TellHeld(Scene& scene) {
  constexpr int kHeldPart = 66, kFree = -10;
  auto& vexx = *scene.vexx;
  const auto part = vexx.play.HeldPart(vexx.settings);
  if (!scene.reactions || (!part && !vexx.wasHeld))
    return;
  vexx.wasHeld = part.has_value();
  auto values = scene.reactions->Links().Saved();
  values[{kGameValues, kHeldPart}] = part ? static_cast<int>(*part * 100) : kFree;
  scene.reactions->ShareSaved(values);
}

// `passed`: seconds since the last frame
void MoveVexx(Scene& scene, const vexxed::CameraControls& controls, float passed) {
  auto& [settings, animations, animator, posture, face, faceClips, number, play, isSwallowed, wasHeld, looks, look, linksLook, wings, fire, burning] = *scene.vexx;
  UpdateLook(scene);
  if (controls.reset)
    play.Restart();
  if (scene.creatures) {
    const auto& all = scene.creatures->all;
    play.Hold(all.IsAnyHolding());
    play.HoldInHands(all.HasAnyPunched());
    play.Stop(all.IsAnyStopping());
    play.StopButtons(all.IsAnyStoppingButtons());
    std::vector<vexxed::Vector> targets;
    for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i)
      if (all.Get(i).IsStunned() && !all.Get(i).IsGone())
        targets.push_back(all.Get(i).position);
    play.SetTargets(std::move(targets));
  }
  if (controls.claws && play.May(vexxed::Play::Deed::Claws) && !play.AreButtonsStopped())
    PressClaws(scene);
  play.SetBurning(scene.reactions && scene.reactions->Links().Saved(kGameValues, kClawsBurn) != 0);
  if (controls.look && scene.PlayerMovesVexx() && !scene.smallGame.Active())
    play.ToggleLook();
  if (controls.goBehind && scene.PlayerMovesVexx())
    play.TurnCameraBehind();
  const bool lifts = !play.IsLooking() && controls.attack && scene.reactions && scene.PlayerMovesVexx() && play.Get().CanLift() && scene.reactions->Lift(play.Get().position, play.Get().yaw);
  if (lifts)
    play.Lift();
  const bool uses = lifts || (controls.attack && scene.reactions && scene.PlayerMovesVexx() && play.Get().CanUse() && scene.reactions->Use(play.Get().position, play.Get().Forward()));
  // Keys are pressed fully or not at all. This is a speed between walking and jogging.
  const float strength = controls.slowly && !play.IsFlying() ? 0.75f : 1;
  // Two keys at once are not more than one.
  const float length = std::max(std::hypot(controls.right, controls.forward), 1.0f) / strength;
  if (scene.cheats) {
    vexxed::Cheats& cheats = *scene.cheats;
    cheats.currentLevel = scene.hub.Level();
    if (cheats.infinitePower && scene.reactions) {
      auto& links = scene.reactions->Links();
      if (const int most = links.Saved(kGameValues, kMostPower); most > 0)
        links.SetSaved(kGameValues, kPower, most);
    }
    play.SetInvincible(cheats.godMode);
    if (controls.flyToggle && scene.PlayerMovesVexx())
      cheats.flyNow = !cheats.flyNow;
    cheats.flyNow = cheats.flyNow && cheats.flyMode; // without the cheat he comes down
    if (play.IsFlying() != cheats.flyNow) {
      play.SetFlying(cheats.flyNow);
      cheats.flyNow = play.IsFlying();
      if (cheats.flyNow && scene.reactions && scene.reactions->Links().Saved(kGameValues, kClawsBurn) != 0) // FlySetup
        LetClawsBurn(scene, false);
    }
  }
  {
    const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Movement);
    play.SetPushes([&](const vexxed::Vector& place) { return scene.reactions ? scene.reactions->Links().PushAt(place) : vexxed::RegionPush{}; });
    play.Update(settings, scene.solids, {controls.right / length, controls.forward / length, controls.jump, controls.jumpHeld,
                controls.crouchHeld, controls.attack && !uses, controls.attackHeld && !uses, controls.swim, controls.flyUp, controls.flyFast, controls.flyByAxes},
                {controls.turnRight, controls.turnUp, controls.degreesRight, controls.degreesUp}, passed);
  }
  TellHeld(scene);
  const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Animation);
  auto& placed = scene.levelCharacters[number];
  const auto& pose = animator.Update(animations, settings, play.Get(), passed * play.TimeScale());
  if (scene.sounds)
    scene.sounds->vexx.Update(play, animator, vexxed::VexxSounds::Output::To(scene.sounds->player));
  const auto interest = scene.reactions && play.LooksAround() ? vexxed::FindInterest(scene.reactions->Interests(), play.Get().position, play.Get().yaw, scene.solids) : std::nullopt;
  posture.PointAt(fire.Aim(play.Get().position, play.Get().yaw));
  posture.Update(settings, play.Get(), animator.GetShown().clip, interest, passed * play.TimeScale());
  auto bones = posture.PoseBones(placed.character, pose, play.Place(), scene.solids);
  animator.HoldLedge(placed.character, play.Get(), play.Place(), bones);
  if (face) {
    const auto& [clip, before, now] = animator.GetShown();
    face->Update(faceClips[static_cast<std::size_t>(clip)], before, now, settings.Get(clip).length, passed);
  }
  const bool hasFace = face && looks.at(look).face;
  if (scene.vexxEffects && scene.reactions)
    vexxed::LeanAndSize(scene.reactions->Links().Get(scene.vexxEffects->object), bones);
  placed.Move(bones, hasFace ? &*face : nullptr);
  if (scene.vexxEffects) {
    scene.vexxEffects->bones = std::move(bones);
    UpdateVexxEffects(scene, passed);
    CarryBurden(scene, passed);
  }
  if (scene.vexxEffects)
    BlastGround(scene, passed);
  UpdateClawFire(scene, passed);
  UpdateGenerators(scene, passed);
  if (scene.creatures) {
    ChangeCreatures(scene);
    BearGoo(scene);
    BringBackCreatures(scene, passed);
    UpdateCreatures(scene, passed, controls.jumpHeld);
  }
  MoveWings(scene);
  MoveClawFlames(scene);
  placed.places.clear();
  if (!play.IsCameraInside())
    placed.places.push_back(play.Place());
}

void TellVexxDamage(Scene& scene, std::uint32_t kinds) {
  const auto taken = scene.vexx ? scene.vexx->play.TakeDamaged() : std::nullopt;
  if (!taken || !scene.vexxEffects || !scene.reactions)
    return;
  vexxed::LinkTrigger trigger;
  trigger.kind = vexxed::CauseKind::Damaged;
  trigger.kinds = kinds;
  trigger.number = static_cast<int>(taken->kind); // the same numbers as in the original
  trigger.health = std::max(taken->health, 0.0f);
  scene.reactions->Tell(scene.vexxEffects->object, trigger);
}

// After MoveVexx: what it means for the saved values and the level if he has died, or has taken a heart
void UpdateLife(Scene& scene) {
  auto& play = scene.vexx->play;
  auto& links = scene.reactions->Links();
  TellVexxDamage(scene, 0); // what no creature did: a fall, fire, water, a press
  play.SetLastLife(scene.hasGameOver && links.Saved(kGameValues, kLives) == 1);
  const bool hasDied = play.TakeDeath(), isDead = hasDied || play.Get().IsDying();
  // CPlayerObject::HandleDeath, at the start of his death. His links take his power, and set back what is neither saved nor lasting: the shards
  // and soul jars that he has, and which of them he has taken from the level.
  if (isDead && !std::exchange(scene.knowsDeath, true) && scene.vexxEffects) {
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::Died;
    scene.reactions->Tell(scene.vexxEffects->object, trigger);
  }
  scene.knowsDeath = isDead;
  // DeathAdvance. After the last life he stays to be seen. In a small game (the level flag 16) a death costs no life and loads nothing:
  // the loser of a round lies there until the links of the referee go on.
  const bool costsLife = !scene.smallGame.Active();
  const bool fadesOut = costsLife && play.Get().fadesOut && !(scene.hasGameOver && links.Saved(kGameValues, kLives) == 1);
  if (!std::exchange(scene.fadesOut, fadesOut) && fadesOut)
    scene.flashes.Start({{}, 1, vexxed::Vexx::kWaitsDead, 0.1f, 0});
  if (hasDied && costsLife) {
    const auto first = scene.firstValues ? scene.firstValues->find({kGameValues, kLives}) : vexxed::LevelLinks::SavedValues::const_iterator();
    const int lives = links.Saved(kGameValues, kLives), full = scene.firstValues && first != scene.firstValues->end() ? first->second : 5;
    scene.isGameOver = lives == 1 && scene.hasGameOver;
    links.SetSaved(kGameValues, kLives, lives > 1 ? lives - 1 : scene.isGameOver ? 0 : full);
    if (!scene.isGameOver)
      scene.door = Scene::Door{"", "", true}; // the same level again, or see Hub::LevelAfterDeath
  }
  if (costsLife || !isDead) // the loser of a small game leaves it with the health that he had
    links.SetSaved(kGameValues, kHealth, static_cast<int>(hasDied && !scene.isGameOver ? vexxed::Vexx::kMostHealth : play.Get().health));
  if (play.Get().action != vexxed::Vexx::Action::Celebrate && links.TakeSaveWish())
    scene.saving = Scene::Saving::Wanted;
}

// Saves the game with the game's own menu; without menus, only the running game knows the heart. The original then goes to the hub,
// so the links leave the picture black.
void KeepHeart(Scene& scene, vexxed::Menus* menus) {
  if (scene.saving == Scene::Saving::No || (menus && menus->IsOpen()))
    return;
  if (scene.world && menus) { // it has only one saved game, so there is nothing to ask
    if (!menus->SaveWorld(scene.reactions->Links().Saved()))
      std::fprintf(stderr, "WARNING: The game in this world cannot be saved\n");
  } else if (menus && std::exchange(scene.saving, Scene::Saving::Now) == Scene::Saving::Wanted) {
    return menus->Open(kSaveMenu);
  }
  scene.saving = Scene::Saving::No;
  if (!vexxed::Hub::AskWithHeart(scene.reactions->Links())) // the links of the heart ask too, if the menu could save
    return; // a power
  scene.reactions->LeaveHeart(scene.vexxEffects->object);
  scene.reactions->Links().LetVexxListen();
  if (scene.stage)
    scene.stage->RemoveBars();
  if (scene.shots)
    scene.shots.emplace(*scene.links); // the camera is as usual again
  scene.shakes = {};
  scene.flashes = {};
  scene.flashes.Start({{}, 1, 0, 0, 1});
}

// Where the way to the hub leads from a world that a player has made: with a new heart, to its start again if more are left there. Else
// to the page of the worlds, if there are menus.
Scene::Door WayFromWorld(const Scene& scene) {
  const LevelLinks& links = scene.reactions->Links();
  const auto& hearts = scene.world->hearts;
  const bool isDone = std::all_of(hearts.begin(), hearts.end(), [&](int heart) { return links.Saved(hearts::kFile, heart) != 0; });
  if (scene.menusOnTop && (isDone || Hub::Asked(links) != Hub::Warp::WithHeart))
    return {kWorldsPage, ""};
  return {.level = scene.world->level, .entrance = "", .isFresh = true};
}

// The ways to other levels that are no doors: the rifts, and what leads to the hub
void FindWay(Scene& scene) {
  auto& links = scene.reactions->Links();
  const bool goesToHub = scene.hub.Update(links, [&](const auto& values) { scene.reactions->ShareSaved(values); });
  if (scene.portals) {
    for (const auto& event : scene.portals->UpdateAutomatic(links, scene.vexx->play.Get().position, scene.vexx->play.Get().health > 0)) {
      vexxed::LinkTrigger trigger;
      trigger.kind = vexxed::CauseKind::Name;
      trigger.name = event.kind == vexxed::Portals::Event::Kind::Opened ? "Opened" : "Closed";
      scene.reactions->Tell(event.portal, trigger);
    }
  }
  scene.opening = scene.portals ? scene.portals->FindOpening(links, scene.vexx->play.Get().position) : std::nullopt;
  if (scene.door || scene.saving != Scene::Saving::No)
    return;
  if (goesToHub)
    scene.door = scene.world ? WayFromWorld(scene) : Scene::Door{vexxed::Hub::kLevel, ""};
  else if (const auto way = scene.portals ? scene.portals->Update(links, scene.vexx->play.Get().position) : std::nullopt) {
    if (way->isSameLevel && scene.links) {
      if (const auto exit = vexxed::Portals::FindExit(*scene.links, way->entrance, scene.solids)) {
        scene.vexx->play.Put(exit->position, exit->degrees * (3.14159265f / 180));
        return;
      }
    }
    scene.door = Scene::Door{way->level, way->entrance};
  }
}

} // namespace vexxed
