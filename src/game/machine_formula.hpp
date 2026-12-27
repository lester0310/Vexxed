// The formula with which one object of a level drives another: wheels, pendulums, things that float up and down.
//
//   value = A * (channel ChA of the source) + B * (channel ChB of the source)
//
// A channel is a number that belongs to an object, such as its height or its angle. The value goes into the channel TaCh of
// the target. Up to three curves (E1 to E3) shape it; AE, BE and FE say which of them are for A, for B and for the sum.
// The rules follow CMachinePartFormula in machine_connection.cpp of Vexx Decompiled.
#pragma once

#include "files/links.hpp"

#include <array>
#include <cstdint>
#include <functional>

namespace vexxed {

// CMachinePartFormula::OutputChannelType in machine_parts.hpp; the numbers of TaCh + 1. Each X is followed by Y and Z.
namespace output_channel {
enum : int { kX = 1, kLocalX = 4, kAngleX = 7, kSpinX = 10, kScaleX = 13, kScale = 16, kAnimationSpeed = 17, kOpacity = 18, kSpeedX = 19, kLocalSpeedX = 22, kFractionOfDay = 29, kVolume = 44, kPitch = 46, kSpeed = 48, kHealth = 52, kMoveX = 54 };
}

class MachineFormula {
public:
  struct Input {
    float value = 0;
    bool isChange = false; // how much the channel has changed since the last frame, and not how much it is
  };

  // From the event "CoCh"
  explicit MachineFormula(const LinkParameters& parameters);

  int FirstChannel() const { return m_a.channel; }
  int SecondChannel() const { return m_b.channel; }
  int TargetChannel() const { return m_target; }
  bool Sets() const { return m_sets; } // the channel gets the value, which is else added in every frame
  float Limit(float value) const;      // keeps it within Min and Max
  bool HasLimits() const { return m_low < m_high; }
  float Low() const { return m_low; }
  float High() const { return m_high; }

  void Advance(float seconds); // once a frame, before Value
  float Value(Input a, Input b, float seconds, const std::function<float()>& random) const;
  float Phase() const { return m_phase; }
  bool IsOver() const { return m_timeLeft < 0; } // for formulas that work only for some time

private:
  struct Term {
    int channel = 0;
    float scale = 0;
    std::uint32_t curves = 0; // bits
  };
  struct Curve {
    enum Type { kNone, kPerSecond, kRampUp, kSawtooth, kEaseUp, kSineOfValue, kSineOfTime, kCosineOfValue, kCosineOfTime, kGrow, kAbsolute, kRandom };
    int type = kNone;
    float size = 0, period = 0;
    float time = 0; // in this period
    bool isRepeating = false;
    float growth = 1;
  };
  float Shape(std::uint32_t curves, float value, float seconds, const std::function<float()>& random) const;

  Term m_a, m_b;
  std::uint32_t m_curvesOfSum;
  float m_sine, m_low, m_high, m_timeLeft, m_period;
  float m_phase = 0;
  bool m_isPerSecond, m_sets;
  int m_target;
  std::array<Curve, 3> m_curves;
};

} // namespace vexxed
