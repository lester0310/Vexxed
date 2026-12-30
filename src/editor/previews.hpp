// The small pictures in the lists: the model of each type, or the particle effect of what has no model, such as a shard.
//
// They are not textures. The lists have no background, and the models are drawn right at their places in the window, below the texts.
#pragma once

#include "handles.hpp"
#include "stage.hpp"

#include "video/particle_effects.hpp"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed::editor {

// Sets up a part of the window for drawing. `first` and `last`: the part of the depth that it can use. `top` and `bottom`: nothing is
// drawn outside of these lines of the window
void SetUpPicture(const Lens& lens, const Spot& window, float nearest, float farthest, float first, float last, float top = 0, float bottom = 1e9f);

class Previews {
public:
  enum class State { Waiting, Nothing, Shown };
  // Shows a type at this place in this frame. `top` and `bottom`: of the list, which can cut it off. Reads new models only as long as there is
  // time left in this frame; else it says Waiting.
  State Show(Stage& stage, const std::string& type, const Spot& corner, const Spot& size, float top, float bottom, bool turns);
  // Draws all that Show was called for, once a frame. `last`: the part of the depth in front of everything else
  void Draw(Stage& stage, const Spot& window, float seconds, float last);
  void Clear(); // for another level

private:
  struct Preview {
    std::optional<Stage::Sample> model;
    std::unique_ptr<ParticleEffects> effects;
    unsigned version = 0; // of the files, see Stage::VersionOf
    unsigned movedIn = 0; // the frame in which the effects have moved
    Vector low{}, high{};
    bool IsEmpty() const { return !model && !effects; }
  };
  struct Tile {
    Preview* preview;
    Spot corner, size;
    float top, bottom;
    bool turns;
  };
  static Preview Load(Stage& stage, const std::string& type);

  std::map<std::string, Preview> m_previews; // their places in the memory do not change
  std::vector<Tile> m_tiles;
  double m_spent = 0; // seconds of this frame for reading
};

} // namespace vexxed::editor
