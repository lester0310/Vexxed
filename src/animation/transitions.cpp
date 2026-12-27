#include "transitions.hpp"

#include "files/links.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

// `usual`: for what the part does not say
Transition ReadOne(const TextPart& part, const Transition& usual) {
  const TextPart *const curve = part.Find("blnd"), *const seconds = part.Find("time");
  Transition out = usual;
  if (curve)
    out.curve = static_cast<Transition::Curve>(std::clamp(curve->Number(), 0.0, 4.0));
  if (seconds)
    out.seconds = static_cast<float>(std::clamp(seconds->Number(), 0.0, 60.0));
  return out;
}

} // namespace

float Transition::Amount(float passed) const {
  if (IsOver(passed))
    return 1;
  constexpr float kPi = 3.14159265f;
  const float part = std::max(passed / seconds, 0.0f);
  switch (curve) {
  case Curve::SlowStart: return 1 - std::cos(part * kPi / 2);
  case Curve::SlowEnd: return std::sin(part * kPi / 2);
  case Curve::SlowBoth: return (1 - std::cos(part * kPi)) / 2;
  default: return part;
  }
}

Transitions Transitions::Read(const TextPart& actor) {
  Transitions out;
  if (const TextPart* const usual = actor.Find("deft"))
    out.m_usual = ReadOne(*usual, {});
  const TextPart* const lists = actor.Find("trns");
  if (!lists)
    return out;
  for (const TextPart& from : lists->parts)
    for (const TextPart& to : from.parts)
      if (const TextPart* const step = to.name == "to" ? to.Find("step") : nullptr)
        out.m_pairs.push_back({from.text, to.text, ReadOne(*step, out.m_usual)});
  return out;
}

const Transition& Transitions::Between(std::string_view from, std::string_view to) const {
  const auto found = std::find_if(m_pairs.begin(), m_pairs.end(), [&](const Pair& pair) { return SameName(pair.from, from) && SameName(pair.to, to); });
  return found == m_pairs.end() ? m_usual : found->transition;
}

} // namespace vexxed
