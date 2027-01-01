#include "scene/reactions_part.hpp"

#include "animation/pose.hpp"
#include "collision/solid_model.hpp"
#include "files/character.hpp"
#include "files/model.hpp"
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
#include "scene/small_game_part.hpp"
#include "scene/stage_part.hpp"
#include "scene/vexx_effects.hpp"
#include "scene/vexx_looks.hpp"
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
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace vexxed {

vexxed::LevelLinks::Output::Stuns CountStuns(const Scene& scene, std::size_t object) {
  vexxed::LevelLinks::Output::Stuns stuns;
  for (std::size_t i = 0; scene.creatures && i < scene.creatures->shows.size(); ++i) {
    const vexxed::Creature& creature = scene.creatures->all.Get(i);
    stuns.creatures += creature.IsStunned() ? 1 : 0;
    if (scene.creatures->shows[i].object == object)
      stuns.ofThis = creature.StunCount();
  }
  return stuns;
}

std::size_t FindObject(const vexxed::LinkedLevel& level, std::string_view name) {
  const auto found = std::find_if(level.objects.begin(), level.objects.end(), [&](const auto& object) { return vexxed::SameName(object.name, name); });
  return found == level.objects.end() ? vexxed::LinkedLevel::kNone : static_cast<std::size_t>(found - level.objects.begin());
}

// The object of an event "vexxed_checkpoint": Vexx begins again on the ground below its middle, and looks where it looks. If the place is new,
// the object hears its name, so that its links can say so.
void KeepCheckpoint(Scene& scene, std::size_t object) {
  constexpr float kRadius = 0.3f, kFarthest = 50;
  const auto& state = scene.reactions->Links().Get(object);
  Level::Start start{state.position, state.degrees[1]};
  if (const auto ground = scene.solids.FindHit(start.position, {0, -kFarthest, 0}, kRadius))
    start.position[1] -= ground->fraction * kFarthest + kRadius;
  const auto same = [&](const Vector& other) { return vector_math::Length(vector_math::operator-(other, start.position)) < 1; };
  const bool isNew = !scene.checkpoint || !same(scene.checkpoint->position);
  scene.checkpoint = start;
  if (!isNew)
    return;
  LinkTrigger trigger;
  trigger.kind = CauseKind::Name;
  trigger.name = "checkpoint";
  scene.reactions->Tell(object, trigger);
}

// An invisible object that the first Sumo carries along stops Vexx, but not while he is knocked out: CSumo1::EnterKnockoutMode.
void SetSumoBody(Scene& scene, bool isSolid) {
  if (const std::size_t body = FindObject(*scene.links, "sumo_collision"); body != vexxed::LinkedLevel::kNone)
    scene.reactions->SetSolid(body, isSolid);
}


// CLinkEventToChangeCamera: what the camera follows and from where, and to which side the stick moves Vexx. The rest is in CameraShots.
void HandleCamera(Scene& scene, std::size_t object, const vexxed::LinkEvent& event) {
  constexpr std::uint32_t kFollow = 0x20, kStop = 0x40, kSteerBy = 0x400, kSteerAsUsual = 0x800;
  scene.shots->Handle(event);
  if (!scene.vexx || !scene.vexxEffects)
    return;
  const vexxed::LinkParameters& values = event.parameters;
  const std::uint32_t actions = values.Bits("do");
  constexpr std::uint32_t kKeep = 1, kRelease = 2, kDistances = 4, kHeights = 8, kStand = 0x4000, kMove = 0x8000, kBehind = 0x10000, kNotBehind = 0x20000;
  vexxed::FollowCamera& camera = scene.vexx->play.Camera();
  const auto number = [&](const char* name, double usual) { return static_cast<float>(values.Number(name, usual)); };
  if ((actions & kKeep) != 0)
    camera.Keep(object, scene.reactions->Links().Get(object).position, values.Number("tgta", 1) != 0, true);
  else if ((actions & kRelease) != 0)
    camera.Release(object);
  if (const vexxed::FollowCamera::Distances distances = {number("fr1", -1), number("fr2", -1), number("fr3", -1), number("fr4", -1)}; (actions & kDistances) != 0)
    camera.SetDistances(distances);
  if ((actions & kHeights) != 0)
    camera.SetHeights(number("fvl", -1), number("fvu", -1));
  if ((actions & (kStand | kMove)) != 0)
    camera.Stand((actions & kStand) != 0);
  if ((actions & kBehind) != 0)
    camera.StayBehind(vexxed::FollowCamera::Place{{number("fv3x", 0), number("fv3y", 0), number("fv3z", 1)}, number("fv3mb", 0.1), number("fv3mt", 90), number("fv3myo", 0)});
  else if ((actions & kNotBehind) != 0)
    camera.StayBehind(std::nullopt);
  if ((actions & (kFollow | kStop)) != 0) {
    const bool followsOther = (actions & kFollow) != 0 && object != scene.vexxEffects->object;
    scene.cameraFocus = followsOther ? std::optional(object) : std::nullopt;
    if ((actions & kFollow) != 0)
      scene.vexx->play.SetFocus(std::nullopt);
    else
      scene.vexx->play.StopFollowing();
  }
  if ((actions & kSteerBy) != 0)
    scene.steeringObject = object;
  else if ((actions & kSteerAsUsual) != 0)
    scene.steeringObject.reset();
}

// Settings that a link gives him, as in CActor::PublicSettingType
void SetVexx(Scene& scene, const vexxed::LinkParameters& parameters) {
  using Bits = vexxed::LevelLinks::VexxBits; // a new one belongs there too, or MissingForVexx reports it as missing
  constexpr std::uint32_t kProtected = Bits::kProtected;
  const bool on = (parameters.Bits("on") & kProtected) != 0;
  if (scene.vexx && (on || (parameters.Bits("off") & kProtected) != 0))
    scene.vexx->play.Protect(on);
  constexpr std::uint32_t kNeverUpdates = Bits::kNeverUpdates;
  if (const bool stops = (parameters.Bits("on") & kNeverUpdates) != 0; scene.vexx && (stops || (parameters.Bits("off") & kNeverUpdates) != 0))
    scene.vexx->play.Freeze(stops);
  constexpr std::uint32_t kIsTarget = Bits::kIsTarget; // CCreature::IgnoreThisTarget, AdvanceAttackMode and CGhost read it
  if (const bool is = (parameters.Bits("on") & kIsTarget) != 0; scene.vexx && (is || (parameters.Bits("off") & kIsTarget) != 0))
    scene.vexx->play.SetTarget(is);
  constexpr std::uint32_t kLooksAround = Bits::kLooksAround; // CPlayerObject::HeadTrackCallBack
  if (const bool looks = (parameters.Bits("on") & kLooksAround) != 0; scene.vexx && (looks || (parameters.Bits("off") & kLooksAround) != 0))
    scene.vexx->play.TurnHead(looks);
}

// The event "MorphExpr": plays an expression cue on Vexx or another character's face (e.g. CinemaDarby).
void ShowExpression(Scene& scene, std::size_t object, const vexxed::LinkParameters& values) {
  const auto found = scene.expressionsOfLinks.find(vexxed::CleanFileName(values.Text("n")));
  if (found == scene.expressionsOfLinks.end())
    return;
  const auto number = [&](const char* name) { return static_cast<float>(std::max(values.Number(name), 0.0)); };
  vexxed::FaceClip::Cue cue = found->second;
  cue.strength = number("m");
  cue.fadeIn *= number("a"), cue.hold *= number("s"), cue.fadeOut *= number("r");
  if (!scene.vexxEffects || object == scene.vexxEffects->object) {
    if (scene.vexx && scene.vexx->face)
      scene.vexx->face->Start(cue, 0);
    return;
  }
  if (!scene.reactions)
    return;
  const auto character = scene.reactions->CharacterOf(object);
  if (!character)
    return;
  if (scene.creatures) {
    for (auto& show : scene.creatures->shows)
      if (show.object == object && show.face) {
        if (std::all_of(cue.targets.begin(), cue.targets.end(), [&](std::size_t t) { return t < show.face->Targets().targets.size(); }))
          show.face->Start(cue, 0);
        return;
      }
  }
  if (*character >= scene.movements.size() || !scene.movements[*character].expressions)
    return;
  auto& face = scene.movements[*character].expressions->face;
  if (std::all_of(cue.targets.begin(), cue.targets.end(), [&](std::size_t t) { return t < face.Targets().targets.size(); }))
    face.Start(cue, 0);
}

// The event "jfeat": the camera for fights, and small movements while he stands
void ChangeFeatures(Scene& scene, std::uint32_t actions) {
  constexpr std::uint32_t kFight = 1, kNoFight = 2, kTwitch = 4, kNoTwitch = 8;
  if ((actions & (kFight | kNoFight)) != 0)
    scene.hasFightCamera = (actions & kFight) != 0;
  if (scene.vexx && (actions & (kTwitch | kNoTwitch)) != 0)
    scene.vexx->play.LetTwitch((actions & kTwitch) != 0);
}

// ManageBattleCam in PlayerObject.cpp: near enemies, the camera is a little farther away. Also tells it where the things are that links let it show.
void PrepareCamera(Scene& scene) {
  if (!scene.vexx || !scene.reactions)
    return;
  constexpr float kNear = 11.5f, kMargin = 1.5f; // in each direction
  constexpr std::uint32_t kEnemy = 32;
  vexxed::Play& play = scene.vexx->play;
  const auto& links = scene.reactions->Links();
  const vexxed::Vector place = play.Get().position;
  bool isFight = false;
  if (scene.hasFightCamera && scene.creatures && play.Get().health > 0) {
    const auto& [all, shows] = std::tie(scene.creatures->all, scene.creatures->shows);
    for (std::size_t i = 0; i < shows.size() && !isFight; ++i) {
      const auto& object = scene.links->objects[shows[i].object];
      const vexxed::Vector way = vexxed::vector_math::operator-(all.Get(i).position, place);
      isFight = (object.kinds.value_or(object.type ? object.type->kinds : 0) & kEnemy) != 0 && links.Get(shows[i].object).IsActive() && !all.Get(i).IsGone() &&
                std::fabs(way[0]) < kNear && std::fabs(way[1]) < kNear && std::fabs(way[2]) < kNear;
    }
  }
  play.Camera().SetMargin(isFight ? kMargin : 0);
  if (!isFight)
    play.Camera().ReleaseAll();
  play.Camera().MoveKept([&](std::size_t object) { return links.Get(object).position; });
}

// The event names a file with "$\\" in front of the folder "data".
std::string PerformanceName(const vexxed::LinkParameters& parameters) {
  std::string name = vexxed::CleanFileName(parameters.Text("name"));
  if (const std::size_t root = name.find("data\\"); root != std::string::npos)
    name.erase(0, root);
  return name;
}

// The recordings that links can start. When they do, the files of the game are closed again.
void LoadPerformances(vexxed::GameFiles& files, Scene& scene) {
  for (const auto& object : scene.links->objects)
    for (const auto& link : object.links.All())
      for (const auto& event : link.events) {
        if (event.kind != vexxed::EventKind::PlayPerformance || event.parameters.Integer("a") != 0)
          continue;
        const std::string name = PerformanceName(event.parameters);
        std::string error;
        const auto file = files.Read(name, error);
        if (auto performance = file ? vexxed::Performance::Parse(*file, error) : std::nullopt)
          scene.performances[name] = std::move(*performance);
        else
          std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
      }
}

// PlayPerformanceGroup and StopPerformanceGroup. The game uses one performance, and in it only Vexx moves: his first way out of the Hall of Heroes.
void Perform(Scene& scene, const vexxed::LinkParameters& parameters) {
  if (!scene.vexx)
    return;
  const auto found = scene.performances.find(PerformanceName(parameters));
  const bool starts = parameters.Integer("a") == 0 && found != scene.performances.end();
  scene.vexx->play.Perform(starts && !scene.hasGivenStart ? std::optional(found->second) : std::nullopt);
}

// Lets the objects of the level react: `objects` and `characters` are their numbers for each model and character. Without
// this, the level can still be shown.
void LoadReactions(vexxed::GameFiles& files, TextureCache& cache, const std::vector<std::vector<std::size_t>>& objects,
                   const std::vector<std::vector<std::size_t>>& characters, const std::vector<PlacedSolid>& solids,
                   const vexxed::LevelLinks::SavedValues& saved, Scene& scene) {
  scene.effects = std::make_unique<vexxed::ParticleEffects>();
  LoadPerformances(files, scene);
  const auto setMode = [&scene](std::size_t character, const vexxed::LinkedLevel::Mode& mode) {
    const auto animation = scene.otherAnimations.find(mode.animation);
    auto& movement = scene.movements[character];
    if (animation == scene.otherAnimations.end() || animation->second.bones != scene.levelCharacters[character].character.bones.size())
      return;
    movement.animation = animation->second;
    movement.speed = mode.speed;
    movement.repeats = mode.repeats;
    movement.backwards = mode.backwards;
    movement.carried = mode.carried;
    if (movement.expressions) {
      movement.expressions->clip = {};
      movement.expressions->before = 0;
      movement.expressions->seconds = scene.seconds;
      if (!mode.expressions.empty()) {
        if (const auto expr = scene.otherExpressions.find(mode.expressions);
            expr != scene.otherExpressions.end() && expr->second.modelTargets == movement.expressions->face.Targets().targets.size())
          movement.expressions->clip.expression = expr->second;
      }
    }
    movement.file = mode.animation;
    movement.started = scene.seconds;
    movement.before = 0;
  };
  scene.reactions = std::make_unique<vexxed::LevelReactions>(vexxed::LevelReactions::Scene{
      *scene.links, scene.level, scene.levelCharacters, scene.solids, *scene.effects, scene.flashes,
      [&scene](std::size_t character) -> const std::vector<vexxed::Matrix>& { return scene.movements[character].bones; }, setMode,
      [&scene](const std::string& level, const std::string& entrance) { scene.door = Scene::Door{level, entrance}; }, saved,
      [&scene](std::size_t object, const vexxed::LinkEvent& event, const vexxed::Matrix& place) { StrikeVexx(scene, object, event, place); },
      [&scene](std::size_t object, const vexxed::LinkEvent& event) { SpawnThing(scene, object, event, false); },
      [&scene](std::size_t object, const vexxed::LinkEvent& event) { SpawnThing(scene, object, event, true); },
      [&scene](std::size_t object, const std::shared_ptr<const vexxed::LinkedLevel::Type>& type) {
        if (scene.creatures)
          scene.creatures->becoming.emplace_back(object, type);
      },
      [&scene](std::size_t object, const std::string& message, std::size_t subject) {
        if (!scene.vexx)
          return;
        if (message == "MakePlayerRunAI") // to the region that begins the scene; this is its name
          if (const std::size_t goal = FindObject(*scene.links, "Your Mom"); goal != vexxed::LinkedLevel::kNone)
            scene.vexxRuns = Scene::Run{scene.links->objects[goal].position};
        if (message == "ReleasePlayer" || message == "ThrowPlayer") // CPlayerObject::HandleMessage case 9
          scene.reactions->Links().SetSaved("data\\history\\game.hst", 66, -10);
        scene.smallGame.HearMessage(object, message);
        if (!scene.creatures)
          return;
        const vexxed::Prey prey = VexxAsPrey(scene.vexx->play.Get());
        for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i)
          if (scene.creatures->shows[i].object == object && scene.creatures->all.Get(i).IsSumo() && message == "Entered" && subject == scene.vexxEffects->object)
            scene.reactions->Links().SetSaved("data\\history\\game.hst", 127, 1); // CSumo::HandleHey: Vexx has been in the ring
        for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i)
          if (scene.creatures->shows[i].object == object)
            scene.creatures->all.Hear(i, message, &prey, subject == vexxed::LinkedLevel::kNone || subject == scene.vexxEffects->object);
      },
      scene.menus ? scene.menus : scene.menusOnTop,
      [&scene](const vexxed::LevelLinks::Output::VexxOrder& order) {
        using namespace vexxed::vector_math;
        constexpr float kRadians = 3.14159265f / 180;
        if (!scene.vexx)
          return;
        vexxed::Play& play = scene.vexx->play;
        if (order.position || order.degrees)
          play.Put(order.position.value_or(play.Get().position), order.degrees ? *order.degrees * kRadians : play.Get().yaw);
        const vexxed::Vector back = play.Get().Forward() * -1, up{0, 1, 0}, right = Cross(up, back);
        vexxed::Vector speed = play.Get().LinkSpeed();
        bool changesSpeed = false;
        const vexxed::Vector axes[] = {right, up, back};
        for (std::size_t i = 0; i < 3; ++i)
          if (order.speed[i]) {
            speed = speed + axes[i] * (*order.speed[i] - Dot(speed, axes[i]));
            changesSpeed = true;
          }
        for (std::size_t i = 0; i < 3; ++i) {
          speed[i] = order.worldSpeed[i].value_or(speed[i]);
          changesSpeed = changesSpeed || order.worldSpeed[i];
        }
        if (order.isHeld)
          play.SetSpeed({});
        else if (changesSpeed)
          play.SetLinkSpeed(speed);
        if (order.isHeld)
          play.Stay();
        if (order.isSeated)
          play.StaySeated();
        if (order.passes)
          play.PassThrough();
        if (order.floats)
          play.Float();
        if (order.knock)
          play.Knock(scene.vexx->settings, play.Get().position - *order.knock, order.knock);
        else if (order.push != vexxed::Vector{})
          play.Throw(order.push);
        if (order.flight) {
          if (play.Get().action == vexxed::Vexx::Action::GetSwim)
            play.ChangePower("fall"); // grants Power::Swim so CVelocityLinkEvent launches him in igloo_inside_bak
          if (order.flight->isArc) {
            const float gravity = vexxed::vexx_body::kGravity * scene.vexx->settings.gravity;
            play.Throw(vexxed::SpeedToReach(order.flight->to - play.Get().position, order.flight->seconds, gravity) - play.Get().velocity);
          } else {
            play.SetSpeed(order.flight->velocity);
          }
        }
        if (order.carry != vexxed::Vector{})
          play.Push(order.carry);
        if (order.lockTime > 0)
          play.LockAirControl(order.lockTime);
        if (order.health && *order.health <= 0)
          play.Kill(scene.vexx->settings);
        else if (order.health)
          play.SetHealth(std::min(*order.health, vexxed::Vexx::kMostHealth));
      },
      [&scene](std::size_t object, float amount, vexxed::HarmKind kind) {
        if (!scene.vexx)
          return false;
        scene.vexx->play.SetShockAlwaysHurts(vexxed::ShockAlwaysHurtsIn(scene.levelFile));
        return scene.vexx->play.Harm(scene.vexx->settings, scene.reactions->Links().Get(object).position, amount, kind, [] { return AnyNumber(0, 1); });
      },
      [&scene](std::size_t object, float amount) {
        if (!scene.creatures)
          return;
        const auto& shows = scene.creatures->shows;
        const auto show = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == object; });
        if (show != shows.end())
          scene.creatures->all.Burn(static_cast<std::size_t>(show - shows.begin()), amount);
      },
      [&scene](std::size_t object, const vexxed::Vector& speed) {
        if (!scene.creatures)
          return;
        const auto& shows = scene.creatures->shows;
        const auto show = std::find_if(shows.begin(), shows.end(), [&](const auto& one) { return one.object == object; });
        if (show != shows.end())
          scene.creatures->all.Push(static_cast<std::size_t>(show - shows.begin()), speed);
      },
      [&scene](float health) {
        if (scene.vexx)
          scene.vexx->play.SetHealth(std::min(scene.vexx->play.Get().health + health, vexxed::Vexx::kMostHealth));
      },
      [&scene](const std::string& mode) {
        if (!scene.vexx)
          return;
        vexxed::Play& play = scene.vexx->play;
        if (static std::set<std::string> told; !vexxed::KnowsLinkMode(mode) && told.insert(mode).second)
          std::fprintf(stderr, "WARNING: a link wants something of Vexx that the port does not do. Change mode: %s\n", mode.c_str());
        play.ChangePower(mode);
        play.Pose(mode);
        play.Sit(mode);
        if (vexxed::SameName(mode, "activate_shaman"))
          play.Celebrate();
        else if (vexxed::SameName(mode, "pulse_jump")) // through a door above him
          play.JumpHigh(scene.vexx->settings);
        else if (vexxed::SameName(mode, "jump"))
          play.Jump(scene.vexx->settings);
        else if (mode.size() > 8 && vexxed::SameName(mode.substr(0, 8), "sundial_"))
          play.Balance(vexxed::SameName(mode, "sundial_turn_right") ? 1 : vexxed::SameName(mode, "sundial_turn_left") ? -1 : 0);
        else if (vexxed::SameName(mode, "fake_run"))
          play.FakeRun(true);
        else if (vexxed::SameName(mode, "idle"))
          play.Idle();
        else if (vexxed::SameName(mode, "fall"))
          play.Fall();
        else if (vexxed::SameName(mode, "shocked"))
          play.Shock();
      },
      [&scene] { return scene.vexx ? vexxed::ModeName(scene.vexx->play.Get().action) : std::string_view(); },
      [&scene](std::size_t object, const vexxed::LinkEvent& event) {
        if (event.kind == vexxed::EventKind::TimeWarp)
          scene.time.Start(event.parameters);
        else if (vexxed::PictureEffects::Handles(event.kind))
          scene.pictureEffects.Handle(event);
        else if (event.kind == vexxed::EventKind::Checkpoint)
          KeepCheckpoint(scene, object);
        else if (event.kind == vexxed::EventKind::Countdown)
          scene.countdowns.Handle(object, event.parameters);
        else if (event.kind == vexxed::EventKind::DisplayMessage)
          scene.texts.Show(event.parameters);
        else if (event.kind == vexxed::EventKind::MorphExpression)
          ShowExpression(scene, object, event.parameters);
        else if (event.kind == vexxed::EventKind::VexxConstraint) {
          if (scene.vexx)
            scene.vexx->play.Allow(event.parameters.Bits("a"), event.parameters.Bits("d"));
        } else if (event.kind == vexxed::EventKind::VexxAirControlLock) {
          if (scene.vexx)
            scene.vexx->play.LockAirControl(static_cast<float>(event.parameters.Number("time")));
        } else if (event.kind == vexxed::EventKind::VexxTimer) {
          if (scene.vexx && event.parameters.Integer("k") == 1) // nothing in the game uses its second clock
            scene.vexx->play.ChangeAir(event.parameters.Integer("a"), static_cast<float>(event.parameters.Number("t")));
        } else if (event.kind == vexxed::EventKind::VexxFeatures)
          ChangeFeatures(scene, event.parameters.Bits("a"));
        else if (event.kind == vexxed::EventKind::Mesh)
          ChangeLook(scene, event.parameters.Text("fi"));
        else if (event.kind == vexxed::EventKind::Set)
          SetVexx(scene, event.parameters);
        else if (event.kind == vexxed::EventKind::PlayPerformance)
          Perform(scene, event.parameters);
        else if (event.kind == vexxed::EventKind::ScreenShake)
          scene.shakes.Start(event.parameters, scene.reactions->Links().Get(object).position, AnyNumber);
        else if (event.kind == vexxed::EventKind::Rumble)
          scene.rumble.Start(event.parameters, scene.reactions->Links().Get(object).position, scene.vexx->play.Get().position);
        else if (event.kind == vexxed::EventKind::RumbleActivate)
          scene.rumble.Handle(event.parameters);
        else if (event.kind == vexxed::EventKind::Camera && scene.shots)
          HandleCamera(scene, object, event);
        else if (scene.stage)
          scene.stage->Handle(object, event);
      },
      [&scene](std::size_t object) { return CountStuns(scene, object); },
      [&scene](std::size_t owner, const std::string& file, const vexxed::Vector& place) {
        if (scene.creatures)
          scene.births.push_back({owner, file, place});
      },
      [&scene](std::size_t object, const vexxed::Vector& place) {
        if (scene.vexxEffects && object == scene.vexxEffects->object) {
          scene.vexxRuns = Scene::Run{place};
        } else if (scene.creatures) {
          for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i)
            if (scene.creatures->shows[i].object == object)
              scene.creatures->all.CommandTo(i, place);
        }
      }});
  if (scene.firstValues)
    scene.reactions->Links().SetFirstValues(scene.firstValues);
  scene.reactions->Links().SetPassingValues(scene.passingValues);
  scene.reactions->Links().SetLanguage(scene.language);
  for (std::size_t i = 0; i < objects.size(); ++i)
    scene.reactions->AddModels(i, objects[i]);
  for (std::size_t i = 0; i < characters.size(); ++i)
    scene.reactions->AddCharacters(i, characters[i]);
  for (const PlacedSolid& solid : solids)
    scene.reactions->AddSolid(solid.object, solid.number, solid.isGhost);
  scene.reactions->LoadEffects(EffectFiles(files, cache));
}

void UpdateReactions(Scene& scene, float passed, const Mtx& view) {
  const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Movement);
  std::optional<vexxed::LevelReactions::Vexx> vexx;
  if (scene.vexx && scene.vexxEffects)
    vexx.emplace(vexxed::LevelReactions::Vexx{scene.vexx->play.Get(), scene.vexx->play.Place(), scene.vexxEffects->object,
                                               &scene.levelCharacters[scene.vexx->number].character, &scene.vexxEffects->bones, vexxed::Invert(ToMatrix(view)).value_or(vexxed::kNoChange)});
  scene.reactions->Update(passed, vexx ? &*vexx : nullptr, scene.sky.DayFraction());
  if (const auto day = scene.reactions->Links().TakeDay()) // Vexx turns a sundial
    scene.sky.SetDayFraction(*day);
  if (scene.reactions->Carried() && vexx) {
    if (const auto carrier = scene.reactions->CarrierSolid())
      scene.vexx->play.Carry(*scene.reactions->Carried(), &scene.solids, *carrier);
    else
      scene.vexx->play.Carry(*scene.reactions->Carried());
    for (auto& place : scene.levelCharacters[scene.vexx->number].places) // MoveVexx was before
      place = scene.vexx->play.Place();
  }
  if (scene.vexx && scene.reactions->Links().IsTouchedByVexx())
    scene.vexx->play.Touch();
  if (scene.vexx && scene.reactions->Shoves().empty())
    scene.vexx->play.EndShove();
  for (const auto& [object, way, along] : scene.reactions->Shoves()) {
    if (scene.vexx->play.Shove(scene.solids, way) && scene.links->objects[object].crushes) // HandleBeingCrushed
      scene.vexx->play.Harm(scene.vexx->settings, scene.vexx->play.Get().position, 1, vexxed::HarmKind::Crushed, [] { return AnyNumber(0, 1); });
    if (along)
      scene.vexx->play.TakeAlong(*along);
  }
  // Where the camera is, or Vexx: GetListenerPosition in sounds_tail.cpp
  if (scene.sounds) {
    scene.sounds->mixer.SetUnderwater(scene.solids.FindWater(CameraPosition(view)) != nullptr);
    const bool isNight = Scene::Sounds::IsNight(scene.sky.DayFraction());
    if (isNight != scene.sounds->isNightMusic) {
      scene.sounds->isNightMusic = isNight;
      if (const auto target = isNight ? scene.sounds->nightMusic : scene.sounds->dayMusic)
        scene.sounds->level.SwitchAmbientMusic(*target);
    }
  }
  scene.reactions->UpdateSounds({vexx ? vexx->body.position : CameraPosition(view), {view[0][0], view[0][1], view[0][2]}});
}

} // namespace vexxed
