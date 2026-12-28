#include "scene/characters.hpp"

#include "animation/pose.hpp"
#include "scene/assets.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace vexxed {

void AddCharacter(GameFiles& files, const Level::Object& object, LoadedCharacter loaded, std::vector<Matrix> places,
                  Scene& scene) {
  auto& [character, textures, targets] = loaded;
  Scene::Movement movement{std::nullopt, object.animationSpeed, object.repeats, {}, std::nullopt, object.animation, 0, 0, object.carried, object.backwards};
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
  if (movement.animation && (!object.expressions.IsEmpty() || object.blink) && targets) {
    Face face(std::move(*targets));
    LoadBlink(files, face, object.blink);
    auto clip = LoadFaceClip(files, face, object.expressions);
    movement.expressions = Scene::Expressions{std::move(face), std::move(clip)};
  }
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
    auto& [animation, speed, repeats, bones, expressions, file, started, before, carried, backwards] = scene.movements[i];
    if (!animation)
      continue;
    if (scene.reactions && scene.reactions->Rests(i))
      started += passed;
    else if (scene.reactions)
      started += passed * (1 - scene.reactions->AnimationSpeed(i));
    // At exactly its length, the animation would start again.
    const float since = (seconds - started) * speed;
    const float end = animation->Length() * 0.9999f;
    const float time = repeats ? TimeIn(*animation, since) : backwards ? std::max(end - std::min(since, end), 0.0f) : std::min(since, end);
    auto& placed = scene.levelCharacters[i];
    bones = PoseBones(placed.character, *animation, time, carried);
    if (scene.reactions) {
      if ((carried & 7u) != 0 && time > before && animation->bones > 0) {
        const auto prev = TakePose(*animation, before, 0);
        const auto curr = TakePose(*animation, time, 0);
        Vector rootDelta{};
        for (std::size_t axis = 0; axis < 3; ++axis)
          if ((carried & (1u << axis)) != 0 && (carried & (16u << axis)) == 0)
            rootDelta[axis] = curr[0].move[axis] - prev[0].move[axis];
        scene.reactions->ApplyRootMotion(i, rootDelta);
      }
      scene.reactions->PoseSolids(i, bones);
    }
    MoveVertices(placed.character, bones, placed.vertices, MoveFace(expressions, *animation, time, seconds));
    if (scene.reactions)
      scene.reactions->Animate(i, file, std::exchange(before, time), time);
  }
}

} // namespace vexxed
