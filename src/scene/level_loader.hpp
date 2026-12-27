#pragma once

#include "scene/game_values.hpp"
#include "scene/scene.hpp"

#include "collision/solid_world.hpp"
#include "files/game_disc.hpp"
#include "files/game_files.hpp"
#include "files/level.hpp"
#include "game/level_links.hpp"
#include "player/find_water.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {

struct LevelRequest {
  std::string level;
  std::string entrance;
  std::optional<Level::Start> from;
  bool play = false;
  bool inside = false;
  bool isBackground = false;
  bool collision = false;
  bool noBars = false;
  float daySeconds = 0;
  std::optional<float> hour;
  std::vector<std::pair<LevelLinks::SavedValues::key_type, int>> values;
};

std::vector<PlacedSolid> LoadSolids(GameFiles& files, const Level& level,
                                    const std::function<bool(const Level::Solid&)>& isWanted, SolidWorld& solids);
void GiveShapes(LevelLinks& links, const std::vector<Water>& water);
bool LoadLevel(GameFiles& files, const LevelRequest& request, const LevelLinks::SavedValues& saved,
               Scene& scene, std::string& error);
bool LoadSounds(GameFiles& files, std::shared_ptr<GameDisc> disc, const std::string& sound,
                const std::string& level, bool hasMusic, Scene& scene, std::string& error);

} // namespace vexxed
