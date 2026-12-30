#include "scene/sky_part.hpp"

#include "scene/assets.hpp"
#include "scene/draw_scene.hpp"
#include "scene/game_values.hpp"
#include "video/level_reactions.hpp"

#include <cstdio>
#include <utility>

namespace vexxed {

void SkyPart::Load(GameFiles& files, float daySeconds, std::optional<float> hour, const Level& level,
                   const LinkedLevel* links, std::map<std::string, Film>& cache) {
  std::string error;
  for (const auto& backdrop : level.backdrops) {
    auto loaded = LoadFixedModel(files, backdrop.model, cache, error);
    if (!loaded) {
      std::fprintf(stderr, "WARNING: a part of the sky is missing, %s: %s\n", backdrop.model.c_str(), error.c_str());
      continue;
    }
    m_models.push_back({std::move(loaded->model), std::move(loaded->textures), {kNoChange}});
    m_models.back().hasFog = backdrop.kind == Level::Backdrop::Kind::WithOffset; // clouds
    m_backdrops.push_back(backdrop);
  }
  m_daySeconds = daySeconds;
  if (m_daySeconds == 0 && level.extras.daySeconds)
    m_daySeconds = *level.extras.daySeconds > 0 ? *level.extras.daySeconds : -1;
  if (!hour)
    hour = level.extras.hour;
  if (hour)
    m_clock.SetFraction(*hour / 24.0);
  else if (links)
    SetStartTime(*links, [](const Link& link) { return StartsInNewGame(link.conditions, link.cause.rule); }, m_clock);
}

void SkyPart::Draw(const Mtx view, float passed) {
  if (m_daySeconds > 0)
    m_clock.SetFraction(m_clock.Fraction() + passed / m_daySeconds);
  else if (m_daySeconds == 0)
    m_clock.Advance(passed);
  m_seconds += passed;
  const float day = m_clock.Fraction();
  const Vector camera = CameraPosition(view);
  for (std::size_t i = 0; i < m_models.size(); ++i) {
    PlacedModel& placed = m_models[i];
    placed.places[0] = PlaceBackdrop(m_backdrops[i], camera, day, m_seconds);
    if (m_backdrops[i].kind != Level::Backdrop::Kind::ColorSphere || placed.model.materials.empty())
      continue;
    auto& layers = placed.model.materials[0].layers; // the colours of the day, and perhaps the stars
    if (!layers.empty())
      layers[0].moveU = SkyColorOffset(day);
    if (layers.size() > 1)
      layers[1].opacity = StarStrength(day);
  }
  DrawBackdrops(m_models, view, m_seconds);
}

void SkyPart::MoveSuns(LevelReactions& reactions, const Mtx view) const {
  for (const auto& backdrop : m_backdrops) {
    if (backdrop.kind != Level::Backdrop::Kind::Sun)
      continue;
    const Matrix place = PlaceBackdrop(backdrop, CameraPosition(view), m_clock.Fraction(), m_seconds);
    reactions.MoveCreature(backdrop.number, {place[0][3], place[1][3], place[2][3]}, {}, 1, false);
  }
}

} // namespace vexxed
