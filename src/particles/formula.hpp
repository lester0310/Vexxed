// The formulas in the files of the particles, such as "3*cos(1700*t+eir*2)". They are translated once, so that calculating
// them many times is fast.
//
// Variables: t the particle's own time, tsec seconds, tmax the lifetime, tr = t/tmax, ttd = tmax-t, ei the number of the
// particle, eir the same from 0 (the first) to 1 (the last), n how many there are, pi, e, and rand from 0 to 1.
// Operators, from weak to strong: | &   == != < > <= >=   + -   * / % \ (rest of a division)   ^   - ! and functions.
// Angles are in degrees, except for tan. Dividing by 0 gives 0.
// The rules follow particle_formula.cpp of Vexx Decompiled. The original has the functions ceil and floor swapped, and rad
// does nothing; that is kept, because the files were made with it.
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>
#include <vector>

namespace vexxed {

class Formula {
public:
  struct Variables {
    float t = 0, seconds = 0, lifetime = 0, number = 0, part = 0, count = 1;
  };

  // Returns nothing if the text is not a formula.
  static std::optional<Formula> Parse(std::string_view text);

  // `random` is called for each `rand` and returns a number from 0 to 1.
  template <class Random> float Calculate(const Variables& variables, Random&& random) const {
    if (m_steps.size() == 1 && m_steps[0].kind == Kind::Number)
      return m_steps[0].number;
    return Run(variables, [](void* data) { return (*static_cast<std::remove_reference_t<Random>*>(data))(); }, &random);
  }

private:
  friend class FormulaParser;
  static constexpr std::size_t kMostValues = 16; // that wait at the same time

  enum class Kind : std::uint8_t {
    Number, T, Seconds, Lifetime, LifetimePart, TimeLeft, Emitted, EmittedPart, Count, Random,
    Or, And, Equal, Unequal, Less, Greater, LessOrEqual, GreaterOrEqual, Add, Subtract, Multiply, Divide, WholeRest, Rest, Power,
    Negate, Not, Sqrt, Square, Rad, Sin, Cos, Tan, Asin, Acos, Atan, Log10, Log, Ceil, Floor, Round, Abs
  };
  struct Step {
    Kind kind;
    float number = 0;
  };

  float Run(const Variables& variables, float (*random)(void*), void* data) const;

  std::vector<Step> m_steps; // the values first, then what is done with them
};

} // namespace vexxed
