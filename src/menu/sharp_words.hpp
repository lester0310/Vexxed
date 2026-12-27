// Makes the words of the menus sharp in every language. Without graphics.
//
// The menus are made of pictures of words. The disc has the English ones with 256 x 64 pixels, but most translated ones only with
// 128 x 32, which was enough for a television. The small ones were made by halving large ones, and some words, such as "Rumble", are
// there in both sizes. So the large English pictures, halved, show how each small spot of a letter looks when it is large. To enlarge
// a picture, SharpWords finds for each of its pixels the most similar spot, and adds what halving had taken away there.
#pragma once

#include "files/texture.hpp"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace vexxed {

class SharpWords {
public:
  SharpWords();
  ~SharpWords();

  // Whether this picture is a word that is smaller than it should be. `name`: as in the archive, but with the end ".tga"
  static bool IsSmall(std::string_view name, const Texture& texture);

  // Gives a picture of the disc, or nothing if there is none.
  using Read = std::function<std::optional<Texture>(const std::string& name)>;
  // Twice as wide and high. The first word takes longer, because the English ones are read first. Remembers what it has made.
  // Returns `small` if the English pictures are not as expected.
  Texture Enlarge(const std::string& name, const Texture& small, const Read& read);

private:
  class Examples;
  std::map<std::string, std::unique_ptr<Examples>> m_examples; // by the kind of picture: dark, light or gray
  std::map<std::string, Texture> m_made;
};

} // namespace vexxed
