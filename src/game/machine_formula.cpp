#include "machine_formula.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace vexxed {
namespace {

constexpr float kTurn = 6.2831853f, kRadians = kTurn / 360;
constexpr float kFramesPerSecond = 60; // of the original, which adds some values once a frame

float ReadFloat(const LinkParameters& parameters, const std::string& name) {
  const double value = parameters.Number(name);
  return std::isfinite(value) && std::fabs(value) < 1e9 ? static_cast<float>(value) : 0;
}

} // namespace

MachineFormula::MachineFormula(const LinkParameters& parameters)
    : m_a{parameters.Integer("cha"), ReadFloat(parameters, "a"), parameters.Bits("ae")},
      m_b{parameters.Integer("chb"), ReadFloat(parameters, "b"), parameters.Bits("be")},
      m_curvesOfSum(parameters.Bits("fe")), m_sine(ReadFloat(parameters, "s")), m_low(ReadFloat(parameters, "min")),
      m_high(ReadFloat(parameters, "max")), m_timeLeft(std::max(ReadFloat(parameters, "t"), 0.0f)), m_period(ReadFloat(parameters, "p")),
      m_isPerSecond(parameters.Integer("scti") != 0), m_sets(parameters.Integer("app") == 1), m_target(parameters.Integer("tach") + 1) {
  for (std::size_t i = 0; i < m_curves.size(); ++i) {
    const std::string name = "e" + std::to_string(i + 1);
    m_curves[i].type = parameters.Integer(name);
    m_curves[i].size = ReadFloat(parameters, name + "m");
    m_curves[i].period = ReadFloat(parameters, name + "p");
  }
}

float MachineFormula::Limit(float value) const { return HasLimits() ? std::clamp(value, m_low, m_high) : value; }

void MachineFormula::Advance(float seconds) {
  if (m_timeLeft > 0) {
    if (m_timeLeft <= seconds)
      seconds = m_timeLeft;
    m_timeLeft -= seconds;
    if (m_timeLeft <= 0)
      m_timeLeft = -1;
  }
  if (m_period > 0)
    m_phase = std::fmod(m_phase + seconds / m_period, 1.0f);
  for (Curve& curve : m_curves) {
    curve.time += seconds;
    if (curve.period > 0 && curve.time > curve.period) {
      curve.time = std::fmod(curve.time, curve.period);
      curve.isRepeating = true;
      curve.growth = 1;
    }
    if (curve.type == Curve::kGrow && curve.size > 0)
      curve.growth *= std::pow(curve.size, seconds * kFramesPerSecond);
  }
}

// CEnvelope::Value for each of the curves
float MachineFormula::Shape(std::uint32_t curves, float value, float seconds, const std::function<float()>& random) const {
  for (std::size_t i = 0; i < m_curves.size(); ++i) {
    const Curve& curve = m_curves[i];
    if ((curves >> i & 1) == 0)
      continue;
    const float part = curve.period > 0 ? curve.time / curve.period : 0;
    switch (curve.type) {
      case Curve::kPerSecond:
        value *= curve.size * seconds;
        break;
      case Curve::kRampUp:
        value *= curve.size * (curve.isRepeating ? 1 : part);
        break;
      case Curve::kSawtooth:
        value *= curve.size * part;
        break;
      case Curve::kEaseUp:
        value *= curve.size * (curve.isRepeating ? 1 : part * (2 - part));
        break;
      case Curve::kSineOfValue:
        value = curve.size * std::sin(value * kRadians);
        break;
      case Curve::kSineOfTime:
        value *= curve.size * std::sin(part * kTurn);
        break;
      case Curve::kCosineOfValue:
        value = curve.size * std::cos(value * kRadians);
        break;
      case Curve::kCosineOfTime:
        value *= curve.size * std::cos(part * kTurn);
        break;
      case Curve::kGrow:
        value *= curve.growth;
        break;
      case Curve::kAbsolute:
        value = curve.size * std::fabs(value);
        break;
      case Curve::kRandom:
        value *= curve.size * random();
        break;
      default:
        break;
    }
  }
  return value;
}

float MachineFormula::Value(Input a, Input b, float seconds, const std::function<float()>& random) const {
  // What is added once a frame must not depend on how many frames there are now.
  const auto isPerSecond = [&](std::uint32_t curves) {
    for (std::size_t i = 0; i < m_curves.size(); ++i)
      if (((curves | m_curvesOfSum) >> i & 1) != 0 && m_curves[i].type == Curve::kPerSecond)
        return true;
    return m_isPerSecond;
  };
  const auto perFrame = [&](const Input& input, const Term& term) {
    return m_sets || input.isChange || isPerSecond(term.curves) ? 1 : seconds * kFramesPerSecond;
  };
  float sum = 0;
  if (m_a.scale != 0) {
    float value = m_a.scale * a.value;
    if (m_sine != 0)
      value = m_sine * std::sin(value * kRadians);
    sum += Shape(m_a.curves, value, seconds, random) * perFrame(a, m_a);
  }
  if (m_b.scale != 0)
    sum += Shape(m_b.curves, m_b.scale * b.value, seconds, random) * perFrame(b, m_b);
  if (m_isPerSecond)
    sum *= seconds;
  return Shape(m_curvesOfSum, sum, seconds, random);
}

} // namespace vexxed
