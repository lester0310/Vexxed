#include "bit_curve.hpp"

namespace vexxed {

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

} // namespace vexxed
