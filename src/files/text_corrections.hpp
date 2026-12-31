// Corrects the mistakes in the translated texts of the discs while the game reads them. The files stay as they are.
//
// The Spanish pause menu had "Giro al Eje" (a spin to the axle) for "Warp to Hub", for example. Every disc has its own wording, so a
// correction names only the wrong words. Where a disc or a mod has other words, nothing changes. The English texts stay as they are.
#pragma once

#include "game_text.hpp"

#include <span>
#include <string>
#include <string_view>

namespace vexxed {

class GameFiles;

struct TextCorrection {
  std::string_view file; // without its folder and ".txm"
  int number;
  std::string_view wrong, right; // written as in the file, see TranslateEscapeSequences
};

// `language`: see LevelLinks::Language. Those of one text count in this order.
std::span<const TextCorrection> CorrectionsOf(int language);

// Puts `right` in the place of `wrong` everywhere, but not where `wrong` is already a part of `right`.
std::string CorrectText(std::string text, std::string_view wrong, std::string_view right);

// `name`: of the file, such as "data\\text\\spanish\\addendum.txm"
void CorrectTexts(std::string_view name, GameTexts& texts);

// Reads a file of texts for the game, with the corrections. Returns nothing, and a message in `error`, if that is not possible.
std::optional<GameTexts> ReadTexts(GameFiles& files, const std::string& name, std::string& error);

} // namespace vexxed
