#include "scene/characters.hpp"

#include "animation/pose.hpp"
#include "scene/assets.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace vexxed {

void AddCharacter(GameFiles& files, const Level::Object& object, const std::vector<std::uint8_t>& model, Character character,
                  std::vector<Matrix> places, TextureCache& cache, Scene& scene) {
  Scene::Movement movement{std::nullopt, object.animationSpeed, object.repeats, {}, std::nullopt, object.animation, 0, 0, object.carried};
  if (!object.animation.empty()) {
    std::string error;
    const auto data = files.Read(object.animation, error);
    movement.animation = data ? Animation::Parse(*data, error) : std::nullopt;
    if (movement.animation && movement.animation->bones != character.bones.size()) {
      movement.animation.reset();
      error = "it belongs to another model";
    }
    if (movement.animation)
      FindBox(character, *movement.animation, character.low, character.high);
    else
      std::fprintf(stderr, "WARNING: %s does not move, %s: %s\n", object.model.c_str(), object.animation.c_str(), error.c_str());
  }
  if (movement.animation && (!object.expressions.IsEmpty() || object.blink)) {
    if (auto face = LoadFace(object.model, model)) {
      LoadBlink(files, *face, object.blink);
      auto clip = LoadFaceClip(files, *face, object.expressions);
      movement.expressions = Scene::Expressions{std::move(*face), std::move(clip)};
    }
  }
  auto textures = LoadTextures(files, character.textureNames, cache);
  auto vertices = character.vertices;
  scene.levelCharacters.push_back({std::move(character), std::move(vertices), std::move(textures), std::move(places)});
  scene.movements.push_back(std::move(movement));
}

void MoveCharacters(Scene& scene, float seconds) {
  const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Animation);
  const float passed = seconds - std::exchange(scene.seconds, seconds);
  std::vector<bool> isCreature(scene.levelCharacters.size()); // PoseCreatures moves them
  if (scene.creatures)
    for (const auto& show : scene.creatures->shows)
      isCreature[show.character] = true;
  for (std::size_t i = 0; i < scene.levelCharacters.size(); ++i) {
    if (isCreature[i])
      continue;
    auto& [animation, speed, repeats, bones, expressions, file, started, before, carried] = scene.movements[i];
    if (!animation)
      continue;
    if (scene.reactions && scene.reactions->Rests(i))
      started += passed;
    else if (scene.reactions)
      started += passed * (1 - scene.reactions->AnimationSpeed(i));
    // At exactly its length, the animation would start again.
    const float since = (seconds - started) * speed;
    const float time = repeats ? TimeIn(*animation, since) : std::min(since, animation->Length() * 0.9999f);
    auto& placed = scene.levelCharacters[i];
    bones = PoseBones(placed.character, *animation, time, carried);
    if (scene.reactions)
      scene.reactions->PoseSolids(i, bones);
    MoveVertices(placed.character, bones, placed.vertices, MoveFace(expressions, *animation, time, seconds));
    if (scene.reactions)
      scene.reactions->Animate(i, file, std::exchange(before, time), time);
  }
}

} // namespace vexxed
