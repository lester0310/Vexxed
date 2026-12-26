// Measures what each part of a frame costs. Only the calculation, so that it can be tested without a window.
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <deque>
#include <string>

namespace vexxed {

class FrameTimes {
public:
  enum class Part {
    Movement,  // Vexx and the camera, with everything they bump into
    Animation, // bones and vertices of the characters
    Effects,   // particles and trails: moving and drawing them
    Drawing,   // the port's other drawing commands
    Graphics,  // Aurora turns them into commands for the graphics card
    Waiting,   // for the screen or the graphics card
    Count
  };
  static constexpr std::size_t kParts = static_cast<std::size_t>(Part::Count);
  static const char* Name(Part part);

  using Seconds = std::chrono::duration<double>;

  // Adds the time from here to the end of the block to a part. Do not put one inside of another.
  class Timer {
  public:
    Timer(FrameTimes& times, Part part) : m_times(times), m_part(part) {}
    ~Timer() { m_times.Add(m_part, std::chrono::steady_clock::now() - m_start); }
    Timer(const Timer&) = delete;
    Timer& operator=(const Timer&) = delete;

  private:
    FrameTimes& m_times;
    Part m_part;
    std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();
  };

  void Add(Part part, Seconds time) { m_now[static_cast<std::size_t>(part)] += time.count(); }
  // The frame is over. `whole` is all the time since the last one.
  void EndFrame(Seconds whole);
  void Clear();

  struct Summary {
    struct Line {
      double average = 0, slow = 0; // milliseconds; only one of 100 frames is slower than `slow`
    };
    std::size_t frames = 0;
    std::array<Line, kParts> parts;
    Line work;  // everything but waiting
    Line whole;
  };
  // Of the last frames, at most this many
  Summary Summarize(std::size_t frames) const;

  static std::string Table(const Summary& summary);

  static constexpr std::size_t kKept = 600; // ten seconds at 60 frames a second

private:
  struct Frame {
    std::array<double, kParts> parts{};
    double whole = 0;
  };
  std::array<double, kParts> m_now{};
  std::deque<Frame> m_frames;
};

} // namespace vexxed
