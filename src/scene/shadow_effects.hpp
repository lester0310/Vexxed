// What one sees and hears of the shadows in the small games, besides their bodies: the light behind their claws, dust at their feet, steps,
// jumps, and the explosion of the one that loses. They have a file of their own for this, which is like that of Vexx.
#pragma once

#include "audio/level_sounds.hpp"
#include "audio/sound_player.hpp"
#include "files/film.hpp"
#include "files/game_files.hpp"
#include "files/links.hpp"
#include "files/matrix.hpp"
#include "game/level_effects.hpp"
#include "game/link_runner.hpp"
#include "particles/particle_world.hpp"
#include "player/vexx.hpp"
#include "player/vexx_animator.hpp"
#include "player/vexx_settings.hpp"

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct Scene;

class ShadowEffects {
public:
  // `characters`: the numbers of the shadows in `levelCharacters`. Nothing if their file cannot be used; then only their bodies are seen.
  static std::optional<ShadowEffects> Load(GameFiles& files, std::map<std::string, Film>& cache, Scene& scene, const std::vector<std::size_t>& characters);

  const VexxSettings& Settings() const { return m_settings; } // those of Vexx, but with the sounds of the shadows
  std::vector<int> SoundNumbers() const;                      // all that they can play, to load them before

  struct Moment { // of one shadow, after its animation
    const Vexx& body;
    const VexxAnimator& animator;
    Matrix place;
    std::vector<Matrix> bones;
    bool isAway = false; // he has fallen, and waits far below
  };
  bool Shows(std::size_t shadow) const { return !m_shadows[shadow]->isHidden; } // the loser of a round vanishes when he explodes
  // Once a frame for each of them
  void Update(Scene& scene, std::size_t shadow, Moment moment, const Listener& listener, float passed);

private:
  struct One {
    struct Playing {
      EffectStart start;
      ParticleWorld::Handle handle;
    };
    One(std::size_t number, const TypeLinks& links) : character(number), runner(nullptr, &links) {}

    std::size_t character;
    LinkRunner runner;
    std::vector<Playing> playing{}; // the effects that follow him
    std::map<int, SoundPlayer::Playing> slots{};
    Vexx::Action action = Vexx::Action::Idle;
    Clip clip = Clip::Count;
    bool isHidden = false;
    Matrix place = kNoChange;
    std::vector<Matrix> bones{};
  };
  class Host;

  VexxSettings m_settings;
  std::shared_ptr<const TypeLinks> m_links;
  std::map<std::string, std::size_t> m_numbers; // of the files in Scene::effects
  std::vector<std::shared_ptr<One>> m_shadows;
};

} // namespace vexxed
