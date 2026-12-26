// Decodes one picture of a movie: a JPEG picture with its own tables, but without the zero byte that JPEG files normally
// put after each byte 0xFF of the coded pixels.
//
// Most movies start anew after each row of 16 pixels: at a whole byte, and with nothing taken over from the row before. The
// marks 0xFFD0 to 0xFFD7 that JPEG files have there are missing, too.
//
// Written from the JPEG standard (ITU-T T.81): 8 bits, sequential, Huffman coding. The movies have brightness (Y) for each
// pixel and color (Cb, Cr) for each 2 by 2 pixels. Everything else is refused.
#pragma once

#include "files/texture.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vexxed {

class MoviePictureDecoder {
public:
  // `width` and `height` must be the size that the movie names. Both are multiples of 16.
  // Writes the pixels into `out`, ready for GX, and uses its memory again. Returns false, and a message in `error`, if the
  // data is not valid; `out` can then have a part of the picture.
  bool Decode(const std::uint8_t* data, std::size_t size, std::uint16_t width, std::uint16_t height, Texture& out, std::string& error);

private:
  using Block = std::array<float, 64>;
  struct Code {
    static constexpr int kQuickBits = 9;
    struct Quick {
      std::uint8_t length, value; // length 0: the code is longer
    };
    bool isKnown = false;
    std::array<Quick, 1 << kQuickBits> quick{};
    std::array<std::int32_t, 18> ends{};    // for each length, one more than its last code, moved to 16 bits
    std::array<std::int32_t, 17> offsets{}; // from a code to its place in `values`
    std::vector<std::uint8_t> values;
  };
  class Bits;

  static bool ReadCode(const std::uint8_t* data, std::size_t size, std::size_t& used, Code& code);
  static int ReadValue(Bits& bits, const Code& code); // -1: no such code
  static bool ReadBlock(Bits& bits, const Code& first, const Code& others, const Block& steps, int& before, Block& block, int& last);
  static void Transform(Block& block, int last);

  std::array<Block, 4> m_steps; // of the numbers, in the order of the pixels
  std::array<bool, 4> m_hasSteps{};
  std::array<Code, 2> m_first, m_others;
};

} // namespace vexxed
