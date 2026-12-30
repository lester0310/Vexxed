// Paths that the player draws: which object follows them, their points and their times. The curves are those of files/paths.hpp.
#pragma once

#include "level_document.hpp"

#include "files/paths.hpp"

#include <optional>
#include <vector>

namespace vexxed::editor {

// As the game reads it. Nothing without points
std::optional<LevelPath> CurveOf(const TextNode& path);

std::optional<Key> PathOf(const LevelDocument& document, Key object); // that this object follows
// A new path that goes there and back, from the place of the object to `way` beside it. The object follows it from now on.
Key AddPath(LevelDocument& document, Key object, const Vector& way, unsigned gesture);
void LeavePath(LevelDocument& document, Key object, unsigned gesture); // also deletes the path, if no other object needs it

// The new point gets the number `at`, from 0. Its time is what its way takes at the usual speed of this path.
void InsertPoint(LevelDocument& document, Key path, std::size_t at, const Vector& place, unsigned gesture);
void RemovePoint(LevelDocument& document, Key path, std::size_t point); // two stay

struct PointTimes {
  float travel = 0, pause = 0; // seconds to get here and to wait here
};
PointTimes TimesOf(const TextNode& path, std::size_t point);
void SetTimes(TextNode& path, std::size_t point, const PointTimes& times);
// Meters in a second on all of the way, and the same number everywhere from now on
float SpeedOf(const TextNode& path);
void SetSpeed(TextNode& path, float speed);
bool IsStraight(const TextNode& path); // from point to point, and slower near each of them
void SetStraight(TextNode& path, bool isStraight);

// Whether the object waits at the start until a link lets it go
bool WaitsForLink(const TextNode& object);
void SetWaitsForLink(TextNode& object, bool waits);

} // namespace vexxed::editor
