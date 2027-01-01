// What a link wants of Vexx and the port does not do: the game warns about it once. See docs/notes/links.md.
#include "level_links.hpp"

#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

// The channels of his object that a link may change.
bool LevelLinks::ChannelReachesVexx(int channel) {
  using namespace output_channel;
  return (channel >= kX && channel < kLocalX + 3) || (channel >= kMoveX && channel < kMoveX + 3) || (channel >= kAngleX && channel < kAngleX + 3) || channel == kScale || channel == kOpacity ||
         channel == kFractionOfDay || channel == kHealth || channel == kSpeed || (channel >= kSpeedX && channel < kLocalSpeedX + 3);
}

std::string LevelLinks::MissingForVexx(const LinkEvent& event) {
  const LinkParameters& parameters = event.parameters;
  char text[96] = "";
  switch (event.kind) {
    case EventKind::Set:
      if (const std::uint32_t rest = (parameters.Bits("on") | parameters.Bits("off")) & ~VexxBits::kAll; rest != 0)
        std::snprintf(text, sizeof text, "Set: the settings 0x%X", rest);
      break;
    case EventKind::ChangeChannel:
      if (const int channel = parameters.Integer("tach") + 1; !ChannelReachesVexx(channel))
        std::snprintf(text, sizeof text, "ChCh: the channel %d", channel);
      break;
    case EventKind::Hide:
    case EventKind::Unhide:
    case EventKind::TurnInvisible:
    case EventKind::TurnVisible:
    case EventKind::TurnOffCollision:
    case EventKind::TurnOnCollision:
    case EventKind::Hold:
    case EventKind::Release:
      break;
    default: {
      const std::string_view name = NameOf(event.kind);
      std::snprintf(text, sizeof text, "%.*s: the whole event", static_cast<int>(name.size()), name.data());
    }
  }
  return text;
}

// CActor::RenderMatrix: his model stands as his object does. The player gives the place and where he looks; the rest is of links.
void LeanAndSize(const LevelLinks::State& vexx, std::vector<Matrix>& bones) {
  if (vexx.degrees[0] == 0 && vexx.degrees[2] == 0 && vexx.scale == Vector{1, 1, 1})
    return;
  const Matrix upright = PlaceObject(vexx.position, {0, vexx.degrees[1], 0}, {1, 1, 1});
  Matrix back{}; // the other way: it has no size, so the turn is only mirrored
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 3; ++column) {
      back[row][column] = upright[column][row];
      back[row][3] -= upright[column][row] * upright[column][3];
    }
  }
  const Matrix change = Multiply(PlaceObject(vexx.position, vexx.degrees, vexx.scale), back);
  for (Matrix& bone : bones)
    bone = Multiply(change, bone);
}

// CActor::Turn, for somebody in the way of an actor that nothing can move: after the shove, which the level can stop, it puts him where
// the rest of its turn leads, with MoveTo and so without any look at the level. The rest is Blend(none, turn, 1 - fraction), and that
// Blend goes on past its end: 2 - fraction of the turn of this frame. So doors that close on him can take him through a wall.
// Something that moves along does not do this (MoveWithoutStepping), and a turn that also moves the thing is not one of these.
// `mass`: of the thing; `before`: its place; `change`: how it moves in this frame; `fraction`: how much of that was free.
std::optional<Matrix> TurnAlong(float mass, const Matrix& before, const Matrix& change, float fraction) {
  using namespace vector_math;
  if (mass < LinkedLevel::kImmovable)
    return std::nullopt;
  const Vector middle = {before[0][3], before[1][3], before[2][3]}, moved = Transform(change, middle) - middle;
  const float cosine = std::clamp((change[0][0] + change[1][1] + change[2][2] - 1) / 2, -1.0f, 1.0f);
  const Vector around = {change[2][1] - change[1][2], change[0][2] - change[2][0], change[1][0] - change[0][1]};
  constexpr float kStill = 0.001f, kLeast = 0.00001f;
  if (Dot(moved, moved) > kStill * kStill || Length(around) < kLeast)
    return std::nullopt;
  const Vector axis = Direction(around, {});
  const float angle = std::acos(cosine) * (2 - fraction), c = std::cos(angle), s = std::sin(angle), t = 1 - c;
  Matrix turn = {{{t * axis[0] * axis[0] + c, t * axis[0] * axis[1] - s * axis[2], t * axis[0] * axis[2] + s * axis[1], 0},
                  {t * axis[0] * axis[1] + s * axis[2], t * axis[1] * axis[1] + c, t * axis[1] * axis[2] - s * axis[0], 0},
                  {t * axis[0] * axis[2] - s * axis[1], t * axis[1] * axis[2] + s * axis[0], t * axis[2] * axis[2] + c, 0}}};
  const Vector turned = Rotate(turn, middle);
  for (std::size_t i = 0; i < 3; ++i)
    turn[i][3] = middle[i] - turned[i];
  return turn;
}

} // namespace vexxed
