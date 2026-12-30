// Placing many objects: rows, circles and scattered ones, lining up, putting boxes side by side, and groups of objects that can be used again.
#pragma once

#include "level_document.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace vexxed::editor {

enum class Spread { Row, Circle, Scatter };
inline constexpr std::size_t kSpreads = 3;
struct SpreadInfo {
  const char *name, *help;
};
const SpreadInfo& InfoOf(Spread spread);
// Row: from one end to the other. Circle: around `from`, through `to`. Scatter: inside of that circle, not too close to each other, and always the same for one `seed`
std::vector<Vector> SpreadOut(Spread spread, const Vector& from, const Vector& to, std::size_t count, unsigned seed);

struct Box {
  Vector low, high;
};
// How far `moving` must go so that its sides touch those of a box that is near, or are flush with them. Only along these axes, and at most `reach`
Vector SnapToBoxes(const Box& moving, const std::vector<Box>& others, const std::array<bool, 3>& axes, float reach);

// Their paths come along.
void MoveObject(LevelDocument& document, Key key, const Vector& to, const std::string& label, unsigned gesture);
void LineUp(LevelDocument& document, const std::vector<Key>& keys, std::size_t axis, unsigned gesture); // with the last one
void SpaceEvenly(LevelDocument& document, const std::vector<Key>& keys, unsigned gesture);               // between the two that are farthest apart

// A group: objects with their paths, the links between them, and the models of the player's own that they need. `origin`: becomes 0, 0, 0.
// Links to objects that are not in the group are left out, and so are Vexx and what belongs to all of a level.
std::vector<TextNode> TakeGroup(const LevelDocument& document, const std::vector<Key>& keys, const Vector& origin);
std::vector<Key> PutGroup(LevelDocument& document, const std::vector<TextNode>& group, const Vector& place, const std::string& label); // the keys of its objects
std::string WriteGroup(const std::vector<TextNode>& group);
std::vector<TextNode> ReadGroup(const std::string& text); // empty if it is damaged

} // namespace vexxed::editor
