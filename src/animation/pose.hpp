// Moves the vertices of a character as an animation says.
//
// The rules follow CSkeleton::Evaluate in skeleton.cpp of Vexx Decompiled.
#pragma once

#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/matrix.hpp"

#include <array>
#include <vector>

namespace vexxed {

class Face; // see face.hpp

// What to do with each bone's vertices, which are stored at rest, at this moment of the animation. After
// its end, the animation starts again. The character and the animation must have the same number of bones.
// The ground is at height 0. The character stays in its place: where the animation walks to is up to the game.
std::vector<Matrix> PoseBones(const Character& character, const Animation& animation, float seconds);

// Where a repeating animation is after so many seconds: from 0 to its length.
float TimeIn(const Animation& animation, float seconds);

// The same in steps, to go from one animation to another: how the bones are turned and moved at this moment, a
// mixture of two of these (0 is all `a`, 1 is all `b`), and what that does with the vertices.
std::vector<Animation::Key> TakePose(const Animation& animation, float seconds);
std::vector<Animation::Key> BlendPoses(const std::vector<Animation::Key>& a, const std::vector<Animation::Key>& b, float amount);
std::vector<Matrix> PoseBones(const Character& character, const std::vector<Animation::Key>& pose);

// Where the joint is at which a bone begins. `bones`: what PoseBones returns
std::array<float, 3> JointOf(const Character& character, const std::vector<Matrix>& bones, std::size_t bone);

// Bends an arm, and all that hangs on it, so that the hand is at `target`, or as near as it can be. `hand` must hang on
// the bone `elbow`, and that on `shoulder`. `amount`: 0 changes nothing, 1 all.
struct Arm {
  std::size_t shoulder, elbow, hand;
};
void Reach(const Character& character, std::vector<Matrix>& bones, const Arm& arm, std::array<float, 3> target, float amount);

// Finds the corners of the box around the character during the whole animation.
void FindBox(const Character& character, const Animation& animation, std::array<float, 3>& low, std::array<float, 3>& high);

// Writes the moved vertices to `out`. `face`: the expression of this moment, or null; it must belong to the character
void MoveVertices(const Character& character, const std::vector<Matrix>& bones, std::vector<Character::Vertex>& out,
                  const Face* face = nullptr);

} // namespace vexxed
