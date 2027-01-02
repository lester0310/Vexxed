#include "scene/draw_scene.hpp"

#include "collision/solid_model.hpp"
#include "scene/assets.hpp"
#include "scene/characters.hpp"
#include "scene/sky_part.hpp"
#include "video/camera.hpp"
#include "video/fog.hpp"
#include "video/lights.hpp"
#include "video/picture.hpp"
#include "video/shadow.hpp"

#include <dolphin/gx.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <tuple>
#include <utility>

namespace vexxed {

Vector CameraPosition(const Mtx view) {
  Vector position{};
  for (std::size_t i = 0; i < 3; ++i)
    position[i] = -(view[0][i] * view[0][3] + view[1][i] * view[1][3] + view[2][i] * view[2][3]);
  return position;
}

Matrix ToMatrix(const Mtx view) {
  Matrix out;
  for (std::size_t row = 0; row < 3; ++row)
    std::copy_n(view[row], 4, out[row].data());
  return out;
}

float LevelSize(const Scene& scene) {
  float size = 0;
  for (std::size_t i = 0; i < 3; ++i)
    size = std::max(size, scene.levelHigh[i] - scene.levelLow[i]);
  return size;
}

float FarthestView(const Scene& scene) { return std::max(LevelSize(scene) * 8, 2000.0f); }

void FindLevelBox(Scene& scene) {
  const auto isEmpty = [](const Model& model) { return model.strips.empty() && model.triangles.empty(); };
  const bool hasGround = !scene.level.empty() && !isEmpty(scene.level[0].model);
  bool first = true;
  const auto add = [&](const auto& model, const std::vector<Matrix>& places) {
    for (const Matrix& place : places) {
      for (int corner = 0; corner < 8; ++corner) {
        const auto point = Transform(place, {corner & 1 ? model.high[0] : model.low[0],
                                             corner & 2 ? model.high[1] : model.low[1],
                                             corner & 4 ? model.high[2] : model.low[2]});
        for (std::size_t i = 0; i < 3; ++i) {
          scene.levelLow[i] = first ? point[i] : std::min(scene.levelLow[i], point[i]);
          scene.levelHigh[i] = first ? point[i] : std::max(scene.levelHigh[i], point[i]);
        }
        first = false;
      }
    }
  };
  for (const auto& placed : scene.level) {
    if (isEmpty(placed.model))
      continue;
    add(placed.model, placed.places);
    if (hasGround)
      return;
  }
  for (const auto& placed : scene.levelCharacters)
    add(placed.character, placed.places);
}

void ShowSolids(Scene& scene, bool show) {
  scene.showsSolids = show;
  if (!show)
    return;
  scene.solidModels.clear(); // some may have moved
  for (const auto& mesh : scene.solids.Meshes()) {
    scene.solidModels.push_back({MakeVisible(mesh), {}, {}});
    scene.solidModels.back().lit = LitKind::None;
  }
  for (const auto& object : scene.solids.Objects())
    if (object.isSolid)
      scene.solidModels[object.mesh].places.push_back(object.place);
}

void SpotsPart::Load(GameFiles& files, TextureCache& cache, const LinkedLevel& links, std::vector<PlacedModel>& level) {
  SpotShadows all(links);
  if (all.IsEmpty())
    return;
  std::string error;
  auto loaded = LoadFixedModel(files, SpotShadows::kModel, cache, error);
  if (!loaded) {
    std::fprintf(stderr, "WARNING: The shadows of objects are missing: %s\n", error.c_str());
    return;
  }
  m_spots = Data{std::move(all), level.size()};
  level.push_back({std::move(loaded->model), std::move(loaded->textures), {}});
}

void SpotsPart::Update(const LevelLinks& links, const SolidWorld& solids, std::vector<PlacedModel>& level,
                       const Vector& camera, std::optional<SpotShadows::Vexx> vexx) const {
  if (!m_spots)
    return;
  PlacedModel& model = level[m_spots->model];
  model.places.clear();
  model.opacities.clear();
  for (const auto& spot : m_spots->all.Find(links, solids, camera, vexx)) {
    model.places.push_back(spot.place);
    model.opacities.push_back(spot.opacity);
  }
}

void PaintingsPart::Find(const LinkedLevel& links, const std::vector<std::vector<std::size_t>>& characterObjects,
                         std::vector<PlacedCharacter>& levelCharacters) {
  for (std::size_t character = 0; character < characterObjects.size(); ++character) {
    if (characterObjects[character].size() != 1)
      continue;
    const auto& object = links.objects[characterObjects[character][0]];
    if (!object.type->portal)
      continue;
    const auto number = [&](const char* name) {
      for (const auto* settings : {&object.portal, &object.type->portal}) // the table that shows the maze has them only in its type
        if (const TextPart* const part = *settings ? (*settings)->Find(name) : nullptr; part && std::isfinite(part->Number()))
          return static_cast<float>(part->Number());
      return 0.0f;
    };
    if (const float wide = number("xfov"), high = number("yfov"); number("snapshot") != 0 && wide > 0 && high > 0 && wide < 170 && high < 170) {
      for (Film& film : levelCharacters[character].textures)
        film = MakeLivePicture();
      m_paintings.push_back({characterObjects[character][0], character, wide, high});
    }
  }
}

void DrawShadows(Scene& scene, const LevelLights* lights, const Mtx view, float seconds) {
  scene.glow.Update(scene, seconds); // it is a part of the light, as his shadow is
  HideShadow();
  if (!scene.reactions || !lights || scene.showsSolids)
    return;
  Matrix place = kNoChange;
  if (scene.vexx)
    place = scene.vexx->play.Place();
  const Vector middle = Transform(place, {0, Vexx::kSole, 0});
  std::optional<SpotShadows::Vexx> vexx;
  if (scene.vexx && scene.vexxEffects)
    vexx = {scene.vexxEffects->object, middle};
  scene.spots.Update(scene.reactions->Links(), scene.solids, scene.level, CameraPosition(view), vexx);
  if (!scene.vexx || scene.HidesVexx())
    return;
  const PlacedCharacter& shown = scene.levelCharacters[scene.vexx->number];
  const auto& [low, high] = std::tie(shown.character.low, shown.character.high);
  const float size = std::max({high[0] - low[0], high[1] - low[1], high[2] - low[2]});
  if (scene.vexx->play.Get().IsClimbing()) // the light is behind him, so that the shadow is on the wall
    DrawShadow(shown, AimShadow(Transform(place, {0, 20, 500}), middle, size, true), view);
  else if (const auto light = lights->ShadowSource(middle))
    DrawShadow(shown, AimShadow(*light, middle, size), view);
}

bool PaintingsPart::Draw(const LevelLinks& links, const std::vector<PlacedModel>& level,
                         std::vector<PlacedCharacter>& levelCharacters, ParticleEffects* effects,
                         const Matrix& camera, float seconds) const {
  constexpr float kFar = 60; // from here on it is too small to see anything in it
  bool any = false;
  for (const auto& [object, character, wide, high] : m_paintings) {
    const auto& state = links.Get(object);
    const std::size_t from = state.isOn && state.IsDrawn() ? links.FingerOf(object) : LinkedLevel::kNone;
    const Vector place = Transform(camera, state.position);
    if (from == LinkedLevel::kNone || place[2] > 0 || place[2] < -kFar)
      continue;
    constexpr Matrix kTurn{{{-1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, -1, 0}}}; // cameras look the other way than Vexx
    const auto eye = Invert(Multiply(links.Get(from).place, kTurn));
    if (!eye)
      continue;
    Mtx view;
    BeginLivePicture(*eye, wide, high, view);
    SetFog(links.Fog());
    UseFog(FogUse::Usual);
    HideShadow();
    SetLights(links.Lights(), view);
    auto& painting = levelCharacters[character];
    auto places = std::exchange(painting.places, {});
    DrawModels(level, levelCharacters, view, seconds);
    painting.places = std::move(places);
    if (effects)
      effects->Draw(view, seconds, false);
    UseFog(FogUse::None);
    EndLivePicture(painting.textures);
    any = true;
  }
  return any;
}

void DrawBehind(Scene& scene, Mtx view, float seconds) {
  if (!scene.opening)
    return;
  if (scene.cameFrom) // the camera is still behind the rift, which can only be looked through from the front
    return;
  const bool sameLevel = scene.opening->way.isSameLevel;
  std::optional<Matrix> sameThrough;
  if (sameLevel && scene.links)
    sameThrough = Portals::Through(*scene.opening, *scene.links);
  const Matrix* through = sameLevel ? (sameThrough ? &*sameThrough : nullptr)
                                    : (scene.behind && scene.behind->scene && scene.behind->through ? &*scene.behind->through : nullptr);
  if (!through)
    return;
  Scene& other = sameLevel ? scene : *scene.behind->scene;
  std::array<f32, 7> projection;
  GXGetProjectionv(projection.data());
  const float fieldOfView = 2 * std::atan(1 / projection[3]) * (180 / 3.14159265f);
  const Matrix camera = ToMatrix(view);
  // The same where he begins in front of a rift: the camera has no room but behind its surface.
  using namespace vector_math;
  const Vector& corner = scene.opening->corners[0];
  const Vector seen = Transform(camera, corner);
  if (Dot(Transform(camera, corner + scene.opening->front) - seen, seen) >= 0)
    return;
  RiftView rift;
  Mtx there;
  if (!rift.Begin(scene.opening->corners, *through, camera, FarthestView(other), fieldOfView, there))
    return;
  if (!sameLevel)
    MoveCharacters(other, seconds);
  SetFog(other.reactions ? other.reactions->Links().Fog() : other.links ? other.links->fog : LevelFog());
  if (other.reactions) {
    SetLights(other.reactions->Links().Lights(), there);
    other.spots.Update(other.reactions->Links(), other.solids, other.level, CameraPosition(there), std::nullopt);
  }
  other.sky.Draw(there, 0);
  UseFog(FogUse::Usual);
  // Draw Vexx on the other side when he is close to crossing so the rift plane does not clip him in half (RenderCrossPortalActors).
  std::vector<Matrix> savedVexxPlaces;
  const bool drawsCrossVexx = scene.vexx && scene.portals &&
                              scene.portals->IsCloseToCrossing(scene.opening->object, scene.vexx->play.Get().position, CameraPosition(view));
  if (other.vexx) {
    savedVexxPlaces = other.levelCharacters[other.vexx->number].places;
    if (drawsCrossVexx)
      other.levelCharacters[other.vexx->number].places = {Multiply(*through, scene.vexx->play.Place())};
    else
      other.levelCharacters[other.vexx->number].places.clear();
  }
  if (!sameLevel && std::exchange(scene.behind->isNew, false)) { // prepares all materials, but in a corner of the screen
    std::array<u32, 4> scissor;
    GXGetScissor(&scissor[0], &scissor[1], &scissor[2], &scissor[3]);
    GXSetScissor(0, 0, 1, 1);
    DrawModels(other.level, other.levelCharacters, there, seconds, true);
    GXSetScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
  }
  if (!sameLevel)
    scene.behind->cut.Swap(other.level);
  DrawModels(other.level, other.levelCharacters, there, seconds);
  if (!sameLevel)
    scene.behind->cut.Swap(other.level);
  if (other.vexx)
    other.levelCharacters[other.vexx->number].places = std::move(savedVexxPlaces);
  if (other.effects)
    other.effects->Draw(there, seconds, false);
  UseFog(FogUse::None);
  rift.End(FarthestView(scene));
  SetUpInnerCamera(camera, FarthestView(scene), view, fieldOfView);
}

void DrawLeft(Scene& scene, Mtx view, float seconds) {
  using namespace vector_math;
  std::array<f32, 7> projection;
  GXGetProjectionv(projection.data());
  const float fieldOfView = 2 * std::atan(1 / projection[3]) * (180 / 3.14159265f);
  auto& [other, opening, through, cut] = *scene.left;
  const Matrix here = ToMatrix(view), camera = Multiply(here, through);
  std::vector<Vector> corners = opening.corners;
  for (Vector& corner : corners)
    corner = Transform(camera, corner);
  // So near, the opening is all around the picture, but its surface would be cut off by what the camera leaves out.
  constexpr float kNearest = 0.4f;
  if (std::fabs(Dot(Direction(Cross(corners[1] - corners[0], corners[2] - corners[0]), {0, 0, 1}), corners[0])) < kNearest)
    return;
  KeepOpening(corners, FarthestView(*other), fieldOfView);
  Mtx there;
  SetUpInnerCamera(camera, FarthestView(*other), there, fieldOfView);
  HideShadow();
  SetFog(other->reactions ? other->reactions->Links().Fog() : other->links ? other->links->fog : LevelFog());
  if (other->reactions)
    SetLights(other->reactions->Links().Lights(), there);
  UseFog(FogUse::Usual);
  if (other->vexx)
    other->levelCharacters[other->vexx->number].places.clear(); // he is here
  cut.Swap(other->level);
  DrawModels(other->level, other->levelCharacters, there, other->seconds);
  cut.Swap(other->level);
  if (other->effects)
    other->effects->Draw(there, seconds, false);
  UseFog(FogUse::None);
  SetUpInnerCamera(here, FarthestView(scene), view, fieldOfView);
}

void HitFlashesPart::Show(float passed, const std::optional<std::size_t>& vexxNumber, float unhurtableFor, float unhurtableTime,
                          const std::vector<std::size_t>& creatureChars, const std::vector<float>& creatureHealths,
                          std::vector<PlacedCharacter>& levelCharacters) {
  if (vexxNumber && m_vexx.Update(passed, unhurtableFor, unhurtableTime))
    m_looks.Show(levelCharacters, *vexxNumber, HitLooks::Who::Vexx);
  m_creatures.resize(creatureChars.size());
  for (std::size_t i = 0; i < creatureChars.size(); ++i)
    if (m_creatures[i].Update(passed, creatureHealths[i]))
      m_looks.Show(levelCharacters, creatureChars[i], HitLooks::Who::Creature);
}

void ShowHits(Scene& scene, float passed) {
  std::optional<std::size_t> vexxNumber;
  float unhurtableFor = 0, unhurtableTime = 0;
  if (scene.vexx) {
    vexxNumber = scene.vexx->number;
    unhurtableFor = scene.vexx->play.Get().UnhurtableFor();
    unhurtableTime = scene.vexx->settings.unhurtableTime;
  }
  std::vector<std::size_t> chars;
  std::vector<float> healths;
  if (scene.creatures) {
    chars.reserve(scene.creatures->shows.size());
    healths.reserve(scene.creatures->shows.size());
    for (std::size_t i = 0; i < scene.creatures->shows.size(); ++i) {
      chars.push_back(scene.creatures->shows[i].character);
      healths.push_back(scene.creatures->all.Get(i).health);
    }
  }
  scene.hits.Show(passed, vexxNumber, unhurtableFor, unhurtableTime, chars, healths, scene.levelCharacters);
}

} // namespace vexxed
