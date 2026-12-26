// Reader for the game's text files (.txm): lines of  *key = NUMBER  and  *value = "TEXT".
//
// The rules follow text_group.cpp of Vexx Decompiled: key 0 is not used, and the first text of a key
// counts. The result uses the letter codes of the game's fonts, not those of a computer.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

using GameTexts = std::map<int, std::string>;

// Turns \n, \t and codes such as &uuml; into single letters. A backslash before another letter is dropped.
std::string TranslateEscapeSequences(std::string_view text);

// The file in another language: "data\\text\\menu.txm" becomes "data\\text\\german\\menu.txm". See LevelLinks::Language.
std::string TranslatedName(const std::string& file, int language);

// Returns nothing, and a message in `error`, if a line is neither a key nor a value.
std::optional<GameTexts> ParseTexts(const std::vector<std::uint8_t>& file, std::string& error);

} // namespace vexxed
