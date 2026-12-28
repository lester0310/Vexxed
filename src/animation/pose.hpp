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

// CDynamicMeshBase::GetTranslationMasks: bits 1/2/4 suppress x/y/z in pose (keep=0), bits 8/16/32 extract x/y/z as root motion (remove=1).
struct TranslationMasks {
  std::array<float, 3> keep{1, 1, 1};
  std::array<float, 3> remove{0, 0, 0};
};
TranslationMasks GetTranslationMasks(std::uint32_t flags);

// CDynamicMeshBase::GetBlendEval: blend curves for transitions and animation pairs.
enum class BlendCurve { None = 0, Linear = 1, Accel = 2, Decel = 3, SlowInOut = 4 };
float EvaluateBlend(BlendCurve curve, float t);

// Plays single animations or playlists with forward/backward/ping-pong modes, phase-preserving transitions,
// blend curves, and root motion extraction (CDynamicMeshBase::SetAnimation / SetupNextAnim / Update).
class AnimationPlayer {
public:
  struct Request {
    const Animation* animation = nullptr;
    int mode = 0; // 0 loop, 1 once, 2 rev-loop, 3 rev-once, 4 pingpong-loop, 5 pingpong-once, 6 rev-pingpong-loop, 7 rev-pingpong-once
    float speed = 1;
    std::uint32_t masks = 0; // GetTranslationMasks bits
    BlendCurve blend = BlendCurve::None;
    float blendTime = 0;
    bool waitForEnd = false;
    bool keepPhase = false;
  };

  void SetAnimation(const Request& request);
  void SetAnimation(std::vector<Request> playlist);
  void Update(float seconds);
  float Time() const { return m_time; }
  float PreviousTime() const { return m_lastTime; }
  bool ReachedEnd() const { return m_reachedEnd; }
  const Animation* Current() const { return m_current; }
  std::array<float, 3> RootMovement() const { return m_rootMovement; }
  std::vector<Animation::Key> Pose() const;

private:
  void StartNext();
  void StepTime(float seconds);

  std::vector<Request> m_queue;
  std::size_t m_queueIndex = 0;
  const Animation* m_current = nullptr;
  int m_mode = 0;
  int m_direction = 1;
  float m_speed = 1;
  TranslationMasks m_masks{};
  float m_time = 0, m_lastTime = 0;
  bool m_waitForEnd = false, m_reachedEnd = false, m_started = false;
  BlendCurve m_curve = BlendCurve::Linear;
  float m_blendTime = 0, m_blendLength = 0, m_poseBlend = 1;
  std::vector<Animation::Key> m_fromPose;
  std::array<float, 3> m_lastRoot{}, m_rootMovement{};
};

// The same in steps, to go from one animation to another: how the bones are turned and moved at this moment, a
// mixture of two of these (0 is all `a`, 1 is all `b`), and what that does with the vertices.
// `carried`: along which axes (1: x, 2: y, 4: z) the animation would move the object itself, so that they are not in the pose;
// bits 16/32/64 suppress x/y/z entirely (MF of a mode in CActor::SetAnimation).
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

// Writes the moved vertices to `out`, and returns the box around them. `face`: the expression of this moment, or null; it must
// belong to the character
Box MoveVertices(const Character& character, const std::vector<Matrix>& bones, std::vector<Character::Vertex>& out,
                  const Face* face = nullptr);

} // namespace vexxed
