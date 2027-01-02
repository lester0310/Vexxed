#include "scene/level_loader.hpp"

#include "collision/solid_model.hpp"
#include "creatures/creature_settings.hpp"
#include "files/character.hpp"
#include "files/custom_worlds.hpp"
#include "files/level_music.hpp"
#include "files/model.hpp"
#include "files/sound.hpp"
#include "menu/saved_games.hpp"
#include "player/poles.hpp"
#include "scene/assets.hpp"
#include "scene/characters.hpp"
#include "scene/creature_looks.hpp"
#include "scene/draw_scene.hpp"
#include "scene/reactions_part.hpp"
#include "scene/small_game_part.hpp"
#include "scene/vexx_effects.hpp"
#include "scene/vexx_part.hpp"
#include "scene/water_part.hpp"

#include <mutex>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <tuple>
#include <utility>

namespace vexxed {

namespace {

// What the game draws with effects only, such as the shards, gets a model if a mod has one, in place of the effects. A pickup turns.
void AddModelsOfMods(GameFiles& files, const LinkedLevel& links, TextureCache& cache, std::vector<PlacedModel>& models,
                     std::vector<std::vector<std::size_t>>& objects) {
  std::map<const LinkedLevel::Type*, std::vector<std::size_t>> bare;
  for (std::size_t i = 1; i < links.objects.size(); ++i)
    if (const auto* type = links.objects[i].type.get(); type && type->model.empty() && !type->file.empty())
      bare[type].push_back(i);
  for (auto& [type, numbers] : bare) {
    auto loaded = LoadAddedModel(files, type->file, cache);
    if (!loaded)
      continue;
    PlacedModel model{std::move(loaded->model), std::move(loaded->textures), {}};
    model.turnSeconds = type->code.ends_with("Pickup") ? 4.0f : 0.0f;
    model.replacesEffects = true;
    models.push_back(std::move(model));
    objects.push_back(std::move(numbers));
  }
}

} // namespace

// `isWanted`: whether something that is not solid at first is needed later
std::vector<PlacedSolid> LoadSolids(vexxed::GameFiles& files, const vexxed::Level& level, const std::function<bool(const vexxed::Level::Solid&)>& isWanted,
                                    vexxed::SolidWorld& solids) {
  std::vector<PlacedSolid> placed;
  std::map<std::pair<std::string, const void*>, std::optional<std::size_t>> meshes;
  std::size_t surfaces = 0;
  const auto place = [&](const vexxed::Level::Solid& solid, bool isLater) {
    const auto [found, isNew] = meshes.try_emplace({solid.model, solid.shapes.get()});
    if (isNew) {
      std::string error;
      const auto data = solid.hasSurface ? files.Read(solid.model, error) : std::nullopt;
      std::optional<vexxed::CollisionMesh> mesh;
      if (data && vexxed::CollisionMesh::HasCollision(*data))
        mesh = vexxed::CollisionMesh::Parse(*data, error);
      else if (!solid.shapes)
        return;
      if (solid.shapes) {
        if (!mesh)
          mesh.emplace();
        mesh->shapes = *solid.shapes;
      }
      if (mesh)
        found->second = solids.AddMesh(std::move(*mesh));
      else
        std::fprintf(stderr, "WARNING: %s is not solid: %s\n", solid.model.c_str(), error.c_str());
    }
    if (!found->second)
      return;
    // Some platforms have no friction at all in their settings. Vexx could not walk on them, so they count as normal
    // until this is compared with the original game.
    const auto number = solids.Place(*found->second, solid.place, solid.friction > 0 ? solid.friction : 1, solid.types);
    if (!number)
      return;
    solids.SetSolid(*number, !isLater);
    surfaces += solids.Meshes()[*found->second].faces.size();
    placed.push_back({solid.number, *number, solid.isGhost});
  };
  for (const auto& solid : level.solids)
    place(solid, false);
  for (const auto& solid : level.laterSolids)
    if (isWanted(solid))
      place(solid, true);
  std::printf("Solid: %zu objects with %zu triangles\n", solids.Objects().size(), surfaces);
  return placed;
}

void GiveShapes(vexxed::LevelLinks& links, const std::vector<vexxed::Water>& water) {
  for (const vexxed::Water& one : water) {
    if (one.mesh)
      links.SetRegionMesh(one.object, one.mesh);
    GiveShapes(links, one.added);
    GiveShapes(links, one.removed);
  }
}

bool LoadLevel(vexxed::GameFiles& files, const LevelRequest& request, const vexxed::LevelLinks::SavedValues& saved, Scene& scene, std::string& error) {
  const auto read = [&](const std::string& name, std::string& message) { return files.Read(name, message); };
  auto level = vexxed::Level::Load(request.level, read, error, request.entrance);
  if (!level)
    return false;
  scene.links = vexxed::LinkedLevel::Load(request.level, read, error);
  if (!scene.links)
    std::fprintf(stderr, "WARNING: Nothing in the level reacts: %s\n", error.c_str());
  else if (!request.isBackground) // the menus would open the message again in every frame
    scene.links->AddDarbysMessages(read);
  const auto shownLater = scene.links ? vexxed::LevelLinks::FindShownLater(*scene.links) : std::vector<bool>(level->laterObjects.size());
  const auto modeChanges = scene.links ? vexxed::LevelLinks::FindModeChanges(*scene.links) : std::vector<bool>();
  struct Group { // objects that look the same
    const vexxed::Level::Object* object;
    std::vector<vexxed::Matrix> places;
    std::vector<std::size_t> numbers;
  };
  std::vector<Group> groups; // the ground first
  std::map<std::tuple<std::string, std::string, std::size_t>, std::size_t> numbers;
  const auto add = [&](const vexxed::Level::Object& object, bool isLater) {
    if (object.isVexx && (request.inside || request.play)) // the camera is where his eyes are, or LoadVexx adds him
      return;
    const bool isCreature = request.play && scene.links && scene.links->objects[object.number].type->creature &&
                            vexxed::CreatureSettings::FindSpecies(scene.links->objects[object.number].type->code);
    const bool isAlone = isCreature || (object.number < modeChanges.size() && modeChanges[object.number] && !object.animation.empty());
    const auto [found, isNew] = numbers.try_emplace({object.model, object.animation, isAlone ? object.number : 0}, groups.size());
    if (isNew)
      groups.push_back({&object, {}, {}});
    if (!isLater)
      groups[found->second].places.push_back(object.place);
    groups[found->second].numbers.push_back(object.number);
    if (!isAlone || isCreature)
      return;
    for (const auto& mode : scene.links->objects[object.number].type->modes) {
      if (!mode.animation.empty() && !scene.otherAnimations.contains(mode.animation)) {
        const auto file = files.Read(mode.animation, error);
        if (auto animation = file ? vexxed::Animation::Parse(*file, error) : std::nullopt)
          scene.otherAnimations.emplace(mode.animation, std::move(*animation));
      }
      if (!mode.expressions.empty() && !scene.otherExpressions.contains(mode.expressions)) {
        const auto file = files.Read(mode.expressions, error);
        if (auto expr = file ? vexxed::Expression::Parse(*file, error) : std::nullopt)
          scene.otherExpressions.emplace(mode.expressions, std::move(*expr));
      }
    }
  };
  for (const auto& object : level->objects)
    add(object, false);
  for (const auto& object : level->laterObjects)
    if (scene.links && shownLater[object.number])
      add(object, true);
  const auto spares = scene.links && request.play ? scene.links->Spares() : std::vector<vexxed::Level::Object>();
  for (const auto& object : spares)
    add(object, true);
  if (!spares.empty())
    for (auto& solid : scene.links->SolidSpares())
      level->laterSolids.push_back(std::move(solid));
  std::vector<std::vector<std::size_t>> modelObjects, characterObjects; // the numbers of those in `scene`
  TextureCache cache;
  std::size_t objects = 0, characters = 0;
  std::vector<std::pair<std::size_t, vexxed::Level::Object::Water>> waters;
  for (Group& group : groups) {
    const std::string& name = group.object->model;
    const auto data = files.Read(name, error);
    if (data && vexxed::Model::HasSkeleton(*data)) {
      auto loaded = LoadSkinnedModel(files, name, cache, error);
      if (!loaded) {
        std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
        continue;
      }
      characters += group.places.size();
      AddCharacter(files, *group.object, std::move(*loaded), std::move(group.places), scene);
      characterObjects.push_back(std::move(group.numbers));
      continue;
    }
    auto loaded = LoadFixedModel(files, name, cache, error);
    if (!loaded) {
      std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
      continue;
    }
    objects += group.places.size();
    if (group.object->water)
      waters.emplace_back(scene.level.size(), *group.object->water);
    scene.level.push_back({std::move(loaded->model), std::move(loaded->textures), std::move(group.places)});
    // The ground is always the first object.
    if (group.object->number == 0 || (scene.links && scene.links->objects[group.object->number].type->isWorld))
      scene.level.back().lit = vexxed::LitKind::World;
    modelObjects.push_back(std::move(group.numbers));
  }
  if (scene.links)
    AddModelsOfMods(files, *scene.links, cache, scene.level, modelObjects);
  if (scene.level.empty() && scene.levelCharacters.empty()) {
    error = "This level has nothing to show.";
    return false;
  }
  FindLevelBox(scene);
  const auto solids = LoadSolids(files, *level, [&](const vexxed::Level::Solid& solid) {
    return scene.links && (solid.isGhost ? vexxed::LevelLinks::FeelsTouch(scene.links->objects[solid.number]) : shownLater[solid.number] || scene.links->objects[solid.number].isSpare);
  }, scene.solids);
  for (const auto& [number, settings] : waters)
    scene.water.Add(number, scene.level, scene.solids, settings);
  ShowSolids(scene, request.collision);
  scene.lowest = level->lowest;
  scene.ownMusic = level->extras.music;
  scene.start = level->start;
  scene.hasSilentClock = request.level.find("inside_ghost_ship") != std::string::npos; // CCountdownDisplay::Setup
  if (scene.links && !request.entrance.empty())
    if (const auto exit = vexxed::Portals::FindExit(*scene.links, request.entrance, scene.solids))
      scene.start = exit;
  scene.levelFile = request.level;
  if (IsCustomWorld(request.level))
    scene.world = ReadCustomWorld(files, request.level);
  scene.hasGivenStart = request.from.has_value();
  if (request.from) {
    scene.start = request.from;
    scene.start->position[1] += vexxed::Vexx::kSole; // from his feet to his middle
  }
  if ((request.inside || request.play) && !scene.start) {
    error = "This level has no starting point, so it can only be shown from outside.";
    return false;
  }
  if (!scene.firstValues) { // the menus are not there, which know them otherwise
    static const vexxed::SavedGames kGames(ReadSavedValueLists(files), {});
    static const auto kFirstValues = kGames.FirstValues(), kPassingValues = kGames.PassingValues();
    scene.firstValues = &kFirstValues;
    scene.passingValues = &kPassingValues;
  }
  if (scene.links) {
    auto values = saved.empty() ? *scene.firstValues : saved;
    if (saved.empty())
      for (const auto& [key, value] : request.values)
        values[key] = value;
    if (level->extras.hour)
      values[{kGameValues, kTimeOfDay}] = request.hour.value_or(*level->extras.hour) / 24 * 1000;
    if (request.play) {
      scene.hub.Prepare(request.level, values);
      scene.portals.emplace(*scene.links);
      scene.portals->TakeShapes(*scene.links, [&](const std::string& name) {
        std::string message;
        const auto data = files.Read(name, message);
        return data && vexxed::Model::IsModel(*data) ? vexxed::Model::Parse(*data, message) : std::nullopt;
      });
    }
    LoadReactions(files, cache, modelObjects, characterObjects, solids, values, scene);
    if (scene.reactions)
      if (scene.leftBehind) {
        // The level behind a rift loads on another thread, so two can add to this list at once.
        static std::mutex mutex;
        const std::lock_guard lock(mutex);
        scene.reactions->Links().SetLeftBehind(&(*scene.leftBehind)[vexxed::CleanFileName(request.level)], [all = scene.leftBehind] {
          const std::lock_guard lock(mutex);
          for (auto& [level, left] : *all)
            left.clear();
        });
      }
  }
  if (scene.links)
    scene.paintings.Find(*scene.links, characterObjects, scene.levelCharacters);
  scene.sky.Load(files, request.daySeconds, request.hour, *level, scene.links ? &*scene.links : nullptr, cache);
  if (scene.reactions && scene.links)
    scene.spots.Load(files, cache, *scene.links, scene.level);
  if (request.play && scene.links) {
    scene.solids.SetPoles(vexxed::FindPoles(*scene.links, read));
    if (scene.reactions) // links may have changed them already
      for (const vexxed::Pole pole : std::vector(scene.solids.Poles())) {
        const auto& state = scene.reactions->Links().Get(pole.object);
        scene.solids.MovePole(pole.object, state.place);
        scene.solids.SetPole(pole.object, state.IsActive());
      }
    auto water = vexxed::FindWater(*scene.links, read);
    if (scene.reactions) {
      GiveShapes(scene.reactions->Links(), water);
      for (std::size_t i = 0; i < scene.links->objects.size(); ++i) {
        const auto& obj = scene.links->objects[i];
        if (!vexxed::SameName(obj.type->code, "ComplexRegion") || obj.region.density > 0 || obj.type->model.empty())
          continue;
        std::string meshError;
        if (const auto data = files.Read(obj.type->model, meshError); data && vexxed::CollisionMesh::HasCollision(*data))
          if (auto mesh = vexxed::CollisionMesh::Parse(*data, meshError))
            scene.reactions->Links().SetRegionMesh(i, std::make_shared<vexxed::CollisionMesh>(std::move(*mesh)));
      }
      scene.reactions->Links().SetWaterTest([&scene](const vexxed::Vector& place) { return scene.solids.FindWater(place) != nullptr; });
    }
    scene.solids.SetWater(std::move(water));
  }
  if (request.play && !LoadVexx(files, cache, scene, error))
    return false;
  if (request.play) {
    LoadVexxEffects(files, cache, scene);
    LoadCreatures(files, cache, characterObjects, scene);
    if (scene.reactions)
      scene.generators.emplace(*scene.links);
    scene.smallGame.Load(files, cache, scene);
  }
  if (request.play && !request.isBackground) {
    if (scene.reactions && (scene.widgets = vexxed::MenuScreen::ForLevel(*scene.links, *scene.reactions, files)))
      scene.reactions->SetWidgets(&scene.widgets->ForLinks());
    if (scene.reactions) // those that he had when he left the level before
      scene.vexx->play.SetHealth(std::clamp(static_cast<float>(scene.reactions->Links().Saved(kGameValues, kHealth)), 1.0f, vexxed::Vexx::kMostHealth));
    if (!(scene.hud = vexxed::Hud::Load(files, error)))
      std::fprintf(stderr, "WARNING: The health is not shown: %s\n", error.c_str());
    if (scene.links)
      scene.shots.emplace(*scene.links);
    if (scene.reactions && !(scene.stage = vexxed::Stage::Load(files, vexxed::LevelLinks::FindTextFiles(*scene.links), scene.reactions->Links().Language(), error)))
      std::fprintf(stderr, "WARNING: The texts of scenes are missing: %s\n", error.c_str());
    if (scene.stage && request.noBars)
      scene.stage->HideBars();
  }
  std::printf("Level: %zu objects with %zu different models, %zu characters of %zu kinds. Not shown: %zu hidden objects\n",
              objects, scene.level.size(), characters, scene.levelCharacters.size(), level->hidden);
  return true;
}

// Finds the sound of the option --sound, or the music of the level when Vexx plays in it.
bool LoadSounds(vexxed::GameFiles& files, std::shared_ptr<vexxed::GameDisc> disc, const std::string& sound, const std::string& level, bool hasMusic, Scene& scene, std::string& error) {
  auto soundFiles = vexxed::SoundFiles::Open(files.Main(), error);
  if (!soundFiles)
    return false;
  auto sounds = std::make_unique<Scene::Sounds>(std::move(disc), std::move(*soundFiles));
  sounds->player.SetLanguage(scene.language);
  if (!sound.empty()) {
    const auto& names = sounds->files.Names();
    const auto found = names.find(sound);
    const bool isNumber = sound.find_first_not_of("0123456789") == std::string::npos;
    const long number = found != names.end() ? found->second : isNumber ? std::strtol(sound.c_str(), nullptr, 10) : -1;
    if (number < 0 || number > 9999999 || !sounds->files.Has(static_cast<int>(number))) {
      error = "The game has no sound " + sound;
      return false;
    }
    sounds->first = static_cast<int>(number);
  } else if (hasMusic) {
    sounds->player.Load(kTick);
    const auto read = [&](const std::string& name, std::string& message) { return files.Read(name, message); };
    const auto info = [&](int number) { return sounds->files.ReadInfo(number, error); };
    const auto dayTrack = vexxed::FindLevelMusicTrack(level, read, info, false);
    const auto nightTrack = vexxed::FindLevelMusicTrack(level, read, info, true);
    const auto loopOf = [](const vexxed::LevelMusic& track) -> std::optional<int> {
      return track.loop != 0 ? std::optional(track.loop) : track.intro != 0 ? std::optional(track.intro) : std::nullopt;
    };
    sounds->dayMusic = loopOf(dayTrack);
    sounds->nightMusic = loopOf(nightTrack);
    sounds->isNightMusic = Scene::Sounds::IsNight(scene.sky.DayFraction());
    const auto& startTrack = sounds->isNightMusic && !nightTrack.IsEmpty() ? nightTrack : dayTrack;
    if (startTrack.intro != 0) {
      sounds->first = startTrack.intro;
      if (startTrack.loop != 0)
        sounds->firstFollowUp = startTrack.loop;
    } else if (startTrack.loop != 0) {
      sounds->first = startTrack.loop;
    }
    if (!scene.ownMusic.empty()) {
      const auto file = files.Read(scene.ownMusic, error);
      sounds->ownMusic = file ? Sound::ParseWave(*file, error) : std::nullopt;
      if (sounds->ownMusic) {
        sounds->first = Scene::Sounds::kOwnMusic;
        sounds->firstFollowUp = sounds->dayMusic = sounds->nightMusic = std::nullopt;
      } else {
        std::fprintf(stderr, "WARNING: The music %s cannot be played: %s\n", scene.ownMusic.c_str(), error.c_str());
      }
    }
    if (!sounds->first)
      std::printf("Music: this level does not start any by itself\n");
  }
  if (scene.vexx) {
    for (const int number : vexxed::VexxSounds::Numbers(scene.vexx->settings))
      sounds->player.Load(number);
    for (const int number : scene.smallGame.SoundNumbers())
      sounds->player.Load(number);
  }
  if (scene.reactions && sound.empty()) {
    for (const int number : scene.reactions->SoundNumbers()) {
      if (sounds->player.CategoryOf(number) != vexxed::SoundInfo::Category::Music)
        sounds->player.Load(number);
    }
    sounds->level.PlayMusic();
    sounds->level.SetGround([&scene](std::size_t object) -> std::optional<std::uint32_t> {
      if (scene.creatures)
        for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i)
          if (scene.creatures->shows[i].object == object) {
            const vexxed::Creature& creature = scene.creatures->all.Get(i);
            return creature.onGround ? std::optional(creature.groundTypes) : std::nullopt;
          }
      return 0;
    });
    scene.reactions->SetSounds(&sounds->level);
  }
  scene.sounds = std::move(sounds);
  return true;
}

} // namespace vexxed
