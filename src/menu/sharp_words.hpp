// Draws the words of the menus anew, for screens that show more than a television. Without graphics.
//
// The menus are made of pictures of words. The English ones have 256 x 64 pixels, and most translated ones only 128 x 32. Both look
// blurry on a large screen. It takes two steps:
//   1. The small ones were made by halving large ones. So the large English pictures, halved, show how each small spot of a letter looks
//      when it is large. For each pixel, the most similar spot is found, and what halving had taken away there is added.
//   2. The black letters are separated from the glow behind them. Both become four times as large: the letters with sharp edges, and the
//      glow stays soft.
// A few words are too small for that. They are set from single letters, see made_words.hpp.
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

  // Whether this picture is such a word. `name`: as in the archive, but with the end ".tga"
  static bool IsWord(std::string_view name, const Texture& texture);

  // Gives a picture of the disc, or nothing if there is none.
  using Read = std::function<std::optional<Texture>(const std::string& name)>;
  // The first translated word takes longer, because the English ones are read first. Remembers what it has made.
  // For a word that is not on the disc, `texture` is empty. Returns `texture` if the other pictures are not as expected.
  Texture Sharpen(const std::string& name, const Texture& texture, const Read& read);

  // The same for the picture with the letters of a font. Returns another kind of picture as it is.
  static Texture SharpenLetters(const Texture& letters);

  enum class Kind { None, Dark, Light, Gray };
  struct Image;

private:
  class Examples;
  std::optional<Image> Enlarge(const std::string& name, const Image& small, const Read& read);

  std::map<Kind, std::unique_ptr<Examples>> m_examples;
  std::map<std::string, Texture> m_made;
};

} // namespace vexxed
