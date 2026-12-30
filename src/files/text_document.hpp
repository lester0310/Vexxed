// A compiled text file (.atr, .ati) that can be changed and written again. Everything in it stays: the kinds of the parts, their depth and
// the spelling of their names, which the reader of compiled_text.hpp leaves out. The form of the file is described there.
#pragma once

#include "links.hpp" // SameName

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

struct TextNode {
  enum Type : std::uint8_t { kGroup = 1, kNamedGroup = 2, kBytes = 3, kSmall = 5, kShort = 6, kLong = 7, kFloat = 10, kText = 11 };

  std::uint8_t head = 0x40 | kGroup; // the type, whether there is a count, and how the size is stored
  std::uint8_t depth = 0;
  std::optional<std::uint16_t> count{};
  std::string name;
  std::string text;                  // of a kNamedGroup
  std::vector<std::uint8_t> bytes{}; // of everything that is no group
  std::vector<TextNode> parts{};     // of a group

  bool operator==(const TextNode&) const = default;

  int Kind() const { return head & 0x1F; }
  bool IsGroup() const { return Kind() == kGroup || Kind() == kNamedGroup; }
  bool IsText() const { return Kind() == kText; }
  bool IsNumber() const { return Kind() >= 4 && Kind() <= kFloat; }

  // The first part with this name, in any spelling, or null
  const TextNode* Find(std::string_view wanted) const;
  TextNode* Find(std::string_view wanted);

  std::vector<double> Numbers() const;
  double Number(double other = 0) const;
  // They keep their type, except that whole numbers get a wider one if they need it.
  void SetNumbers(const std::vector<double>& numbers);
  std::string Text() const; // up to its 0
  void SetText(std::string_view value);

  static TextNode Floats(std::string_view name, const std::vector<double>& numbers, std::uint8_t depth);
  static TextNode Whole(std::string_view name, long long number, std::uint8_t depth);
  static TextNode Words(std::string_view name, std::string_view text, std::uint8_t depth);
  static TextNode Group(std::string_view name, std::vector<TextNode> parts, std::uint8_t depth);
};

// Calls `visit` for all parts with this name, in this node and in those below it.
template <class Node, class Visit>
void VisitNamed(Node& node, std::string_view name, const Visit& visit) {
  for (auto& part : node.parts) {
    if (SameName(part.name, name))
      visit(part);
    VisitNamed(part, name, visit);
  }
}

struct TextDocument {
  std::string kind = "ati"; // three letters
  std::vector<TextNode> parts;

  // Returns nothing, and a message in `error`, if the data is not valid.
  static std::optional<TextDocument> Read(const std::vector<std::uint8_t>& file, std::string& error);
  // An unchanged document gives the same bytes again.
  std::vector<std::uint8_t> Write() const;
};

} // namespace vexxed
