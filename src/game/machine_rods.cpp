// Rods of machines: a wheel turns, a rod hangs on its pin, and the other end of the rod turns another wheel or pushes a piston. The engine in
// the mechanical head and the rollers of an elevator in the city of ribs are made of them.
// After ApplyWheelToRodToWheelConnection and ApplyWheelToRodToPistonConnection in MachineConnection.cpp of Vexx Decompiled.
#include "level_links.hpp"

#include "collision/solid_world.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {

constexpr float kDegrees = 180 / 3.14159265f;
constexpr Vector kFullSize = {1, 1, 1};

Vector IntoTurn(const Matrix& turn, const Vector& v) {
  Vector out{};
  for (std::size_t i = 0; i < 3; ++i)
    out[i] = turn[0][i] * v[0] + turn[1][i] * v[1] + turn[2][i] * v[2];
  return out;
}

Vector Flat(const Vector& v) { return {v[0], 0, v[2]}; }

} // namespace

std::optional<Vector> PlacePin(const Vector& start, const Vector& pin, float rodLength, bool isParallel, const Vector& wheels) {
  const float radius = Length(Flat(pin)), distance = Length(Flat(start));
  if (rodLength == 0 || distance == 0 || radius == 0)
    return std::nullopt;
  if (isParallel) // both wheels turn alike, as those of a locomotive
    return Flat(start) + Direction(Flat(wheels), {}) * rodLength;
  // Where the circle of the pin meets the circle that the end of the rod can reach: the nearer one of two points
  const Vector along = Flat(start) * (-1 / distance), across = {-along[2], 0, along[0]};
  const float cosine = std::clamp((radius * radius + distance * distance - rodLength * rodLength) / (2 * radius * distance), -1.0f, 1.0f);
  const float sine = std::sqrt(1 - cosine * cosine);
  const Vector first = along * (-radius * cosine) + across * (radius * sine), second = along * (-radius * cosine) - across * (radius * sine);
  return Length(first - Flat(pin)) <= Length(second - Flat(pin)) ? first : second;
}

// CMachineConnection::ConnectMachineParts, for the types 3 (a wheel and its rod), 4 (a rod and a wheel) and 5 (a rod and a piston).
// A point is a hot point, or where the hot point of the other one is now.
void LevelLinks::AddRod(std::size_t source, std::size_t target, int sourcePoint, int targetPoint, int type) {
  constexpr int kWheelToRod = 3, kRodToPiston = 5;
  if (std::any_of(m_rods.begin(), m_rods.end(), [&](const Rod& rod) { return rod.to == target; }))
    return; // something drives it already
  Rod rod{source, target, type == kWheelToRod, type == kRodToPiston};
  const auto own = [&](std::size_t object, int point) { return m_level.objects[object].type->hotPoints[static_cast<std::size_t>(point)].position; };
  const auto of = [&](std::size_t object, const Vector& world) {
    const auto inverse = Invert(m_objects[object].state.place);
    return inverse ? Transform(*inverse, world) : Vector{};
  };
  if (targetPoint >= 0)
    rod.targetPin = own(target, targetPoint);
  if (sourcePoint >= 0)
    rod.sourcePin = own(source, sourcePoint);
  else
    rod.sourcePin = of(source, Transform(m_objects[target].state.place, rod.targetPin));
  if (targetPoint < 0)
    rod.targetPin = of(target, Transform(m_objects[source].state.place, rod.sourcePin));
  m_rods.push_back(rod);
}

// Every wheel comes after the one that drives it, whatever the order of the links was.
void LevelLinks::UpdateRods() {
  std::vector<std::size_t> waiting; // of those that push something
  for (std::size_t i = 0; i < m_rods.size(); ++i)
    if (!m_rods[i].isWheelToRod)
      waiting.push_back(i);
  const auto drivenBy = [&](std::size_t object) { return std::find_if(m_rods.begin(), m_rods.end(), [&](const Rod& rod) { return rod.to == object; }); };
  while (!waiting.empty()) {
    const auto isReady = [&](std::size_t i) {
      const auto wheel = drivenBy(m_rods[i].from);
      return wheel == m_rods.end() || std::none_of(waiting.begin(), waiting.end(), [&](std::size_t other) { return m_rods[other].to == wheel->from; });
    };
    const auto next = std::find_if(waiting.begin(), waiting.end(), isReady);
    if (next == waiting.end())
      return; // they drive each other in a ring
    Rod& rod = m_rods[*next];
    waiting.erase(next);
    if (const auto wheel = drivenBy(rod.from); wheel != m_rods.end() && wheel->isWheelToRod)
      PushRod(*wheel, rod);
  }
}

void LevelLinks::PushRod(const Rod& wheel, Rod& rod) {
  const std::size_t bar = rod.from, driven = rod.to;
  if (m_objects[wheel.from].state.isRemoved || m_objects[bar].state.isRemoved || m_objects[driven].state.isRemoved)
    return;
  State &barState = m_objects[bar].state, &state = m_objects[driven].state;
  const Vector start = Transform(m_objects[wheel.from].state.place, wheel.sourcePin);
  const Matrix turn = PlaceObject({}, state.degrees, kFullSize);
  const auto into = [&](const Vector& world) { return IntoTurn(turn, world - state.position); };
  const Vector pin = into(Transform(state.place, rod.targetPin)), from = into(start);
  if (rod.length == 0) {
    const Vector between = IntoTurn(turn, Transform(barState.place, wheel.targetPin) - Transform(barState.place, rod.sourcePin));
    rod.length = Length(rod.isPiston ? between : Flat(between));
  }
  if (rod.isPiston) { // it slides along its own Y axis
    const Vector across = Flat(from - pin);
    const float square = rod.length * rod.length - Dot(across, across);
    if (square < 0)
      return;
    const float height = std::sqrt(square), low = from[1] - height, high = from[1] + height;
    const float y = std::fabs(pin[1] - low) <= std::fabs(pin[1] - high) ? low : high;
    state.position = state.position + Rotate(turn, {0, y - pin[1], 0});
  } else { // it turns around its own Y axis
    const Vector wheels = IntoTurn(turn, state.position - m_objects[wheel.from].state.position);
    const float part = Length(Flat(wheels)) / std::max(rod.length, 0.1f);
    const auto to = PlacePin(from, pin, rod.length, rod.length <= 0.1f || (part > 0.99f && part < 1.01f), wheels);
    if (!to)
      return;
    const float angle = std::remainder(std::atan2((*to)[0], (*to)[2]) - std::atan2(pin[0], pin[2]), 2 * 3.14159265f);
    state.degrees = DegreesOf(Multiply(turn, PlaceObject({}, {0, angle * kDegrees, 0}, kFullSize)));
  }
  SetPlace(driven);
  // The rod turns around its own X axis until it points to the other pin, and then hangs on the first one.
  const Matrix barTurn = PlaceObject({}, barState.degrees, kFullSize);
  const Vector way = IntoTurn(barTurn, Transform(state.place, rod.targetPin) - start);
  const float angle = 3.14159265f - std::atan2(way[1], way[2]);
  barState.degrees = DegreesOf(Multiply(barTurn, PlaceObject({}, {angle * kDegrees, 0, 0}, kFullSize)));
  barState.position = start - Rotate(PlaceObject({}, barState.degrees, barState.scale), wheel.targetPin);
  SetPlace(bar);
}

} // namespace vexxed
