// How characters look while they flash after a hit: all of them has one material.
#pragma once

#include "files/character.hpp"
#include "files/film.hpp"
#include "model.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class HitLooks {
public:
  enum class Who { Vexx, Creature };
  using ReadFile = std::function<std::optional<std::vector<std::uint8_t>>(const std::string& name)>;
  using ReadTextures = std::function<std::vector<Film>(const std::vector<std::string>& names)>;

  // Looks that are missing are left out.
  void Load(const ReadFile& read, const ReadTextures& readTextures);

  // Lets this character flash in the next call of DrawModels.
  void Show(std::vector<PlacedCharacter>& characters, std::size_t number, Who who);
  // After it
  void Restore(std::vector<PlacedCharacter>& characters);

private:
  struct Look {
    std::vector<Character::Material> materials;
    std::vector<Film> textures;
  };
  std::array<std::array<Look, 3>, 2> m_looks; // for materials with one, two and three layers
  std::map<std::size_t, Look> m_used;         // for each character that has flashed. While it flashes, how it looks usually
  std::vector<std::size_t> m_shown;
};

} // namespace vexxed
