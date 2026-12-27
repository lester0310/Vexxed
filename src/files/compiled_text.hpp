// Reader for the game's compiled text files (.atr, .ati): text files of the developers in a compact form.
//
// The byte 1 and three letters for the kind of file, then parts, one after the other. A part, big-endian:
//   u8 type and flags: 0x1F type, 0x20 a count follows, 0xC0 how the size is stored; u8 depth
//   size: none, u8, u16 or u32; u16 count, if there is one
//   u8 length of the name, the name, 0
//   the contents: `size` bytes
// Types: 3 any bytes; 1 a group of parts; 2 the same, but with a text in front (u8 length, the text, 0); 4 and 5 s8, 6 s16,
// 7 s32, 8 u8, 9 u16, 10 f32, each a list; 11 text.
// The rules follow compiled_text_part.cpp of Vexx Decompiled.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct TextPart {
  std::string name; // in small letters
  std::string text;
  std::vector<double> numbers;
  std::vector<TextPart> parts;
  std::vector<std::string> texts{}; // of a part that is a list of texts

  // The first part with this name, or null.
  const TextPart* Find(const char* wanted) const;
  // The first number, or `other` if there is none.
  double Number(double other = 0) const { return numbers.empty() ? other : numbers[0]; }
};

// Returns the parts of the file, or nothing and a message in `error` if the data is not valid.
std::optional<std::vector<TextPart>> ParseCompiledText(const std::vector<std::uint8_t>& file, std::string& error);

} // namespace vexxed
