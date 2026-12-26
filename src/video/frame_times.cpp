#include "frame_times.hpp"

#include <algorithm>
#include <cstdio>
#include <numeric>
#include <vector>

namespace vexxed {

const char* FrameTimes::Name(Part part) {
  constexpr const char* kNames[kParts] = {"Movement", "Animation", "Effects", "Drawing", "Aurora", "Waiting"};
  return kNames[static_cast<std::size_t>(part)];
}

void FrameTimes::EndFrame(Seconds whole) {
  m_frames.push_back({m_now, whole.count()});
  if (m_frames.size() > kKept)
    m_frames.pop_front();
  m_now = {};
}

void FrameTimes::Clear() {
  m_frames.clear();
  m_now = {};
}

FrameTimes::Summary FrameTimes::Summarize(std::size_t frames) const {
  Summary summary;
  summary.frames = std::min(frames, m_frames.size());
  if (summary.frames == 0)
    return summary;
  const auto line = [&](auto&& value) {
    std::vector<double> values;
    for (std::size_t i = m_frames.size() - summary.frames; i < m_frames.size(); ++i)
      values.push_back(value(m_frames[i]) * 1000);
    std::sort(values.begin(), values.end());
    return Summary::Line{std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size()),
                         values[(values.size() - 1) * 99 / 100]};
  };
  for (std::size_t i = 0; i < kParts; ++i)
    summary.parts[i] = line([i](const Frame& f) { return f.parts[i]; });
  summary.work = line([](const Frame& f) { return f.whole - f.parts[static_cast<std::size_t>(Part::Waiting)]; });
  summary.whole = line([](const Frame& f) { return f.whole; });
  return summary;
}

std::string FrameTimes::Table(const Summary& summary) {
  std::string table = "              average      slow\n";
  const auto add = [&](const char* name, const Summary::Line& line) {
    char text[80];
    std::snprintf(text, sizeof(text), "%-10s %7.2f ms %6.2f ms\n", name, line.average, line.slow);
    table += text;
  };
  for (std::size_t i = 0; i < kParts; ++i)
    if (static_cast<Part>(i) != Part::Waiting)
      add(Name(static_cast<Part>(i)), summary.parts[i]);
  add("All work", summary.work);
  add(Name(Part::Waiting), summary.parts[static_cast<std::size_t>(Part::Waiting)]);
  add("Frame", summary.whole);
  return table;
}

} // namespace vexxed
