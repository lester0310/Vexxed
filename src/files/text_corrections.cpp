#include "text_corrections.hpp"

#include "game_files.hpp"

#include <algorithm>

namespace vexxed {

extern const std::span<const TextCorrection> kFrenchCorrections, kGermanCorrections, kSpanishCorrections, kItalianCorrections;

std::span<const TextCorrection> CorrectionsOf(int language) {
  switch (language) {
    case 3: return kFrenchCorrections;
    case 4: return kGermanCorrections;
    case 6: return kSpanishCorrections;
    case 7: return kItalianCorrections;
    default: return {};
  }
}

std::string CorrectText(std::string text, std::string_view wrong, std::string_view right) {
  if (wrong.empty())
    return text;
  const auto isRight = [&](std::size_t at) {
    for (std::size_t inside = right.find(wrong); inside != std::string_view::npos; inside = right.find(wrong, inside + 1))
      if (at >= inside && std::string_view(text).substr(at - inside, right.size()) == right)
        return true;
    return false;
  };
  for (std::size_t at = text.find(wrong); at != std::string::npos;) {
    if (isRight(at)) {
      at = text.find(wrong, at + wrong.size());
      continue;
    }
    text.replace(at, wrong.size(), right);
    at = text.find(wrong, at + right.size());
  }
  return text;
}

void CorrectTexts(std::string_view name, GameTexts& texts) {
  std::string wanted(name);
  std::transform(wanted.begin(), wanted.end(), wanted.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c == '/' ? '\\' : c; });
  const GameTexts original = texts;
  for (const int language : {3, 4, 6, 7})
    for (const TextCorrection& correction : CorrectionsOf(language)) {
      const auto text = texts.find(correction.number);
      if (text != texts.end() && wanted == TranslatedName("data\\text\\" + std::string(correction.file) + ".txm", language))
        text->second = CorrectText(std::move(text->second), TranslateEscapeSequences(correction.wrong), TranslateEscapeSequences(correction.right));
    }
  for (auto& [number, text] : texts)
    if (text.find_first_not_of(" \n") == std::string::npos) // never less than the disc has
      text = original.at(number);
}

std::optional<GameTexts> ReadTexts(GameFiles& files, const std::string& name, std::string& error) {
  const auto contents = files.Read(name, error);
  auto texts = contents ? ParseTexts(*contents, error) : std::nullopt;
  if (texts)
    CorrectTexts(name, *texts);
  return texts;
}

} // namespace vexxed
