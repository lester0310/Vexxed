// The rules follow PlayerObject.cpp of Vexx Decompiled: UpdateLeaning, ActualLeaningRootBoneCallBack,
// ActualLeaningSpineBoneCallBack, FootTrackingBoneCallBack, ClimbingLegsBoneCallBack, HeadTrackCallBack and IdentityBoneCallBack; and InterestManager.cpp.
#include "player/vexx_posture.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

using namespace vector_math;

constexpr float kPi = 3.14159265f, kRadians = kPi / 180;
constexpr std::size_t kHips = 0, kBack = 1, kNeck = 3, kHead = 4, kEyes[2] = {9, 10}, kArm = 29, kArmEnds = 32, kLeftLeg = 45, kLeftFoot = 47, kRightLeg = 49, kRightFoot = 51, kBones = 54;

float ModAngle(float angle) { return std::remainder(angle, 2 * kPi); }

// The original goes a part of the way in each frame, of which there are 60 in a second.
float PartIn(float part, float seconds) { return 1 - std::pow(1 - part, seconds * 60); }

Matrix TurnAround(const Vector& axis, float angle) {
  const float c = std::cos(angle), s = std::sin(angle), d = 1 - c;
  const auto [x, y, z] = axis;
  return {{{c + x * x * d, x * y * d - z * s, x * z * d + y * s, 0},
           {x * y * d + z * s, c + y * y * d, y * z * d - x * s, 0},
           {x * z * d - y * s, y * z * d + x * s, c + z * z * d, 0}}};
}

// First around z, then x, then y
Matrix TurnBy(float x, float y, float z) {
  return Multiply(TurnAround({0, 1, 0}, y), Multiply(TurnAround({1, 0, 0}, x), TurnAround({0, 0, 1}, z)));
}

// The way back of something that only turns
Matrix Back(const Matrix& m) {
  return {{{m[0][0], m[1][0], m[2][0], 0}, {m[0][1], m[1][1], m[2][1], 0}, {m[0][2], m[1][2], m[2][2], 0}}};
}

// A part of the turn that leads from `a` to `b`, the short way
Matrix Between(const Matrix& a, const Matrix& b, float amount) {
  const Matrix way = Multiply(b, Back(a));
  const Vector twist = {way[2][1] - way[1][2], way[0][2] - way[2][0], way[1][0] - way[0][1]};
  const float sine = Length(twist) / 2, cosine = (way[0][0] + way[1][1] + way[2][2] - 1) / 2;
  if (sine < 1e-4f)
    return cosine > 0 ? a : b; // the same, or the opposite, which has no short way
  return Multiply(TurnAround(twist * (1 / (2 * sine)), std::atan2(sine, cosine) * amount), a);
}

// The turn that lays something flat on the ground. Nothing where that is flat itself
std::optional<Matrix> TurnToGround(const Vector& ground) {
  const float across = std::hypot(ground[0], ground[2]);
  if (across < 1e-4f)
    return std::nullopt;
  return TurnAround({ground[2] / across, 0, -ground[0] / across}, std::atan2(across, ground[1]));
}

// How far they can turn: up and to the side, less than 0, and the other way
struct Limits {
  float up, down, side;
};
constexpr Limits kNeckLimits = {-50 * kRadians, 70 * kRadians, 30 * kRadians}, kHeadLimits = {-30 * kRadians, 80 * kRadians, 60 * kRadians};

} // namespace

std::optional<Vector> FindInterest(const std::vector<Interest>& things, const Vector& eye, float yaw, const SolidWorld& solids) {
  constexpr float kMostSide = 100 * kRadians; // fPLAYER_INTEREST_FOV. Its 90 degrees up and down are all there is.
  constexpr float kThick = 0.1f;
  const Interest* best = nullptr;
  float most = 0;
  for (const Interest& thing : things) {
    const Vector way = thing.place - eye;
    const float distance = Length(way);
    if (!(distance <= thing.range) || thing.range <= 0 || std::fabs(ModAngle(std::atan2(way[0], way[2]) - yaw - kPi)) > kMostSide)
      continue;
    if (const float interest = 1 - distance / thing.range; interest > most) {
      most = interest;
      best = &thing;
    }
  }
  if (!best)
    return std::nullopt;
  if (const auto hit = solids.FindHit(eye, best->place - eye, kThick); hit && hit->object != best->solid)
    return std::nullopt; // he does not look for another one then
  return best->place;
}

void VexxPosture::Update(const VexxSettings& settings, const Vexx& vexx, Clip clip, const std::optional<Vector>& interest, float seconds) {
  if (seconds <= 0)
    return;
  m_slides = vexx.action == Vexx::Action::Slide;

  // The ground
  const Vector ground = vexx.onGround ? vexx.Ground() : Vector{0, 1, 0};
  m_ground = Direction(m_ground + (ground - m_ground) * PartIn(m_slides ? 0.13f : 0.26f, seconds), {0, 1, 0});

  // The wall that he holds on to
  constexpr float kFromBehind = 0.7f, kLow = 0.3f;
  m_legs.reset();
  if (vexx.Holds())
    m_legs = Probe{vexx.position - vexx.Forward() * kFromBehind - Vector{0, kLow, 0}, vexx.Forward() * kFromBehind};

  // Curves
  constexpr float kMostLean = 20 * kRadians, kStanding = 0.1f;
  float lean = 0;
  const auto speed = [](const Vector& v) { return std::hypot(v[0], v[2]); };
  if (vexx.onGround && speed(vexx.velocity) > kStanding && speed(m_velocity) > kStanding) {
    const float change = ModAngle(std::atan2(vexx.velocity[0], vexx.velocity[2]) - std::atan2(m_velocity[0], m_velocity[2]));
    lean = std::clamp(change / (seconds * 60) / 2 * Length(vexx.velocity), -kMostLean, kMostLean);
  }
  m_curveLean += (lean - m_curveLean) * PartIn(0.13f, seconds);
  m_velocity = vexx.velocity;

  // Slides: how far the player steers to the side
  if (m_slides) {
    constexpr float kMost = 35 * kRadians, kFastSquare = 100;
    const float fast = std::min(Dot(vexx.velocity, vexx.velocity), kFastSquare) / kFastSquare;
    const float wanted = std::clamp(vexx.SlideTurn() * (120.0f / 180) * fast, -kMost, kMost);
    m_slideLean += (wanted - m_slideLean) * PartIn(0.02f, seconds);
  } else {
    m_slideLean = 0;
  }

  // His head
  m_clipTime = clip == std::exchange(m_clip, clip) ? m_clipTime + seconds : 0;
  if (clip == Clip::Sneak || clip == Clip::Walk || clip == Clip::Jog || clip == Clip::Run)
    m_mayLook = m_clipTime >= 1; // not while he still changes his speed
  else if (clip == Clip::Idle)
    m_mayLook = true;
  m_eyesRest = m_mayLook && settings.Get(clip).turnsHead;
  const bool looks = interest && m_eyesRest;
  constexpr float kStarts = 0.09f * 60; // a second
  m_looks = std::clamp(m_looks + (looks ? kStarts : -kStarts) * seconds, 0.0f, 1.0f);
  Angles aim;
  if (interest) {
    const Vector way = *interest - vexx.position;
    aim = {-std::atan2(way[1], std::hypot(way[0], way[2])), ModAngle(std::atan2(way[0], way[2]) - vexx.yaw - kPi)};
  }
  for (Angles* part : {&m_neck, &m_head}) {
    part->down = ModAngle(part->down + ModAngle(aim.down - part->down) * PartIn(0.04f, seconds));
    part->left = ModAngle(part->left + ModAngle(aim.left - part->left) * PartIn(0.04f, seconds));
  }
}

std::vector<Matrix> VexxPosture::PoseBones(const Character& character, const std::vector<Animation::Key>& pose, const Matrix& place,
                                           const SolidWorld& solids) const {
  if (character.bones.size() != kBones)
    return vexxed::PoseBones(character, pose);
  // From the level to the model. He can be larger or smaller for a moment.
  Matrix toModel = Back(place);
  const float size = Length({place[0][0], place[1][0], place[2][0]});
  for (auto& row : toModel)
    for (float& value : row)
      value /= size;
  const auto flat = TurnToGround(m_ground);
  // The same turn, seen from the model
  const auto toGround = flat ? std::optional(Multiply(toModel, Multiply(*flat, Back(toModel)))) : std::nullopt;
  const float looks = 1 - std::cos(m_looks * kPi / 2);
  constexpr float kLegs = 0.2f, kMostBend = 70 * kRadians; // the thickness of his legs
  const auto wall = m_legs ? solids.FindHit(m_legs->from, m_legs->way, kLegs) : std::nullopt;
  const float bend = wall ? (1 - wall->fraction) * kMostBend : 0;

  const auto lookAt = [&](const Angles& angles, const Limits& limits, const Matrix& now) {
    const float down = std::clamp(angles.down, limits.up, limits.down), left = std::clamp(angles.left, -limits.side, limits.side);
    return Between(now, TurnBy(kPi - down, left, kPi / 2), looks);
  };
  // `bone`: how it is turned within the model, or against its parent
  return vexxed::PoseBones(character, pose, [&](std::size_t number, const Matrix& parent, Matrix& bone) {
    const auto turnTo = [&](const Matrix& inModel) { // keeps its place
      const Matrix turned = Multiply(Back(parent), inModel);
      for (std::size_t i = 0; i < 3; ++i)
        for (std::size_t j = 0; j < 3; ++j)
          bone[i][j] = turned[i][j];
    };
    if (number == kHips && toGround) {
      constexpr float kHigh = 0.35f; // the middle of the turn is this much below the hips
      Matrix turn = *toGround;
      if (m_slideLean != 0)
        turn = Multiply(turn, TurnAround({0, 0, 1}, m_slideLean));
      const Vector hips = {bone[0][3], bone[1][3], bone[2][3]};
      const Vector moved = hips + Rotate(turn, {0, kHigh, 0}) - Vector{0, kHigh, 0};
      bone = Multiply(turn, bone);
      for (std::size_t i = 0; i < 3; ++i)
        bone[i][3] = moved[i];
    } else if (number == kBack && !m_slides) {
      // His back stays upright, whatever his legs do. It leans only in curves.
      const Matrix back = Back(parent);
      Matrix turn = TurnAround(Rotate(back, {0, 0, 1}), m_curveLean);
      if (toGround)
        turn = Multiply(Multiply(back, Multiply(Back(*toGround), Back(back))), turn);
      bone = Multiply(bone, turn);
    } else if (number == kNeck && looks > 0) {
      turnTo(lookAt(m_neck, kNeckLimits, Multiply(parent, bone)));
    } else if (number == kHead && looks > 0) {
      turnTo(lookAt(m_head, kHeadLimits, Multiply(parent, bone)));
    } else if ((number == kEyes[0] || number == kEyes[1]) && m_eyesRest) {
      // They look straight ahead, as in the model at rest.
      turnTo(Multiply(parent, Multiply(RestTurn(character.bones[kHead]), Back(RestTurn(character.bones[number])))));
    } else if (number >= kArm && number <= kArmEnds && m_pointsAt) { // ActualArmTrackEnemyCallBack: from the shoulder to the hand
      const Matrix now = Multiply(parent, bone);
      const Vector way = *m_pointsAt - Transform(place, {now[0][3], now[1][3], now[2][3]});
      const float up = std::atan2(way[1], std::hypot(way[0], way[2]));
      turnTo(Multiply(toModel, TurnBy(kPi, std::atan2(way[0], way[2]) - kPi / 2, -up)));
    } else if ((number == kLeftLeg || number == kRightLeg) && bend > 0) {
      bone = Multiply(bone, TurnAround({0, 1, 0}, bend));
    } else if ((number == kLeftFoot || number == kRightFoot) && m_slides) {
      const Matrix foot = number == kRightFoot ? TurnBy(62 * kRadians, -40 * kRadians, 56 * kRadians)
                                               : TurnBy(-118 * kRadians, 8 * kRadians, 36 * kRadians);
      constexpr float kAbove = 0.3f, kBelow = 1, kThick = 0.05f;
      const Vector from = Transform(place, {parent[0][3], parent[1][3], parent[2][3]}) + Vector{0, kAbove, 0};
      const auto hit = solids.FindHit(from, {0, -kBelow, 0}, kThick);
      const auto lies = TurnToGround(hit ? hit->normal : Vector{0, 1, 0});
      turnTo(lies ? Multiply(toModel, Multiply(*lies, Multiply(Back(toModel), foot))) : foot);
    }
  });
}

// IdleAdvance and SkidToStopAdvance: he lifts a knee, turns on one foot, and puts the other one down.
void Vexx::TurnFeet() {
  constexpr float kLeast = 10 * kRadians, kAlmost = 110 * kRadians;
  const float turn = m_turnLeft;
  if (turn != 0) {
    if (std::fabs(turn) >= kLeast && m_turn != Clip::TurnKneeUp)
      m_turn = turn < 0 ? Clip::TurnRight : Clip::TurnLeft;
  } else if (m_turn && m_turn != Clip::TurnLowerKnee) {
    m_turn = Clip::TurnLowerKnee;
    m_actionTime = 0;
  }
  if ((m_turn == Clip::TurnLeft || m_turn == Clip::TurnRight) && m_wantedSpeed == 0 && std::fabs(turn) < kAlmost)
    m_turn = Clip::TurnKneeUp;
}

} // namespace vexxed
