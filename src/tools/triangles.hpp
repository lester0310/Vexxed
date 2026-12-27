#pragma once

#include "files/part_file.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace vexxed {

// The corners of the triangles in the commands for the graphics chip: numbers of a position, a normal and a texture coordinate; for
// fixed models a position, a normal, a colour and two texture coordinates. The readers of the models have checked them.
template <typename Corner>
std::vector<std::array<Corner, 3>> ReadTriangles(const std::vector<std::uint8_t>& commands) {
  std::vector<std::array<Corner, 3>> out;
  for (std::size_t at = 0; at < commands.size();) {
    const int command = commands[at] & 0xF8;
    if (commands[at] == 0) {
      ++at;
      continue;
    }
    std::vector<Corner> corners(Big16(&commands[at + 1]));
    at += 3;
    for (Corner& corner : corners)
      for (std::uint16_t& number : corner) {
        number = Big16(&commands[at]);
        at += 2;
      }
    const bool isStrip = command == 0x98;
    for (std::size_t i = 0; i + 2 < corners.size(); i += isStrip ? 1 : 3) {
      const std::size_t odd = isStrip ? i % 2 : 0;
      const std::array<Corner, 3> triangle = {corners[i], corners[i + 1 + odd], corners[i + 2 - odd]};
      if (triangle[0][0] != triangle[1][0] && triangle[1][0] != triangle[2][0] && triangle[0][0] != triangle[2][0])
        out.push_back(triangle);
    }
  }
  return out;
}

} // namespace vexxed
