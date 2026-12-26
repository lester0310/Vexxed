#include "level_name.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

constexpr float kChange = 0.5f; // seconds; all changes take this long
constexpr float kLow = 0.01f;   // the height of the letters at the beginning and at the end

float PartOf(float seconds) { return std::clamp(seconds / kChange, 0.0f, 1.0f); }
float Smooth(float part) { return (1 - std::cos(part * 3.14159265f)) / 2; }
float FadeOut(float seconds) { return 1 - PartOf(seconds) * PartOf(seconds); }

} // namespace

int LevelName::TextNumber(int world) {
  constexpr int kFirst = 24; // W_TMN of both; the text before the first one belongs to something else
  return world > 0 ? kFirst + world : 0;
}

std::vector<LevelName::Writing> LevelName::At(float seconds) {
  constexpr float kUsual = 2, kEnd = kUsual + 3; // when the usual letters come, and when they go
  std::vector<Writing> all;
  if (seconds >= 0 && seconds < kUsual + kChange)
    all.push_back({true, FadeOut(seconds - kUsual), kLow + (1 - kLow) * Smooth(PartOf(seconds))});
  if (seconds >= kUsual && seconds < kEnd + kChange)
    all.push_back({false, FadeOut(seconds - kEnd), 1 + (kLow - 1) * Smooth(PartOf(seconds - kEnd))});
  return all;
}

} // namespace vexxed
