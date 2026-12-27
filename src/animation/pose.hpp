// Moves the vertices of a character as an animation says.
//
// The rules follow CSkeleton::Evaluate in skeleton.cpp of Vexx Decompiled.
#pragma once

#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/matrix.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace vexxed {

class Face; // see face.hpp

// What to do with each bone's vertices, which are stored at rest, at this moment of the animation. After
// its end, the animation starts again. The character and the animation must have the same number of bones.
// The ground is at height 0. The character stays in its place: where the animation walks to is up to the game.
// `carried`: see TakePose.
constexpr std::uint32_t kStaysInPlace = 1 | 4;
std::vector<Matrix> PoseBones(const Character& character, const Animation& animation, float seconds, std::uint32_t carried = kStaysInPlace);

// Where a repeating animation is after so many seconds: from 0 to its length.
float TimeIn(const Animation& animation, float seconds);

// The same in steps, to go from one animation to another: how the bones are turned and moved at this moment, a
// mixture of two of these (0 is all `a`, 1 is all `b`), and what that does with the vertices.
// `carried`: along which axes (1: x, 4: z) the animation would move the object itself, so that they are not in the pose. This is the
// setting MF of a mode (CActor::SetAnimation). The others are shown, as when someone jumps to another place in a scene.
std::vector<Animation::Key> TakePose(const Animation& animation, float seconds, std::uint32_t carried = kStaysInPlace);
std::vector<Animation::Key> BlendPoses(const std::vector<Animation::Key>& a, const std::vector<Animation::Key>& b, float amount);
std::vector<Matrix> PoseBones(const Character& character, const std::vector<Animation::Key>& pose);

// Something that changes the bones on top of an animation: for each one, how its parent lies in the model, and how it lies
// itself against its parent. Parents come first, so what is changed there moves the others too.
using BoneChange = std::function<void(std::size_t number, const Matrix& parent, Matrix& bone)>;
std::vector<Matrix> PoseBones(const Character& character, const std::vector<Animation::Key>& pose, const BoneChange& change);
// For a neck: how the bone lies against its parent when it does not move, but is bent up or down by so many radians
Matrix BendAtRest(const Character& character, std::size_t bone, float angle);
// The same for a head, bent down, which also turns aside, around this axis of its own. `isSwapped`: around that of its parent, and down around its own
Matrix TurnAtRest(const Character& character, std::size_t bone, float down, float aside, std::size_t axis, bool isSwapped = false);
Matrix RestTurn(const Character::Bone& bone); // from the model at rest to the bone, without the move

// Where the joint is at which a bone begins. `bones`: what PoseBones returns
std::array<float, 3> JointOf(const Character& character, const std::vector<Matrix>& bones, std::size_t bone);
// The same for a point that is fixed to a bone: measured from the joint, in the directions that the bone has at rest
std::array<float, 3> PlaceOnBone(const Character& character, const std::vector<Matrix>& bones, std::size_t bone, const std::array<float, 3>& point);

// The bones of an arm that holds on to something. The glove begins at `glove`, and the last finger ends at `hand`.
struct Arm {
  std::size_t shoulder, elbow, glove, wrist, hand;
  float outside; // 1 if this arm is on the side of larger x, else -1
};
// Moves an arm, and all that hangs on it, so that the hand is about at `target`. The glove always covers the arm: it starts
// close to the shoulder and points to the target, whatever the length of the arm. `back`: where the back of the hand looks.
// `amount`: 0 changes nothing, 1 all.
void HoldOn(const Character& character, std::vector<Matrix>& bones, const Arm& arm, const std::array<float, 3>& target,
            const std::array<float, 3>& back, float amount);

// Finds the corners of the box around the character during the whole animation.
void FindBox(const Character& character, const Animation& animation, std::array<float, 3>& low, std::array<float, 3>& high);

// Writes the moved vertices to `out`. `face`: the expression of this moment, or null; it must belong to the character
void MoveVertices(const Character& character, const std::vector<Matrix>& bones, std::vector<Character::Vertex>& out,
                  const Face* face = nullptr);

} // namespace vexxed
