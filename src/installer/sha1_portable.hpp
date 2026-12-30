// SHA-1 (RFC 3174) without a library of the system. Android has none that native code may use.
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace vexxed::installer {

class PortableSha1 {
public:
  void Add(const std::uint8_t* data, std::size_t size) {
    m_size += size;
    if (m_used != 0) {
      const std::size_t n = std::min(size, m_block.size() - m_used);
      std::memcpy(m_block.data() + m_used, data, n);
      m_used += n;
      data += n;
      size -= n;
      if (m_used < m_block.size())
        return;
      Mix(m_block.data());
      m_used = 0;
    }
    for (; size >= m_block.size(); data += m_block.size(), size -= m_block.size())
      Mix(data);
    if (size != 0)
      std::memcpy(m_block.data(), data, size);
    m_used = size;
  }

  std::array<std::uint8_t, 20> Finish() {
    const std::uint64_t bits = m_size * 8;
    m_block[m_used++] = 0x80;
    if (m_used > 56) {
      std::fill(m_block.begin() + static_cast<std::ptrdiff_t>(m_used), m_block.end(), std::uint8_t{0});
      Mix(m_block.data());
      m_used = 0;
    }
    std::fill(m_block.begin() + static_cast<std::ptrdiff_t>(m_used), m_block.end(), std::uint8_t{0});
    for (std::size_t i = 0; i < 8; ++i)
      m_block[56 + i] = static_cast<std::uint8_t>(bits >> (56 - 8 * i));
    Mix(m_block.data());
    std::array<std::uint8_t, 20> digest;
    for (std::size_t i = 0; i < digest.size(); ++i)
      digest[i] = static_cast<std::uint8_t>(m_state[i / 4] >> (24 - 8 * (i % 4)));
    return digest;
  }

private:
  void Mix(const std::uint8_t* p) {
    std::array<std::uint32_t, 80> w;
    for (std::size_t i = 0; i < 16; ++i, p += 4)
      w[i] = std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | p[3];
    for (std::size_t i = 16; i < w.size(); ++i)
      w[i] = std::rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    auto [a, b, c, d, e] = m_state;
    const auto rounds = [&](std::size_t from, std::uint32_t constant, auto choose) {
      for (std::size_t i = from; i < from + 20; ++i) {
        const std::uint32_t next = std::rotl(a, 5) + choose(b, c, d) + e + constant + w[i];
        e = d;
        d = c;
        c = std::rotl(b, 30);
        b = a;
        a = next;
      }
    };
    const auto parity = [](std::uint32_t x, std::uint32_t y, std::uint32_t z) { return x ^ y ^ z; };
    rounds(0, 0x5A827999, [](std::uint32_t x, std::uint32_t y, std::uint32_t z) { return (x & y) | (~x & z); });
    rounds(20, 0x6ED9EBA1, parity);
    rounds(40, 0x8F1BBCDC, [](std::uint32_t x, std::uint32_t y, std::uint32_t z) { return (x & y) | (x & z) | (y & z); });
    rounds(60, 0xCA62C1D6, parity);
    m_state[0] += a;
    m_state[1] += b;
    m_state[2] += c;
    m_state[3] += d;
    m_state[4] += e;
  }

  std::array<std::uint32_t, 5> m_state{0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  std::array<std::uint8_t, 64> m_block{};
  std::size_t m_used = 0; // bytes of the block that wait
  std::uint64_t m_size = 0;
};

} // namespace vexxed::installer
