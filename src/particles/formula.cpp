#include "formula.hpp"

#include <array>
#include <cmath>
#include <string>
#include <utility>

namespace vexxed {

class FormulaParser {
public:
  explicit FormulaParser(std::string_view text) : m_text(text) {}

  std::optional<Formula> Parse() {
    if (!ParseLevel(0) || Peek() != 0)
      return std::nullopt;
    return std::move(m_formula);
  }

private:
  using Kind = Formula::Kind;
  static constexpr int kLevels = 5;       // of operators between two values
  static constexpr int kMostNested = 64;  // so that a damaged file cannot use up the memory

  char Peek() {
    while (m_at < m_text.size() && (m_text[m_at] == ' ' || m_text[m_at] == '\t' || m_text[m_at] == '\r' || m_text[m_at] == '\n'))
      ++m_at;
    return m_at < m_text.size() ? m_text[m_at] : '\0';
  }

  void Add(Kind kind, float number = 0) { m_formula.m_steps.push_back({kind, number}); }

  std::optional<Kind> TakeOperator(int level) {
    struct Operator {
      int level;
      std::string_view text;
      Kind kind;
    };
    static constexpr Operator kOperators[] = {
        {0, "|", Kind::Or}, {0, "&", Kind::And}, {1, "==", Kind::Equal}, {1, "!=", Kind::Unequal}, {1, "<=", Kind::LessOrEqual},
        {1, ">=", Kind::GreaterOrEqual}, {1, "<", Kind::Less}, {1, ">", Kind::Greater}, {2, "+", Kind::Add}, {2, "-", Kind::Subtract},
        {3, "*", Kind::Multiply}, {3, "/", Kind::Divide}, {3, "%", Kind::WholeRest}, {3, "\\", Kind::Rest}, {4, "^", Kind::Power}};
    Peek();
    for (const Operator& one : kOperators) {
      if (one.level == level && m_text.substr(m_at).starts_with(one.text)) {
        m_at += one.text.size();
        return one.kind;
      }
    }
    return std::nullopt;
  }

  bool ParseLevel(int level) {
    if (level == kLevels)
      return ParseValue();
    if (!ParseLevel(level + 1))
      return false;
    while (const auto kind = TakeOperator(level)) {
      if (++m_waiting >= static_cast<int>(Formula::kMostValues) || !ParseLevel(level + 1))
        return false;
      --m_waiting;
      Add(*kind);
    }
    return true;
  }

  bool ParseValue() {
    if (++m_nested > kMostNested)
      return false;
    const bool good = ParseOne();
    --m_nested;
    return good;
  }

  bool ParseOne() {
    const char next = Peek();
    if (next == '(') {
      ++m_at;
      if (!ParseLevel(0) || Peek() != ')')
        return false;
      ++m_at;
      return true;
    }
    if (next == '-' || next == '!') {
      ++m_at;
      if (!ParseValue())
        return false;
      Add(next == '-' ? Kind::Negate : Kind::Not);
      return true;
    }
    if ((next >= '0' && next <= '9') || (next == '.' && m_at + 1 < m_text.size() && m_text[m_at + 1] >= '0' && m_text[m_at + 1] <= '9')) {
      // Not every compiler has std::from_chars for these, and std::strtof depends on the language of the computer.
      double number = 0, place = 0;
      for (; m_at < m_text.size() && ((m_text[m_at] >= '0' && m_text[m_at] <= '9') || (m_text[m_at] == '.' && place == 0)); ++m_at) {
        if (m_text[m_at] == '.') {
          place = 1;
          continue;
        }
        number = number * 10 + (m_text[m_at] - '0');
        place *= 10;
      }
      Add(Kind::Number, static_cast<float>(place > 0 ? number / place : number));
      return true;
    }
    return ParseName();
  }

  bool ParseName() {
    std::string name;
    for (; m_at < m_text.size(); ++m_at) {
      const char c = m_text[m_at];
      if (c >= 'A' && c <= 'Z')
        name += static_cast<char>(c - 'A' + 'a');
      else if ((c >= 'a' && c <= 'z') || c == '_')
        name += c;
      else
        break;
    }
    static constexpr std::pair<std::string_view, Kind> kVariables[] = {
        {"t", Kind::T}, {"tsec", Kind::Seconds}, {"tmax", Kind::Lifetime}, {"tr", Kind::LifetimePart}, {"ttd", Kind::TimeLeft},
        {"ei", Kind::Emitted}, {"eir", Kind::EmittedPart}, {"n", Kind::Count}, {"rand", Kind::Random}};
    static constexpr std::pair<std::string_view, Kind> kFunctions[] = {
        {"sqrt", Kind::Sqrt}, {"sqr", Kind::Square}, {"rad", Kind::Rad}, {"sin", Kind::Sin}, {"cos", Kind::Cos}, {"tan", Kind::Tan},
        {"asin", Kind::Asin}, {"acos", Kind::Acos}, {"atan", Kind::Atan}, {"log", Kind::Log10}, {"ln", Kind::Log},
        {"ceil", Kind::Floor}, {"floor", Kind::Ceil}, {"round", Kind::Round}, {"abs", Kind::Abs}};
    if (name == "pi" || name == "e") {
      Add(Kind::Number, name == "e" ? 2.7182818f : 3.14159265f);
      return true;
    }
    for (const auto& [text, kind] : kVariables) {
      if (name == text) {
        Add(kind);
        return true;
      }
    }
    for (const auto& [text, kind] : kFunctions) {
      if (name == text) {
        if (!ParseValue())
          return false;
        Add(kind);
        return true;
      }
    }
    return false;
  }

  std::string_view m_text;
  std::size_t m_at = 0;
  int m_waiting = 0, m_nested = 0;
  Formula m_formula;
};

std::optional<Formula> Formula::Parse(std::string_view text) { return FormulaParser(text).Parse(); }

float Formula::Run(const Variables& v, float (*random)(void*), void* data) const {
  constexpr float kRadians = 3.14159265f / 180;
  std::array<float, kMostValues + 1> values;
  std::size_t count = 0;
  const auto isTrue = [](float value) { return std::abs(value) >= 1; }; // the original drops what is after the point
  for (const Step& step : m_steps) {
    if (step.kind <= Kind::Random) {
      float value = step.number;
      switch (step.kind) {
      case Kind::T: value = v.t; break;
      case Kind::Seconds: value = v.seconds; break;
      case Kind::Lifetime: value = v.lifetime; break;
      case Kind::LifetimePart: value = v.lifetime > 0 ? v.t / v.lifetime : 0; break;
      case Kind::TimeLeft: value = v.lifetime - v.t; break;
      case Kind::Emitted: value = v.number; break;
      case Kind::EmittedPart: value = v.part; break;
      case Kind::Count: value = v.count > 0 ? v.count : 1; break;
      case Kind::Random: value = random(data); break;
      default: break;
      }
      values[count++] = value;
      continue;
    }
    const float b = values[count - 1];
    if (step.kind <= Kind::Power) {
      const float a = values[--count - 1];
      float& out = values[count - 1];
      switch (step.kind) {
      case Kind::Or: out = isTrue(a) || isTrue(b); break;
      case Kind::And: out = isTrue(a) && isTrue(b); break;
      case Kind::Equal: out = a == b; break;
      case Kind::Unequal: out = a != b; break;
      case Kind::Less: out = a < b; break;
      case Kind::Greater: out = a > b; break;
      case Kind::LessOrEqual: out = a <= b; break;
      case Kind::GreaterOrEqual: out = a >= b; break;
      case Kind::Add: out = a + b; break;
      case Kind::Subtract: out = a - b; break;
      case Kind::Multiply: out = a * b; break;
      case Kind::Divide: out = b != 0 ? a / b : 0; break;
      case Kind::WholeRest: out = b >= 1 ? std::fmod(std::trunc(a), std::trunc(b)) : 0; break;
      case Kind::Rest: out = b >= 1 ? std::fmod(a, b) : 0; break;
      default: out = std::pow(a, b); break;
      }
      continue;
    }
    float& out = values[count - 1];
    switch (step.kind) {
    case Kind::Negate: out = -b; break;
    case Kind::Not: out = !isTrue(b); break;
    case Kind::Sqrt: out = b >= 0 ? std::sqrt(b) : 0; break;
    case Kind::Square: out = b * b; break;
    case Kind::Sin: out = std::sin(b * kRadians); break;
    case Kind::Cos: out = std::cos(b * kRadians); break;
    case Kind::Tan: out = std::tan(b); break;
    case Kind::Asin: out = std::abs(b) <= 1 ? std::asin(b) / kRadians : 0; break;
    case Kind::Acos: out = std::abs(b) <= 1 ? std::acos(b) / kRadians : 0; break;
    case Kind::Atan: out = std::atan(b) / kRadians; break;
    case Kind::Log10: out = b > 0 ? std::log10(b) : 0; break;
    case Kind::Log: out = b > 0 ? std::log(b) : 0; break;
    case Kind::Ceil: out = std::ceil(b); break;
    case Kind::Floor: out = std::floor(b); break;
    case Kind::Round: out = std::trunc(b < 0 ? b - 0.5f : b + 0.5f); break;
    case Kind::Abs: out = std::abs(b); break;
    default: break; // rad
    }
  }
  return std::isfinite(values[0]) ? values[0] : 0;
}

} // namespace vexxed
