#include "camera_path.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace vexxed {

std::optional<CameraPath> CameraPath::Parse(std::string_view text, std::string& error) {
  CameraPath path;
  std::istringstream lines{std::string(text)};
  std::string line, rest;
  for (int number = 1; std::getline(lines, line); ++number) {
    line.erase(std::min(line.find('#'), line.size()));
    if (line.find_first_not_of(" \t\r") == std::string::npos)
      continue;
    std::istringstream words(line);
    Point point{};
    words >> point.seconds;
    for (float& value : point.place)
      words >> value;
    if (words.fail() || words >> rest || (!path.m_points.empty() && !(point.seconds > path.m_points.back().seconds))) {
      error = "line " + std::to_string(number) + " of the camera's path is not valid: " + line;
      return std::nullopt;
    }
    path.m_points.push_back(point);
  }
  if (path.m_points.empty()) {
    error = "the camera's path has no points";
    return std::nullopt;
  }
  return path;
}

FlyingCamera CameraPath::At(float seconds) const {
  const auto after = std::upper_bound(m_points.begin(), m_points.end(), seconds,
                                      [](float moment, const Point& point) { return moment < point.seconds; });
  std::array<float, 6> place;
  if (after == m_points.begin()) {
    place = m_points.front().place;
  } else if (after == m_points.end()) {
    place = m_points.back().place;
  } else {
    // A cubic curve. At each point, its speed is that between the two points around it.
    const std::size_t to = static_cast<std::size_t>(after - m_points.begin()), from = to - 1;
    const auto speed = [this](std::size_t at, std::size_t i) {
      const Point& a = m_points[at == 0 ? 0 : at - 1];
      const Point& b = m_points[std::min(at + 1, m_points.size() - 1)];
      return (b.place[i] - a.place[i]) / (b.seconds - a.seconds);
    };
    const float length = m_points[to].seconds - m_points[from].seconds;
    const float t = (seconds - m_points[from].seconds) / length, t2 = t * t, t3 = t2 * t;
    for (std::size_t i = 0; i < place.size(); ++i) {
      place[i] = (2 * t3 - 3 * t2 + 1) * m_points[from].place[i] + (t3 - 2 * t2 + t) * length * speed(from, i) +
                 (3 * t2 - 2 * t3) * m_points[to].place[i] + (t3 - t2) * length * speed(to, i);
    }
  }
  constexpr float kDegrees = 180 / 3.14159265f;
  const float x = place[3] - place[0], y = place[4] - place[1], z = place[5] - place[2];
  FlyingCamera camera;
  camera.eye = {place[0], place[1], place[2]};
  camera.degrees = std::atan2(x, z) * kDegrees;
  camera.tilt = std::clamp(std::atan2(y, std::hypot(x, z)) * kDegrees, -89.0f, 89.0f);
  return camera;
}

} // namespace vexxed
