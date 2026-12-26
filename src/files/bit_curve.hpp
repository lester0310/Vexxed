// The packed curves in the game's animations (.anm) and facial expressions (.msf).
// The rules follow skeleton_stream.cpp of Vexx Decompiled.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vexxed {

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
// Fills all of `out`. Returns false if the data is not valid.
bool ReadCurve(BitReader& bits, std::vector<std::int16_t>& out);

} // namespace vexxed
