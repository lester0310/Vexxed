// How a character changes from one animation to the next.
//
// The files of the original say it for each pair of modes ("trns"), and for all others together ("deft"). A type without
// these changes at once. CActor::GetAnimationTransitionInfo in Actor.cpp of Vexx Decompiled, and the curves in DynamicMeshBase.cpp.
#pragma once

#include "files/compiled_text.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

struct Transition {
  enum class Curve { AtOnce, Even, SlowStart, SlowEnd, SlowBoth };
  Curve curve = Curve::AtOnce;
  float seconds = 0;

  bool IsOver(float passed) const { return curve == Curve::AtOnce || passed >= seconds; }
  float Amount(float passed) const; // how much there is of the new animation, from 0 to 1
};

class Transitions {
public:
  static Transitions Read(const TextPart& actor);
  const Transition& Between(std::string_view from, std::string_view to) const; // two modes

private:
  struct Pair {
    std::string from, to;
    Transition transition;
  };
  Transition m_usual;
  std::vector<Pair> m_pairs;
};

} // namespace vexxed
