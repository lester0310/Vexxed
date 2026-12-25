// Saves what the graphics card has drawn, to compare it with the original game.
#pragma once

#include <cstdint>
#include <string>

namespace vexxed {

class Screenshot {
public:
  // Asks for a copy of the picture drawn so far in this frame. The copy arrives some frames later.
  bool Request();
  // Call once per frame after Request(). Returns true when the copy has arrived and was handled;
  // Saved() then tells whether it was written to `path`, a BMP file.
  bool Finish(const std::string& path);
  bool Requested() const { return m_width != 0; }
  bool Saved() const { return m_saved; }

private:
  std::uint64_t m_stream = 0;
  std::uint32_t m_width = 0;
  std::uint32_t m_height = 0;
  bool m_saved = false;
};

} // namespace vexxed
