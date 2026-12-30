#pragma once

#include "files/film.hpp"
#include "files/game_files.hpp"
#include "files/level.hpp"
#include "game/sky.hpp"
#include "video/model.hpp"

#include <dolphin/mtx.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct LinkedLevel;
class LevelReactions;

class SkyPart {
public:
  void Load(GameFiles& files, float daySeconds, std::optional<float> hour, const Level& level,
            const LinkedLevel* links, std::map<std::string, Film>& cache);
  void Draw(const Mtx view, float passed);
  // CSun::UpdatePosition: the sun of the links is where one sees it, and takes its glow along.
  void MoveSuns(LevelReactions& reactions, const Mtx view) const;
  float DayFraction() const { return m_clock.Fraction(); }
  void SetDayFraction(float fraction) { m_clock.SetFraction(fraction); }

private:
  std::vector<Level::Backdrop> m_backdrops;
  std::vector<PlacedModel> m_models; // one for each of them
  DayClock m_clock;
  float m_daySeconds = 0; // see Options; below 0: the time stands still
  float m_seconds = 0;    // since the start of the level
};

} // namespace vexxed
