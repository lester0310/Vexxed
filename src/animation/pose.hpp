// Moves the vertices of a character as an animation says.
//
// The rules follow CSkeleton::Evaluate in skeleton.cpp of Vexx Decompiled.
#pragma once

#include "files/animation.hpp"
#include "files/character.hpp"

#include <array>
#include <vector>

namespace vexxed {

// Turns and moves a point: 3 rows of 4 numbers, the last of each row is the move.
using Matrix = std::array<std::array<float, 4>, 3>;

// What to do with each bone's vertices, which are stored at rest, at this moment of the animation. After
// its end, the animation starts again. The character and the animation must have the same number of bones.
// The ground is at height 0. The character stays in its place: where the animation walks to is up to the game.
std::vector<Matrix> PoseBones(const Character& character, const Animation& animation, float seconds);

// Finds the corners of the box around the character during the whole animation.
void FindBox(const Character& character, const Animation& animation, std::array<float, 3>& low, std::array<float, 3>& high);

// Writes the moved vertices to `out`.
void MoveVertices(const Character& character, const std::vector<Matrix>& bones, std::vector<Character::Vertex>& out);

} // namespace vexxed
