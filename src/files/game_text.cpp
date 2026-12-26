#include "game_text.hpp"

#include <algorithm>
#include <charconv>
#include <iterator>

namespace vexxed {
namespace {

struct LetterCode {
  std::string_view name;
  unsigned char letter; // place in the game's fonts
};

// Sorted by name.
constexpr LetterCode kLetterCodes[] = {
    {"Aacute", 0xA6}, {"Agrave", 0xA7}, {"Auml", 0x8E},   {"Ccedil", 0x86}, {"Eacute", 0x90}, {"Egrave", 0xA9},
    {"Iacute", 0xAA}, {"Igrave", 0xAB}, {"Iuml", 0xAC},   {"Ntilde", 0xA5}, {"Oacute", 0x9D}, {"Ograve", 0x9E},
    {"Ouml", 0x99},   {"Uacute", 0x9B}, {"Ucirc", 0x98},  {"Ugrave", 0x9C}, {"Uuml", 0x9A},   {"aacute", 0xA0},
    {"acirc", 0x83},  {"agrave", 0x85}, {"auml", 0x84},   {"ccedil", 0x87}, {"eacute", 0x82}, {"ecirc", 0x88},
    {"egrave", 0x8A}, {"iacute", 0xA1}, {"icirc", 0x8C},  {"iexcl", 0xAD},  {"igrave", 0x8D}, {"iquest", 0xA8},
    {"iuml", 0x8B},   {"ntilde", 0xA4}, {"oacute", 0xA2}, {"ocirc", 0x93},  {"ograve", 0x95}, {"ouml", 0x94},
    {"quot", 0x22},   {"szlig", 0xAF},  {"uacute", 0xA3}, {"ucirc", 0x97},  {"ugrave", 0x96}, {"uuml", 0x81},
};

std::string_view Trim(std::string_view text) {
  const std::size_t first = text.find_first_not_of(" \t\r");
  if (first == std::string_view::npos)
    return {};
  return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

// For "*name = value": returns the value if the name is the wanted one. `name` must be in lower case.
std::optional<std::string_view> ValueOf(std::string_view line, std::string_view name) {
  const std::size_t equals = line.find('=');
  if (line.empty() || line[0] != '*' || equals == std::string_view::npos)
    return std::nullopt;
  const std::string_view found = Trim(line.substr(1, equals - 1));
  const bool same = std::equal(found.begin(), found.end(), name.begin(), name.end(), [](char a, char b) {
    return (a >= 'A' && a <= 'Z' ? a - 'A' + 'a' : a) == b;
  });
  if (!same)
    return std::nullopt;
  return Trim(line.substr(equals + 1));
}

} // namespace

std::string TranslateEscapeSequences(std::string_view text) {
  std::string result;
  result.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '&') {
      const std::size_t end = text.find(';', i);
      if (end != std::string_view::npos) {
        const std::string_view name = text.substr(i + 1, end - i - 1);
        const auto* code = std::lower_bound(std::begin(kLetterCodes), std::end(kLetterCodes), name,
                                            [](const LetterCode& entry, std::string_view value) { return entry.name < value; });
        if (code != std::end(kLetterCodes) && code->name == name) {
          result += static_cast<char>(code->letter);
          i = end;
          continue;
        }
      }
      result += '&';
    } else if (text[i] == '\\') {
      if (++i == text.size())
        break;
      const char letter = text[i];
      result += letter == 'n' || letter == 'N' ? '\n' : letter == 't' || letter == 'T' ? '\t' : letter;
    } else {
      result += text[i];
    }
  }
  return result;
}

std::string TranslatedName(const std::string& file, int language) {
  constexpr const char* kFolders[] = {"", "", "", "french", "german", "japanese", "spanish", "italian"};
  const std::size_t slash = file.rfind('\\');
  const std::string folder = kFolders[std::clamp(language, 0, 7)];
  return folder.empty() || slash == std::string::npos ? file : file.substr(0, slash + 1) + folder + file.substr(slash);
}

std::optional<GameTexts> ParseTexts(const std::vector<std::uint8_t>& file, std::string& error) {
  const std::string_view all(reinterpret_cast<const char*>(file.data()), file.size());
  GameTexts texts;
  std::optional<int> key;
  int number = 0;
  for (std::size_t start = 0; start < all.size();) {
    const std::size_t end = std::min(all.find('\n', start), all.size());
    const std::string_view line = Trim(all.substr(start, end - start));
    start = end + 1;
    ++number;
    if (line.empty())
      continue;
    if (const auto value = ValueOf(line, "key")) {
      int parsed = 0;
      const auto result = std::from_chars(value->data(), value->data() + value->size(), parsed);
      if (result.ec == std::errc{} && result.ptr == value->data() + value->size()) {
        key = parsed;
        continue;
      }
    } else if (const auto text = ValueOf(line, "value")) {
      if (key && text->size() >= 2 && text->front() == '"' && text->back() == '"') {
        if (*key != 0)
          texts.emplace(*key, TranslateEscapeSequences(text->substr(1, text->size() - 2)));
        continue;
      }
    }
    error = "line " + std::to_string(number) + " of the text file is not valid";
    return std::nullopt;
  }
  return texts;
}

} // namespace vexxed
