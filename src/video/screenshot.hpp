// Saves what the graphics card has drawn, as one picture or as a clip.
#pragma once

#include <cstdint>
#include <deque>
#include <fstream>
#include <string>
#include <vector>

namespace vexxed {

class Screenshot {
public:
  // Asks for a copy of the picture drawn so far in this frame. The copy arrives some frames later.
  bool Request();
  // Call once per frame after Request(). Returns true when the copy has arrived and was handled;
  // Saved() then tells whether it was written to `path`, a BMP file.
  bool Finish(const std::string& path);
  // The same, but gives the picture: 4 bytes for each point, from the top left.
  bool Take(std::vector<std::uint8_t>& rgba);
  std::uint32_t Width() const { return m_width; }
  std::uint32_t Height() const { return m_height; }
  bool Requested() const { return m_width != 0; }
  bool Saved() const { return m_saved; }

private:
  std::uint64_t m_stream = 0;
  std::uint32_t m_width = 0;
  std::uint32_t m_height = 0;
  bool m_saved = false;
};

// Writes every frame, and the sound, without any compression, for a program that makes a video of them. The pictures are
// PAM files one after another, which also ffmpeg can read: ffmpeg -f image2pipe -c:v pam -framerate 60 -i FILE ...
// The sound is a WAV file of its own. A clip is huge, so FILE is best a named pipe.
class Recorder {
public:
  static constexpr int kFramesPerSecond = 60;

  Recorder(const std::string& path, std::uint32_t soundRate);
  // Call it when a frame has been drawn, before aurora_end_frame.
  void AddFrame();
  void AddSound(const std::vector<float>& leftAndRight);
  // Writes what has arrived. Returns false once nothing is on its way any more.
  bool Update();

  bool Close(); // false: something could not be written

private:
  std::ofstream m_pictures, m_sound;
  std::deque<Screenshot> m_waiting;
  std::vector<std::uint8_t> m_rgba;
  std::uint32_t m_soundRate, m_soundBytes = 0;
  bool m_isValid = true;
};

} // namespace vexxed
