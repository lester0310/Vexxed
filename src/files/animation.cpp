#include "animation.hpp"

#include "part_file.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

// Reads bits, the lowest of each byte first. After a read past the end, `good` is false.
class BitReader {
public:
  BitReader(const std::uint8_t* data, std::size_t size) : m_data(data), m_bits(size * 8) {}

  int Read(int count) {
    if (static_cast<std::size_t>(count) > m_bits - m_at) {
      good = false;
      m_at = m_bits;
      return 0;
    }
    int value = 0;
    for (int i = 0; i < count; ++i, ++m_at)
      value |= (m_data[m_at / 8] >> (m_at % 8) & 1) << i;
    return value;
  }
  std::size_t Left() const { return m_bits - m_at; }

  bool good = true;

private:
  const std::uint8_t* m_data;
  std::size_t m_bits;
  std::size_t m_at = 0;
};

// One number for each frame of a block. Stored are the start and the changes of the speed, with as few
// bits as possible: 4 bits say how many bits each change has, and a change of "minus zero" ends the run.
bool ReadCurve(BitReader& bits, std::vector<std::int16_t>& out) {
  // The game calculates with s16, so the numbers wrap around.
  auto value = static_cast<std::int16_t>(bits.Read(16));
  std::int16_t speed = 0;
  std::size_t frame = 0;
  const auto add = [&](int change) {
    speed = static_cast<std::int16_t>(speed + change);
    value = static_cast<std::int16_t>(value + speed);
    out[frame++] = value;
  };
  int width = bits.Read(4);
  if (width == 0) {
    while (frame < out.size() && bits.good)
      add(bits.Read(16));
    return bits.good;
  }
  while (true) {
    const int sign = 1 << (width - 1);
    while (true) {
      const int change = bits.Read(width);
      if (!bits.good)
        return false;
      if (change == sign)
        break;
      if (frame == out.size())
        return false;
      add(change & sign ? -(change & (sign - 1)) : change);
    }
    if (frame == out.size())
      return true;
    width = bits.Read(4);
    if (width == 0)
      return false;
  }
}

} // namespace

bool Animation::IsAnimation(const std::vector<std::uint8_t>& file) {
  std::string error;
  const auto parts = ParseParts(file, error);
  return parts && !parts->empty() && (*parts)[0].name == "ANIM";
}

std::optional<Animation> Animation::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  const auto parts = ParseParts(file, error);
  if (!parts)
    return std::nullopt;
  if (parts->empty() || (*parts)[0].name != "ANIM")
    return fail("this is not an animation");
  const Part* head = FindPart(*parts, 0, "HDR");
  const Part* tracks = FindPart(*parts, 0, "DOF");
  const Part* stream = FindPart(*parts, 0, "STRM");
  const Part* index = FindPart(*parts, 0, "BKBY");
  if (!head || head->size < 20 || !tracks || !stream || stream->size < 16 || !index || index->size < 4)
    return fail("the animation is incomplete");
  if (Big32(head->data + 16) != 1)
    return fail("the animation has an unknown format");

  Animation animation;
  animation.bones = Big32(head->data);
  animation.frames = Big32(head->data + 8);
  const std::uint32_t speed = Big32(head->data + 12);
  const std::size_t blockFrames = Big16(stream->data);
  const float turnStep = BigFloat(stream->data + 4);
  const float moveStep = BigFloat(stream->data + 8);
  const std::size_t size = Big32(stream->data + 12);
  constexpr std::size_t kMost = 0xFFFF; // far more than any animation has, and safe to multiply
  if (animation.bones == 0 || animation.bones > kMost || animation.frames == 0 || animation.frames > kMost || speed == 0 ||
      speed > 1000 || blockFrames == 0 || !(turnStep > 0 && turnStep < 1) || !(moveStep > 0 && moveStep < 1000))
    return fail("the animation has impossible values");
  animation.framesPerSecond = static_cast<int>(speed);
  const std::size_t blocks = (animation.frames + blockFrames - 1) / blockFrames;
  if (size > stream->size - 16 || Big32(index->data) != blocks + 1 || index->size < 4 + (blocks + 1) * 4 ||
      tracks->size < (animation.bones * 3 + 7) / 8)
    return fail("the animation is cut off");
  // Each bone has at least 3 bits per frame, so this also limits the memory.
  if (animation.bones * animation.frames > size * 8 / 3)
    return fail("the animation is cut off");

  std::vector<bool> moves;
  BitReader trackBits(tracks->data, tracks->size);
  for (std::size_t i = 0; i < animation.bones; ++i)
    moves.push_back((trackBits.Read(3) & 4) != 0);

  animation.keys.resize(animation.bones * animation.frames);
  for (std::size_t block = 0; block < blocks; ++block) {
    const std::size_t start = Big32(index->data + 4 + block * 4);
    const std::size_t end = Big32(index->data + 8 + block * 4);
    if (start > end || end > size)
      return fail("the animation has a damaged block");
    BitReader bits(stream->data + 16 + start, end - start);
    const std::size_t firstFrame = block * blockFrames;
    const std::size_t count = std::min(blockFrames, animation.frames - firstFrame);
    std::vector<int> flags(count);
    std::array<std::vector<std::int16_t>, 3> curves;
    curves.fill(std::vector<std::int16_t>(count));
    const auto readCurves = [&] {
      return std::all_of(curves.begin(), curves.end(), [&](auto& curve) { return ReadCurve(bits, curve); });
    };
    for (std::size_t bone = 0; bone < animation.bones; ++bone) {
      const auto key = [&](std::size_t frame) -> Key& { return animation.keys[(firstFrame + frame) * animation.bones + bone]; };
      for (int& flag : flags)
        flag = bits.Read(3);
      if (!readCurves())
        return fail("the animation has a damaged block");
      for (std::size_t frame = 0; frame < count; ++frame) {
        // A turn has length 1, so one of its four numbers can be left out: the flag says which, and its sign.
        const auto missing = static_cast<std::size_t>(flags[frame] & 3);
        auto& turn = key(frame).turn;
        float rest = 1;
        for (std::size_t i = 0, curve = 0; i < 4; ++i) {
          if (i == missing)
            continue;
          turn[i] = turnStep * curves[curve++][frame];
          rest -= turn[i] * turn[i];
        }
        turn[missing] = std::sqrt(std::max(rest, 0.0f)) * (flags[frame] & 4 ? -1.0f : 1.0f);
      }
      if (!moves[bone])
        continue;
      if (!readCurves())
        return fail("the animation has a damaged block");
      for (std::size_t frame = 0; frame < count; ++frame) {
        for (std::size_t i = 0; i < 3; ++i)
          key(frame).move[i] = moveStep * curves[i][frame];
      }
    }
    // What is left can only fill up the last byte. Anything else means that the block was not understood.
    if (bits.Left() >= 8)
      return fail("the animation has a damaged block");
  }
  return animation;
}

} // namespace vexxed
