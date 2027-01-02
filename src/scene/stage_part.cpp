#include "scene/stage_part.hpp"

#include "animation/pose.hpp"
#include "collision/solid_model.hpp"
#include "files/character.hpp"
#include "files/model.hpp"
#include "menu/mods_page.hpp" // ToFontLetters
#include "player/find_water.hpp"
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

void UpdateHud(Scene& scene, float passed) {
  const auto& vexx = scene.vexx->play.Get();
  vexxed::HudValues values;
  values.hasMessage = scene.stage && scene.stage->HasMessage();
  if (scene.reactions) {
    const auto saved = [&](int item) { return scene.reactions->Links().Saved(kGameValues, item); };
    std::tie(values.hearts, values.jars, values.shards, values.lives) = std::tuple(saved(kHearts), saved(kJars), saved(kShards), saved(kLives));
  }
  if (scene.reactions) {
    // CPowerBar::Update. The points of a combo add up for as long as a creature cannot move because of his blows.
    auto& links = scene.reactions->Links();
    values.mostPower = links.Saved(kGameValues, kMostPower);
    const int collected = links.Saved(kGameValues, kNewPower);
    values.newPower = std::max(collected - std::exchange(scene.collectedPower, collected), 0);
    values.power = std::min(links.Saved(kGameValues, kPower) + values.newPower, values.mostPower);
    links.SetSaved(kGameValues, kPower, values.power);
    if (collected > 0 && CountStuns(scene, vexxed::LinkedLevel::kNone).creatures == 0) {
      links.SetSaved(kGameValues, kNewPower, 0);
      scene.collectedPower = 0;
    }
  }
  values.health = vexx.health;
  if (const auto air = vexx.AirLeft())
    values.air = {(*air)[0], (*air)[1]};
  values.isHidden = scene.stage && scene.stage->HasBars();
  values.hasTouchButtons = scene.hasTouchButtons;
  if (scene.stage)
    scene.stage->MakeRoomForTouch(scene.hasTouchButtons);
  scene.hud->Update(values, passed);
  scene.hud->Draw();

  for (const auto& [owner, name] : scene.countdowns.Update(passed)) {
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::Countdown;
    trigger.name = name;
    if (scene.reactions)
      scene.reactions->Tell(owner, trigger);
  }
  if (scene.countdowns.TakeTick() && scene.sounds && !scene.hasSilentClock)
    scene.sounds->player.Play(kTick);
  scene.hud->Draw(scene.countdowns.Get());
  scene.texts.Update(passed);
  scene.hud->Draw(scene.texts.Get());
    scene.hud->Draw(scene.smallGame.Points());
}

// autospawnadministrator.atr: "LetterBoxOn" and "LetterBoxOff". The bars take the controller away from Vexx.
void FollowBars(Scene& scene, bool hasBars) {
  constexpr float kUntilListens = 0.5f;
  scene.vexx->play.LetTwitch(!hasBars);
  scene.listensIn = hasBars ? 0 : kUntilListens;
  if (hasBars && scene.reactions)
    scene.reactions->Links().LetVexxListen(false);
}

// The camera, texts and buttons of scenes, after the links. `view`: changed if a scene has the camera
// `real` is the time for the player, who reads the texts at the usual speed when the level is slow.
void UpdateStage(Scene& scene, const vexxed::CameraControls& controls, float passed, float real, Mtx view) {
  using namespace vexxed;
  const vexxed::Vexx& body = scene.vexx->play.Get();
  if (scene.stage) {
    namespace Button = MenuButton;
    const std::uint32_t pressed = controls.menu & ~scene.heldButtons;
    const int choice = (pressed & Button::kY) != 0 ? 1 : (pressed & Button::kX) != 0 ? 2 : (pressed & Button::kA) != 0 ? 3 : (pressed & Button::kB) != 0 ? 4 : 0;
    const bool hadController = scene.stage->HasController();
    if (scene.reactions) {
      const int world = scene.reactions->Links().Saved(kGameValues, kWorld);
      scene.stage->SetWorld(world);
      scene.stage->SetTitle(scene.world ? ToFontLetters(scene.world->title) : std::string());
      scene.vexx->play.SetWorld(world);
    }
    if (const bool hasBars = scene.stage->WantsBars(); std::exchange(scene.hadBars, hasBars) != hasBars)
      FollowBars(scene, hasBars);
    if (scene.listensIn > 0 && (scene.listensIn -= passed) <= 0 && scene.reactions)
      scene.reactions->Links().LetVexxListen();
    for (const Messages::Told& told : scene.stage->Update(real, {(controls.menu & Button::kA) != 0, (pressed & Button::kA) != 0, choice})) {
      LinkTrigger trigger;
      trigger.kind = CauseKind::Message;
      trigger.number = told.answer;
      if (told.object)
        scene.reactions->Tell(*told.object, trigger);
      else
        scene.reactions->TellAll(trigger);
    }
    if (hadController && !scene.stage->HasController() && !scene.stage->WantsBars())
      scene.reactions->Links().LetVexxListen(); // also if a scene had taken the controller away before the text
  }
  scene.heldButtons = controls.menu;
  scene.vexx->isSwallowed = scene.vexx->isSwallowed && scene.vexx->play.Get().IsDying();
  if (scene.HidesVexx() || scene.vexx->isSwallowed)
    scene.levelCharacters[scene.vexx->number].places.clear();
  if (!scene.shots)
    return;
  using namespace vector_math;
  const Matrix usual = scene.vexx->play.View();
  const Vector ahead{-usual[2][0], -usual[2][1], -usual[2][2]};
  const Vector eye = FlyingCamera::FromView(usual, 1).eye;
  const CameraShots::Shot own{eye, eye + ahead * Length(body.position - eye), 0, static_cast<float>(scene.Graphics().fieldOfView)};
  const Vector followed = scene.cameraFocus ? scene.reactions->Links().Get(*scene.cameraFocus).position : body.position;
  auto shot = scene.shots->Update(scene.time.ForCameras(), scene.reactions->Links(), own, {followed, &scene.solids, scene.vexx->play.Camera().Stands(), !scene.vexx->play.FollowsNobody()});
  if (const auto end = scene.shots->TakeEnd())
    scene.vexx->play.Camera().GoOnFrom(*end);
  PrepareCamera(scene);
  if (scene.cameraFocus)
    scene.vexx->play.SetFocus(scene.reactions->Links().Get(*scene.cameraFocus).position);
  if (scene.steeringObject) {
    const vexxed::Matrix& place = scene.reactions->Links().Get(*scene.steeringObject).place;
    scene.vexx->play.SetSceneYaw(std::atan2(-place[0][2], -place[2][2])); // cameras look the other way than Vexx
  } else {
    scene.vexx->play.SetSceneYaw(shot ? std::optional(std::atan2(shot->eye[0] - shot->lookAt[0], shot->eye[2] - shot->lookAt[2])) : std::nullopt);
  }
  if (!scene.shakes.IsEmpty()) {
    if (!shot)
      shot = own;
    const Matrix now = shot->View();
    const auto [right, up] = scene.shakes.Update(passed, shot->eye, AnyNumber);
    const float strength = static_cast<float>(scene.Graphics().shake) / 100;
    shot->lookAt = shot->lookAt + (Vector{now[0][0], now[0][1], now[0][2]} * right + Vector{now[1][0], now[1][1], now[1][2]} * up) * strength;
  }
  if (shot)
    SetUpInnerCamera(shot->View(), FarthestView(scene), view, shot->fieldOfView);
}

} // namespace vexxed
