#include "sky.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

using Vector = std::array<float, 3>;

constexpr float kPi = 3.14159265f;
constexpr float kDegrees = 180 / kPi;

void SetPosition(Matrix& matrix, const Vector& position) {
  for (std::size_t i = 0; i < 3; ++i)
    matrix[i][3] = position[i];
}

// The sun and the moon are flat pictures that always face the camera, far away.
Matrix PlaceSun(const Level::Backdrop::Orbit& orbit, const Vector& camera, float dayFraction, float seconds) {
  constexpr float kDistance = 500, kShortest = 0.05f;
  // CSun::Setup: `SunT` is an angle in degrees, whether the sun goes with the day or in its own time.
  const float angle = 2 * kPi * (orbit.period <= 0 ? dayFraction : seconds / orbit.period) + orbit.phase / kDegrees;
  const Vector way = Transform(PlaceObject({}, orbit.tilt, {1, 1, 1}),
                               {std::cos(angle) * orbit.radiusX, 0, std::sin(angle) * orbit.radiusZ});
  const float factor = kDistance / std::max(std::hypot(way[0], way[1], way[2]), kShortest);
  const float pitch = -std::atan2(way[1], std::hypot(way[0], way[2])) - kPi / 2;
  const float yaw = std::atan2(way[0], way[2]);
  const float size = 2 * factor; // so a sun with a larger way looks smaller
  return PlaceObject({camera[0] + way[0] * factor, camera[1] + way[1] * factor, camera[2] + way[2] * factor},
                     {pitch * kDegrees, yaw * kDegrees, 0}, {size, size, size});
}

} // namespace

void DayClock::Advance(float seconds) {
  constexpr double kSpeed = 16, kDay = 24 * 60 * 60;
  SetFraction(m_fraction + seconds * kSpeed / kDay);
}

void DayClock::SetFraction(double fraction) {
  if (!std::isfinite(fraction))
    return;
  m_fraction = fraction - std::floor(fraction);
  if (Fraction() >= 1) // rounded up
    m_fraction = 0;
}

void SetStartTime(const LinkedLevel& level, const std::function<bool(const Link&)>& holds, DayClock& clock) {
  constexpr int kTimeOfDayChannel = 28;
  for (const LinkedLevel::Object& object : level.objects) {
    for (const LinkSet* links : {&object.links, &object.type->links.links}) {
      const auto [begin, end] = links->Range(CauseKind::Setup);
      for (std::size_t i = begin; i < end; ++i) {
        const Link& link = links->All()[i];
        for (const LinkEvent& event : link.events) {
          const LinkParameters& values = event.parameters;
          const bool isChannel = event.kind == EventKind::ChangeChannel && values.Integer("tach") == kTimeOfDayChannel &&
                                 values.Integer("app") == 0;
          if ((!isChannel && event.kind != EventKind::TimeOfDay) || !holds(link))
            continue;
          if (isChannel) {
            clock.SetFraction(values.Number("v"));
            continue;
          }
          const double hours = values.Integer("h"), minutes = values.Integer("m");
          if (values.Integer("a") == 0) { // adds
            clock.SetFraction(clock.Fraction() + (hours + minutes / 60) / 24);
          } else { // sets those that are not 0
            const double now = clock.Fraction() * 24.0, hour = std::floor(now);
            clock.SetFraction(((hours > 0 ? hours : hour) + (minutes > 0 ? minutes / 60 : now - hour)) / 24);
          }
        }
      }
    }
  }
}

float StarStrength(float dayFraction) {
  constexpr std::array<float, 24> kHours = {1, 1, 1, 1, 1, 0.5f, 0.2f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.2f, 0.5f, 1, 1};
  const float hour = std::clamp(dayFraction, 0.0f, 1.0f) * 23.999f;
  const auto index = static_cast<std::size_t>(hour);
  const float before = kHours[index], after = kHours[(index + 1) % kHours.size()];
  return before + (after - before) * (hour - static_cast<float>(index));
}

float SkyColorOffset(float dayFraction) { return dayFraction + 0.5f; }

Matrix PlaceBackdrop(const Level::Backdrop& backdrop, const Vector& camera, float dayFraction, float seconds) {
  using Kind = Level::Backdrop::Kind;
  if (backdrop.kind == Kind::Sun)
    return PlaceSun(backdrop.orbit, camera, dayFraction, seconds);
  Matrix place = backdrop.place;
  Vector turn{};
  for (std::size_t i = 0; i < 3; ++i) {
    if (backdrop.turnSeconds[i] != 0)
      turn[i] = std::fmod(seconds / backdrop.turnSeconds[i], 1.0f) * 360;
  }
  if (turn != Vector{})
    place = Multiply(place, PlaceObject({}, turn, {1, 1, 1}));
  const Vector offset = backdrop.kind == Kind::WithOffset ? Vector{backdrop.place[0][3], backdrop.place[1][3], backdrop.place[2][3]} : Vector{};
  SetPosition(place, {camera[0] + offset[0], camera[1] + offset[1], camera[2] + offset[2]});
  return place;
}

} // namespace vexxed
