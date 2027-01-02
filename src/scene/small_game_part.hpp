#pragma once

#include "files/film.hpp"
#include "files/game_files.hpp"
#include "game/link_runner.hpp"
#include "game/ring_game.hpp"
#include "game/tile_game.hpp"
#include "menu/hud.hpp"
#include "player/vexx_animator.hpp"
#include "player/vexx_posture.hpp"
#include "scene/shadow_effects.hpp"

#include <dolphin/mtx.h>

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace vexxed {

struct Scene;

// A small game against shadows of Vexx, which look and move like him.
class SmallGamePart {
public:
  bool Active() const { return m_game.has_value(); }
  bool HoldsVexx() const { return m_game && m_game->Rules().HoldsVexx(); }
  const std::vector<Hud::Label>& Points() const;
  std::vector<int> SoundNumbers() const; // of the shadows, to load them before

  void Load(GameFiles& files, std::map<std::string, Film>& cache, Scene& scene);
  void Update(Scene& scene, float passed);
  // CMiniGameReferee::RenderTextOverActor: where the points of each player are on the screen. While the camera of the level is set.
  void PlacePoints(const Vector& vexxPosition, const Mtx view);
  void Strike(const Blow& blow);
  void HearMessage(std::size_t object, const std::string& message);

private:
  struct Data {
    std::variant<TileGame, RingGame> kind;
    std::vector<VexxAnimator> animators{}; // one for each shadow
    std::vector<VexxPosture> postures{};   // the same
    std::size_t first = 0;                 // of them in `levelCharacters`
    std::vector<Hud::Label> points{};      // to show in this frame
    std::optional<ShadowEffects> effects{};
    Vector right{1, 0, 0}; // of the camera in the last frame
    MiniGame& Rules() { return std::visit([](MiniGame& game) -> MiniGame& { return game; }, kind); }
    const MiniGame& Rules() const { return std::visit([](const MiniGame& game) -> const MiniGame& { return game; }, kind); }
  };

  std::optional<Data> m_game;
};

} // namespace vexxed
