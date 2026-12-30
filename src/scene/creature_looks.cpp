#include "scene/creature_looks.hpp"

#include "animation/pose.hpp"
#include "collision/solid_model.hpp"
#include "files/character.hpp"
#include "files/model.hpp"
#include "player/find_water.hpp"
#include "player/vexx_modes.hpp"
#include "scene/assets.hpp"
#include "scene/characters.hpp"
#include "scene/creature_behavior.hpp"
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

#include <dolphin/gx.h>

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

// How a creature of this type behaves, with the lengths and ways of its animations. `files`: null if they all have been read
std::optional<vexxed::CreatureSettings> ReadCreature(vexxed::GameFiles* files, const vexxed::LinkedLevel::Object& object, const vexxed::LinkedLevel::Type& type,
                                                     const vexxed::Vector& scale, std::size_t bones, Scene& scene) {
  auto settings = type.creature ? vexxed::CreatureSettings::Read(*type.creature, object.creature ? &*object.creature : nullptr, scale[1]) : std::nullopt;
  if (!settings)
    return std::nullopt;
  if (settings->species == vexxed::Species::Mummy)
    for (const auto& other : scene.links->objects)
      if (other.type->creature && vexxed::SameFileName(other.type->file, vexxed::Creature::kBallFile))
        settings->ReadBall(*other.type->creature, other.type->scale[1]);
  std::string error;
  const auto readAll = [&](std::vector<vexxed::CreatureSettings::Clip>& clips, std::size_t bones, const vexxed::Vector& scale) {
    std::erase_if(clips, [&](auto& clip) {
      auto found = scene.otherAnimations.find(clip.file);
      if (found == scene.otherAnimations.end()) {
        const auto data = files ? files->Read(clip.file, error) : std::nullopt;
        auto animation = data ? vexxed::Animation::Parse(*data, error) : std::nullopt;
        if (!animation)
          return true;
        found = scene.otherAnimations.emplace(clip.file, std::move(*animation)).first;
      }
      const vexxed::Animation& animation = found->second;
      if (animation.bones != bones || animation.frames < 2)
        return true;
      clip.length = animation.Length();
      for (std::size_t frame = 0; frame < animation.frames; ++frame) {
        vexxed::Vector move = animation.keys[frame * bones].move;
        for (std::size_t axis = 0; axis < 3; ++axis)
          move[axis] = (move[axis] - animation.keys[0].move[axis]) * scale[axis];
        clip.way.push_back(move);
      }
      return false;
    });
  };
  for (auto& clips : settings->clips)
    readAll(clips, bones, scale);
  readAll(settings->approaching, 1, {1, 1, 1});
  return settings;
}

// The size of an object if it had this type
vexxed::Vector ScaleAs(const vexxed::LinkedLevel::Object& object, const vexxed::LinkedLevel::Type& type) {
  vexxed::Vector scale = object.scale;
  for (std::size_t i = 0; i < 3; ++i)
    scale[i] *= type.scale[i] / (object.type->scale[i] != 0 ? object.type->scale[i] : 1);
  return scale;
}

// Loads the facial expression clips of a creature whose model has morph targets.
void LoadCreatureFaces(vexxed::GameFiles& files, const vexxed::CreatureSettings& settings, vexxed::Face& face,
                       std::map<std::string, vexxed::FaceClip>& clips) {
  LoadBlink(files, face, settings.blink);
  for (const auto& modeClips : settings.clips)
    for (const auto& clip : modeClips)
      if (!clip.expressions.IsEmpty() && !clips.contains(clip.file))
        clips.emplace(clip.file, LoadFaceClip(files, face, clip.expressions));
}

void ResetCreatureShow(Scene::Creatures::Show& show, const vexxed::Vector& position, int returned) {
  show.clip = nullptr;
  show.transition = {};
  show.before = 0;
  show.pose.clear();
  show.old.clear();
  show.blended = 0;
  show.position = position;
  show.deadFor.reset();
  show.returned = returned;
  show.neck = 0;
  show.headAside = 0;
}

// Reads the creatures that move. `characters`: the objects of each one in `levelCharacters`
void LoadCreatures(vexxed::GameFiles& files, TextureCache& cache, const std::vector<std::vector<std::size_t>>& characters, Scene& scene) {
  if (!scene.links || !scene.reactions || !scene.vexxEffects)
    return;
  Scene::Creatures out;
  std::string error;
  for (std::size_t i = 0; i < characters.size(); ++i) {
    const auto& object = scene.links->objects[characters[i][0]];
    if (characters[i].size() != 1)
      continue;
    auto settings = ReadCreature(&files, object, *object.type, object.scale, scene.levelCharacters[i].character.bones.size(), scene);
    if (!settings)
      continue;
    constexpr float kRadians = 3.14159265f / 180;
    Scene::Creatures::Show show;
    show.object = characters[i][0];
    show.character = i;
    show.position = object.position;
    if (auto& expr = scene.movements[i].expressions) {
      show.face = std::move(expr->face);
      expr.reset();
      LoadCreatureFaces(files, *settings, *show.face, show.faceClips);
    }
    const std::size_t number = out.all.Add(std::move(*settings), object.position, object.degrees[1] * kRadians);
    if (const vexxed::LevelPath* const path = scene.links->RouteOf(characters[i][0])) {
      vexxed::Creature::Route route;
      for (const auto& point : path->Points())
        route.points.push_back(point.position);
      route.isRound = path->Kind() == vexxed::LevelPath::Type::Loop;
      out.all.SetRoute(number, std::move(route));
    }
    out.shows.push_back(std::move(show));
  }
  std::printf("Creatures: %zu that move\n", out.shows.size());
  if (out.shows.empty())
    return;
  out.all.SetWays(&scene.links->ways);
  // What they can become: read once here, so that the game does not stop for a moment later.
  for (const auto& [name, type] : scene.links->laterTypes) {
    auto loaded = LoadSkinnedModel(files, type->model, cache, error);
    if (!loaded) {
      std::fprintf(stderr, "WARNING: %s is missing: %s\n", type->model.c_str(), error.c_str());
      continue;
    }
    auto laterSettings = ReadCreature(&files, scene.links->objects[0], *type, {1, 1, 1}, loaded->character.bones.size(), scene); // only its animations
    std::map<std::string, vexxed::FaceClip> laterClips;
    std::optional<std::pair<vexxed::FaceClip::Cue, vexxed::BlinkNames>> laterBlink;
    if (loaded->targets && laterSettings) {
      vexxed::Face temp(*loaded->targets);
      LoadCreatureFaces(files, *laterSettings, temp, laterClips);
      if (laterSettings->blink) {
        const auto blinkClip = LoadFaceClip(files, temp, {{}, {laterSettings->blink->cue}});
        if (!blinkClip.cues.empty())
          laterBlink.emplace(blinkClip.cues[0], *laterSettings->blink);
      }
    }
    out.later.emplace(type.get(), Scene::Creatures::Later{std::move(loaded->character), std::move(loaded->textures),
                                                          std::move(loaded->targets), std::move(laterBlink), std::move(laterClips)});
  }
  for (std::size_t i = 0; i < characters.size(); ++i)
    if (const auto& type = scene.links->objects[characters[i][0]].type; scene.links->laterTypes.contains(type->file)) {
      std::optional<vexxed::ExpressionTargets> targets;
      std::map<std::string, vexxed::FaceClip> clips;
      for (const auto& show : out.shows)
        if (show.character == i && show.face) {
          targets = show.face->Targets();
          clips = show.faceClips;
          break;
        }
      out.later.try_emplace(type.get(), Scene::Creatures::Later{scene.levelCharacters[i].character, scene.levelCharacters[i].textures,
                                                                std::move(targets), std::nullopt, std::move(clips)});
    }
  out.things = std::make_unique<vexxed::CreatureThings>(*scene.links, scene.level, *scene.effects);
  std::vector<std::size_t> objects;
  for (const auto& show : out.shows)
    objects.push_back(show.object);
  out.things->Load(objects, EffectFiles(files, cache));
  scene.creatures = std::move(out);
}

// A creature gets the looks and the settings of this type. `yaw`: radians. False: it cannot
bool TurnInto(Scene& scene, std::size_t number, const std::shared_ptr<const vexxed::LinkedLevel::Type>& type, float yaw) {
  auto& creatures = *scene.creatures;
  auto& show = creatures.shows[number];
  auto& self = scene.links->objects[show.object];
  const auto later = creatures.later.find(type.get());
  if (later == creatures.later.end())
    return false;
  const auto& [character, textures, targets, blink, faceClips] = later->second;
  const vexxed::Vector scale = ScaleAs(self, *type);
  auto settings = ReadCreature(nullptr, self, *type, scale, character.bones.size(), scene);
  if (!settings)
    return false;
  self.scale = scale;
  self.type = type;
  creatures.all.Replace(number, std::move(*settings), self.position, yaw);
  if (scene.generators)
    scene.generators->ReplaceRecord(show.object, show.object);
  auto& placed = scene.levelCharacters[show.character];
  placed.character = character;
  placed.Rest();
  placed.textures = textures;
  show.face.reset();
  show.faceClips = faceClips;
  if (targets) {
    show.face.emplace(*targets);
    if (blink)
      show.face->SetBlink(blink->first, blink->second);
  }
  return true;
}

// Creatures that a link has changed into another type, mostly because the night begins or ends: they appear again where they began.
void ChangeCreatures(Scene& scene) {
  auto& creatures = *scene.creatures;
  for (const auto& [object, type] : std::exchange(creatures.becoming, {})) {
    const auto show = std::find_if(creatures.shows.begin(), creatures.shows.end(), [&](const auto& one) { return one.object == object; });
    const auto later = creatures.later.find(type.get());
    if (show == creatures.shows.end() || (later == creatures.later.end() && type != scene.links->objects[object].type))
      continue;
    const auto number = static_cast<std::size_t>(show - creatures.shows.begin());
    const auto& self = scene.links->objects[object];
    if (type == self.type) // its links say so when it dies
      show->deadFor = 0;
    if (creatures.all.Get(number).IsHarmless() || type == self.type)
      continue;
    constexpr float kRadians = 3.14159265f / 180;
    if (!TurnInto(scene, number, type, self.degrees[1] * kRadians))
      continue;
    if (self.isSpare)
      creatures.all.LetDieForever(number);
    creatures.things->Drop(object);
    scene.movements[show->character].bones.clear();
    ResetCreatureShow(*show, self.position, show->returned);
    scene.reactions->Renew(object);
  }
}

// Whether the picture may show a part of this ball; also a little beside the picture
bool IsInView(const vexxed::Matrix& view, const vexxed::Vector& place, float radius, int fieldOfView) {
  const vexxed::Vector seen = vexxed::Transform(view, place);
  const float depth = -seen[2] + radius;
  const float side = std::max(1.5f, std::tan(static_cast<float>(fieldOfView) / 2 * 3.14159265f / 180) * vexxed::PictureShape());
  return depth > 0 && std::fabs(seen[0]) < depth * side + radius && std::fabs(seen[1]) < depth + radius;
}

// Dead creatures come back where they began, after a while and only when nobody looks there.
void BringBackCreatures(Scene& scene, float passed) {
  constexpr float kNearest = 30, kRadians = 3.14159265f / 180;
  auto& creatures = *scene.creatures;
  const vexxed::Matrix view = scene.vexx->play.View();
  const auto isSeen = [&](const vexxed::Vector& place, float radius) {
    const vexxed::Vector seen = vexxed::Transform(view, place);
    return std::hypot(seen[0], seen[2]) < kNearest || IsInView(view, place, radius, scene.Graphics().fieldOfView);
  };
  for (std::size_t i = 0; i < creatures.shows.size(); ++i) {
    auto& show = creatures.shows[i];
    const auto& settings = creatures.all.Get(i).Settings();
    if (!show.deadFor || !creatures.all.Get(i).IsGone() || (settings.returns >= 0 && show.returned >= settings.returns))
      continue;
    *show.deadFor += passed;
    const auto& self = scene.links->objects[show.object];
    if (*show.deadFor < settings.returnsAfter || isSeen(self.position, settings.radius * 2))
      continue;
    creatures.all.Replace(i, vexxed::CreatureSettings(settings), self.position, self.degrees[1] * kRadians);
    creatures.things->Drop(show.object);
    scene.movements[show.character].bones.clear();
    ResetCreatureShow(show, self.position, show.returned + 1);
    scene.reactions->Renew(show.object);
  }
}

// HeadTrackCallBack in Sliph.cpp. `from`: where the neck begins, `parent`: the bone before it, `neck`: how far it is bent now
void BendNeck(const vexxed::Character& character, const vexxed::Creature::NeckBend& bend, const vexxed::Vector& from, const vexxed::Matrix& parent,
              float passed, float& neck, vexxed::Matrix& own) {
  constexpr float kPi = 3.14159265f, kMost = kPi / 3, kEachStep = 0.9f; // of the way is left after a step
  const auto up = [](const vexxed::Vector& way) { return std::atan2(way[1], std::hypot(way[0], way[2])); };
  const auto before = static_cast<std::size_t>(character.bones[vexxed::Creature::kNeckBone].parent);
  const float now = up(vexxed::Rotate(vexxed::Multiply(parent, vexxed::RestTurn(character.bones[before])), {0, 0, -1}));
  const float wanted = std::clamp(std::remainder(now - up(vexxed::vector_math::operator-(bend.to, from)), 2 * kPi), -kMost, kMost) + bend.more;
  neck += std::remainder(wanted - neck, 2 * kPi) * (1 - std::pow(kEachStep, passed * 60));
  const vexxed::Matrix bent = vexxed::BendAtRest(character, vexxed::Creature::kNeckBone, neck);
  for (std::size_t i = 0; i < 3; ++i)
    std::copy_n(bent[i].begin(), 3, own[i].begin());
}

// `turned`: from its model into the level
void TurnHead(const vexxed::Character& character, const vexxed::Creature::HeadTurn& head, const vexxed::Vector& from, const vexxed::Matrix& parent,
              const std::function<vexxed::Vector(const vexxed::Vector&)>& turned, float passed, float& down, float& aside, vexxed::Matrix& own) {
  constexpr float kPi = 3.14159265f, kEachStep = 0.9f; // of the way is left after a step
  const auto before = static_cast<std::size_t>(character.bones[head.bone].parent);
  const vexxed::Vector now = turned(vexxed::Rotate(vexxed::Multiply(parent, vexxed::RestTurn(character.bones[before])), {0, 0, -1}));
  const vexxed::Vector way = vexxed::vector_math::operator-(head.to, from);
  const auto rise = [](const vexxed::Vector& to) { return std::atan2(to[1], std::hypot(to[0], to[2])); };
  const auto side = [](const vexxed::Vector& to) { return std::atan2(to[0], to[2]); };
  const auto follow = [&](float& angle, float wanted, float most) {
    wanted = std::clamp(std::remainder(wanted, 2 * kPi), -most, most);
    angle += (wanted - angle) * (1 - std::pow(kEachStep, passed * 60));
  };
  follow(down, rise(now) - rise(way), head.mostUp);
  follow(aside, side(way) - side(now), head.mostAside);
  const vexxed::Matrix bent = vexxed::TurnAtRest(character, head.bone, down, aside, head.axis, head.ownsDown);
  for (std::size_t i = 0; i < 3; ++i)
    std::copy_n(bent[i].begin(), 3, own[i].begin());
}

void KeepDrawnCamera(Scene& scene, const Mtx view) {
  std::array<f32, 7> projection;
  GXGetProjectionv(projection.data());
  const float fieldOfView = 2 * std::atan(1 / projection[3]) * (180 / 3.14159265f);
  scene.drawnCamera = Scene::DrawnCamera{ToMatrix(view), static_cast<int>(std::ceil(fieldOfView))};
}

// How the creatures look at this moment
void PoseCreatures(Scene& scene, float passed) {
  const FrameTimes::Timer timer(scene.times, FrameTimes::Part::Animation);
  auto& [all, shows, things, later, becoming] = *scene.creatures;
  // Of the last picture: a scene places the camera of this one only later. A rift and a painting show a second view.
  const bool checkView = scene.drawnCamera && !scene.opening && scene.paintings.Empty();
  for (std::size_t i = 0; i < shows.size(); ++i) {
    auto& show = shows[i];
    const vexxed::Creature& creature = all.Get(i);
    const auto* const clip = creature.CurrentClip();
    const auto& state = scene.reactions->Links().Get(show.object);
    // From another camera than his, they can be near although he is far away.
    const bool isFar = !scene.path && !scene.isFlying && vexxed::vector_math::Length(vexxed::vector_math::operator-(creature.position, scene.vexx->play.Get().position)) > static_cast<float>(scene.Graphics().moveDistance);
    if (!clip || !state.IsActive() || (isFar && !show.pose.empty()))
      continue;
    const bool isNew = clip != show.clip;
    if (isNew) {
      const bool isHit = creature.Mode() == vexxed::CreatureMode::Stunned || creature.Mode() == vexxed::CreatureMode::StunnedHigh;
      show.old = isHit ? std::vector<vexxed::Animation::Key>() : std::move(show.pose);
      show.blended = 0;
      show.transition = creature.Settings().transitions.Between(show.clip ? show.clip->mode : "", clip->mode);
      show.clip = clip;
    }
    const vexxed::Animation& animation = scene.otherAnimations.at(clip->file);
    const float time = std::min(creature.ClipTime(), animation.Length() * 0.9999f);
    show.blended += passed;
    const float viewRadius = std::max(creature.Settings().radius * 3.0f, 3.0f);
    const bool offScreen = checkView && !show.pose.empty() && !IsInView(scene.drawnCamera->view, creature.position, viewRadius, scene.drawnCamera->fieldOfView);
    if (offScreen && creature.Settings().parts.empty()) {
      scene.reactions->Animate(show.character, clip->file, isNew ? 0 : show.before, std::max(time, 0.0001f));
      show.before = time;
      continue;
    }
    show.pose = vexxed::TakePose(animation, std::clamp(creature.PoseTime(), 0.0f, animation.Length() * 0.9999f));
    // The class Creature moves it already.
    show.pose[0].move[0] = animation.keys[0].move[0];
    show.pose[0].move[2] = animation.keys[0].move[2];
    if (creature.Settings().flies)
      show.pose[0].move[1] = animation.keys[0].move[1];
    if (!show.transition.IsOver(show.blended) && !show.old.empty())
      show.pose = vexxed::BlendPoses(show.old, show.pose, show.transition.Amount(show.blended));
    auto& placed = scene.levelCharacters[show.character];
    auto& movement = scene.movements[show.character];
    // Where a point of its model is in the level
    const auto placeOf = [&](vexxed::Vector point) {
      for (std::size_t axis = 0; axis < 3; ++axis)
        point[axis] *= state.scale[axis];
      point[1] += creature.Settings().ground;
      return vexxed::vector_math::operator+(creature.position, creature.Turned(point));
    };
    const auto bend = creature.Neck();
    const auto head = scene.vexx->play.Get().health > 0 ? creature.HeadAim(scene.vexx->play.Get().position) : std::nullopt;
    if (!bend && !head)
      show.neck = show.headAside = 0;
    movement.bones = vexxed::PoseBones(placed.character, show.pose, [&](std::size_t bone, const vexxed::Matrix& parent, vexxed::Matrix& own) {
      if (bend && bone == vexxed::Creature::kNeckBone && placed.character.bones[bone].parent >= 0)
        BendNeck(placed.character, *bend, placeOf({parent[0][3], parent[1][3], parent[2][3]}), parent, passed, show.neck, own);
      if (head && bone == head->bone && placed.character.bones[bone].parent >= 0)
        TurnHead(placed.character, *head, placeOf({parent[0][3], parent[1][3], parent[2][3]}), parent, [&](const auto& way) { return creature.Turned(way); }, passed,
                 show.neck, show.headAside, own);
    });
    if (!offScreen) {
      const vexxed::Face* face = nullptr;
      if (show.face) {
        static const vexxed::FaceClip kEmptyFace{};
        const auto found = show.faceClips.find(clip->file);
        show.face->Update(found != show.faceClips.end() ? found->second : kEmptyFace, isNew ? 0 : show.before, time, animation.Length(), passed);
        face = &*show.face;
      }
      placed.Move(movement.bones, face);
    }
    if (const auto& parts = creature.Settings().parts; !parts.empty()) {
      std::vector<vexxed::Vector> places;
      for (const auto& part : parts) {
        vexxed::Vector place = part.bone < movement.bones.size() ? vexxed::PlaceOnBone(placed.character, movement.bones, part.bone, part.place) : vexxed::Vector{};
        for (std::size_t axis = 0; axis < 3; ++axis)
          place[axis] *= state.scale[axis];
        place[1] += creature.Settings().ground;
        places.push_back(place);
      }
      all.SetParts(i, std::move(places));
    }
    scene.reactions->Animate(show.character, clip->file, isNew ? 0 : show.before, std::max(time, 0.0001f));
    show.before = time;
  }
}

} // namespace vexxed
