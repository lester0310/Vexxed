#include "app/draw_frame.hpp"

#include "app/menu_part.hpp"
#include "movies/movie_screen.hpp"
#include "scene/characters.hpp"
#include "scene/creature_looks.hpp"
#include "scene/creature_things_part.hpp"
#include "scene/draw_scene.hpp"
#include "scene/reactions_part.hpp"
#include "scene/stage_part.hpp"
#include "scene/vexx_part.hpp"
#include "video/camera.hpp"
#include "video/fog.hpp"
#include "video/picture.hpp"
#include "video/picture_effects.hpp"
#include "video/shine.hpp"
#include "video/text.hpp"

#include <dolphin/gx.h>

namespace vexxed {

void SetUpLevelCamera(const Options& options, Scene& scene, float degrees, const vexxed::CameraControls& controls,
                      float passed, Mtx view) {
  if (controls.reset)
    scene.flying.reset();
  if (!scene.flying) {
    std::optional<vexxed::FlyingCamera> camera;
    if (options.inside) {
      constexpr float kEyes = 1.5f; // a little higher than Vexx
      const auto& [x, y, z] = scene.start->position;
      camera = vexxed::FlyingCamera{{x, y + kEyes, z}, scene.start->degrees + 180 + degrees};
    } else {
      vexxed::SetUpCamera(scene.levelLow, scene.levelHigh, degrees, view, 10);
      if (!controls.IsActive())
        return;
      vexxed::Matrix matrix;
      for (std::size_t row = 0; row < 3; ++row)
        std::copy_n(view[row], 4, matrix[row].data());
      camera = vexxed::FlyingCamera::FromView(matrix, std::max(LevelSize(scene) / 6, 10.0f));
    }
    if (controls.IsActive())
      scene.flying = camera;
    else
      vexxed::SetUpInnerCamera(camera->View(), FarthestView(scene), view);
  }
  if (scene.flying) {
    constexpr float kRadius = 0.3f; // that of Vexx's head; also farther than the nearest thing the camera shows
    const auto before = scene.flying->eye;
    scene.flying->Move(controls, passed);
    if (scene.wallsStopCamera) {
      const auto& after = scene.flying->eye;
      scene.flying->eye = scene.solids.Slide(before, {after[0] - before[0], after[1] - before[1], after[2] - before[2]}, kRadius);
    }
    vexxed::SetUpInnerCamera(scene.flying->View(), FarthestView(scene), view);
  }
}

float DrawScene(const Options& options, Scene& scene, long frame, float seconds, const vexxed::CameraControls& controls,
                float passed) {
  if (scene.movie) {
    if (controls.confirm)
      scene.movie->player->Skip();
    scene.movie->player->Update(options.screenshot.empty() ? passed : 0);
    vexxed::DrawMovie(*scene.movie->player);
    return 1.0f;
  }
  const float real = passed;
  passed = scene.time.Advance(real);
  seconds -= scene.time.Lost();
  const float degrees = options.turn + std::fmod(static_cast<float>(frame) / 60 * options.turnSpeed, 360.0f);
  if (scene.model)
    vexxed::DrawModel(*scene.model, scene.modelTextures, degrees, seconds);
  float tuneBrightness = scene.picture || scene.model || scene.character || scene.effect ? 1.0f : vexxed::LevelTuning{}.Factor();
  if (!scene.level.empty() || !scene.levelCharacters.empty()) {
    if (controls.changeWalls && (!scene.vexx || scene.isFlying)) { // while playing, this button attacks
      scene.wallsStopCamera = !scene.wallsStopCamera;
      std::printf("Walls %s the camera\n", scene.wallsStopCamera ? "stop" : "do not stop");
      std::fflush(stdout);
    }
    if (controls.changeModel && scene.vexx && scene.cheats) { // also while a scene has the controller
      scene.cheats->movieModel = !scene.cheats->movieModel;
      std::printf("Vexx has %s model\n", scene.cheats->movieModel ? "the movies'" : "his usual");
      std::fflush(stdout);
    }
    if (controls.changeTimes)
      scene.showsTimes = !scene.showsTimes;
    if (controls.changeView || (controls.look && (!scene.vexx || scene.isFlying)))
      ShowSolids(scene, !scene.showsSolids);
    if (controls.changePlaying && scene.vexx) {
      scene.isFlying = !scene.isFlying;
      if (scene.isFlying)
        scene.flying = vexxed::FlyingCamera::FromView(scene.vexx->play.View(), 10);
    }
    Mtx view;
    if (scene.vexx && !scene.isFlying) {
      vexxed::CameraControls own = scene.PlayerMovesVexx() ? controls : vexxed::CameraControls{};
      if (scene.shots && scene.shots->IsActive())
        own.turnRight = own.turnUp = own.degreesRight = own.degreesUp = 0;
      if (scene.shots)
        scene.shots->SetPlayerTurns(own.turnRight != 0 || own.degreesRight != 0);
      if (scene.reactions) {
        // The keys that move Vexx are a stick for the links, too, for example on a sundial.
        constexpr float kPushed = 0.5f;
        const std::uint32_t buttons = controls.menu | (controls.right > kPushed ? vexxed::MenuButton::kStickRight : controls.right < -kPushed ? vexxed::MenuButton::kStickLeft : 0) |
                                      (controls.attackHeld ? vexxed::MenuButton::kB | vexxed::MenuButton::kAny : 0); // it attacks on the console
        scene.reactions->Links().SetButtons({buttons & ~scene.linkButtons, scene.linkButtons & ~buttons, buttons});
        scene.linkButtons = buttons;
        scene.reactions->Links().SetStick(controls.right, controls.forward);
      }
      if (scene.vexxRuns)
        RunVexx(scene, own, passed);
      MoveVexx(scene, own, passed);
      vexxed::SetUpInnerCamera(scene.vexx->play.View(), FarthestView(scene), view, static_cast<float>(scene.Graphics().fieldOfView));
    } else {
      SetUpLevelCamera(options, scene, degrees, controls, passed, view);
    }
    if (scene.menus && scene.reactions)
      SetUpMenuCamera(scene, view);
    if (scene.path)
      vexxed::SetUpInnerCamera(scene.path->At(seconds).View(), FarthestView(scene), view);
    MoveCharacters(scene, seconds);
    scene.water.Update(scene.level, seconds);
    if (scene.creatures)
      PoseCreatures(scene, passed);
    if (scene.smallGame.Active() && !scene.isFlying)
      scene.smallGame.Update(scene, passed);
    if (scene.reactions && scene.vexx && !scene.menus && !scene.isFlying)
      UpdateLife(scene);
    if (scene.reactions) {
      scene.sky.MoveSuns(*scene.reactions, view);
      UpdateReactions(scene, passed, view);
    }
    if (scene.reactions && scene.vexx && !scene.menus)
      FindWay(scene);
    if (scene.creatures)
      UpdateThings(scene, passed);
    if (scene.reactions && scene.vexx && !scene.menus && !scene.isFlying && !scene.path)
      UpdateStage(scene, controls, passed, real, view);
    KeepDrawnCamera(scene, view);
    std::optional<vexxed::LevelLights> lights; // of this frame
    {
      const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Drawing);
      if (!scene.showsSolids && !scene.paintings.Empty() && scene.reactions) {
        std::array<f32, 7> projection;
        GXGetProjectionv(projection.data());
        const float fieldOfView = 2 * std::atan(1 / projection[3]) * (180 / 3.14159265f);
        const vexxed::Matrix camera = ToMatrix(view);
        if (scene.paintings.Draw(scene.reactions->Links(), scene.level, scene.levelCharacters, scene.effects.get(), camera, seconds))
          vexxed::SetUpInnerCamera(camera, FarthestView(scene), view, fieldOfView);
      }
      if (!scene.showsSolids)
        DrawBehind(scene, view, seconds);
      vexxed::SetFog(scene.reactions ? scene.reactions->Links().Fog() : scene.links ? scene.links->fog : vexxed::LevelFog());
      if (scene.reactions)
        vexxed::SetLights(*(lights = scene.reactions->Links().Lights()), view);
      if (scene.smallGame.Active() && scene.vexx)
        scene.smallGame.PlacePoints(scene.vexx->play.Get().position, view);
      DrawShadows(scene, lights ? &*lights : nullptr, view, seconds);
      if (!scene.showsSolids) {
        scene.sky.Draw(view, passed);
        vexxed::UseFog(vexxed::FogUse::Usual);
      }
      if (scene.cameFrom && !vexxed::LimitToFront(*scene.cameFrom, ToMatrix(view)))
        scene.cameFrom.reset();
      if (!scene.cameFrom)
        scene.left.reset();
      if (scene.cameFrom)
        scene.cut.Swap(scene.level);
      ShowHits(scene, passed);
      vexxed::DrawModels(scene.showsSolids ? scene.solidModels : scene.level, scene.levelCharacters, view, seconds, frame == 0 && !scene.cameFrom);
      vexxed::SetShines({}); // not in the other level, if a rift is open
      scene.hits.Restore(scene.levelCharacters);
      vexxed::LimitDrawing(std::nullopt);
      if (scene.cameFrom)
        scene.cut.Swap(scene.level);
    }
    if (scene.effects) {
      const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Effects);
      scene.effects->Update(passed, view);
      if (!scene.showsSolids)
        scene.effects->Draw(view, seconds, frame == 0);
    }
    vexxed::UseFog(vexxed::FogUse::None);
    if (scene.left && !scene.showsSolids)
      DrawLeft(scene, view, seconds);
    scene.pictureEffects.Update(passed);
    if (!scene.showsSolids)
      vexxed::DrawPictureEffects(scene.pictureEffects, real, scene.Graphics().hasBlur, scene.Graphics().bloom);
    if (scene.hud && !scene.isFlying && !scene.path)
      UpdateHud(scene, real);
    if (scene.widgets && !scene.isFlying && !scene.path && !scene.showsSolids)
      scene.widgets->Draw(real, false);
    for (const vexxed::ScreenFlash& flash : scene.flashes.Get())
      vexxed::DrawColor(flash.color, flash.StrengthFrom(CameraPosition(view)));
    scene.flashes.Update(real);
    if (scene.stage && !scene.isFlying && !scene.path)
      scene.stage->Draw();
    tuneBrightness = !scene.showsSolids ? (lights ? lights->Tuning().Factor() : vexxed::LevelTuning{}.Factor()) : 1.0f;
  }
  if (scene.character) {
    if (scene.animation)
      vexxed::MoveVertices(*scene.character, vexxed::PoseBones(*scene.character, *scene.animation, seconds),
                           scene.characterVertices,
                           MoveFace(scene.expressions, *scene.animation, vexxed::TimeIn(*scene.animation, seconds), seconds));
    // Turned by 180 degrees, because they face away from the camera
    vexxed::DrawCharacter(*scene.character, scene.characterVertices, scene.modelTextures, degrees + 180, seconds);
  }
  if (scene.effect) {
    auto& [number, handle, low, high] = *scene.effect;
    if (!scene.effects->World().Exists(handle)) // again and again
      handle = scene.effects->Start(number, vexxed::kNoChange);
    Mtx view;
    vexxed::SetUpCamera(low, high, degrees, view, 10);
    scene.effects->Update(passed, view);
    scene.effects->Draw(view, seconds, frame == 0);
  }
  if (scene.picture) {
    // The splash screen is stored as a square and fills the whole screen.
    const vexxed::Rectangle screen{0, 0, vexxed::kScreenWidth, vexxed::kScreenHeight};
    vexxed::DrawPicture(*scene.picture, options.texture.empty() ? screen : vexxed::FitOnScreen(*scene.picture));
  }
  if (scene.font) {
    constexpr float kMargin = 24;
    vexxed::TextStyle style;
    style.scale = 0.8f;
    const std::string wrapped = scene.font->Wrap(scene.text, (vexxed::kScreenWidth - 2 * kMargin) / style.scale);
    vexxed::PrintText(*scene.font, *scene.fontTexture, wrapped, kMargin, kMargin, style);
    tuneBrightness = vexxed::LevelTuning{}.Factor();
  }
  return tuneBrightness;
}

} // namespace vexxed
