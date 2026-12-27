#include "playback.hpp"

#include "animation/pose.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed::explorer {

std::size_t Playback::Frame() const {
  if (!animation || animation->frames <= 1 || animation->framesPerSecond <= 0)
    return 0;
  const auto frame = static_cast<std::size_t>(std::lround(time * static_cast<float>(animation->framesPerSecond)));
  return std::min(frame, animation->frames - 1);
}

void Playback::Clear() {
  name.clear();
  animation.reset();
  faceClip = {};
  face.reset();
  bones.clear();
  vertices.clear();
  positions.clear();
  time = 0;
  playing = true;
}

bool Playback::Start(const Character& character, const std::optional<ExpressionTargets>& targets, Clip clip) {
  if (!clip.animation || clip.animation->bones != character.bones.size())
    return false;
  name = std::move(clip.name);
  animation = std::move(clip.animation);
  faceClip = std::move(clip.face);
  time = 0;
  playing = true;
  Seek(character, targets, 0.f);
  return true;
}

void Playback::Advance(const Character& character, float dt) {
  if (!animation || !playing || dt <= 0.f)
    return;
  const float length = Length();
  const float passed = std::min(dt, 0.1f) * speed;
  if (length <= 0.f) {
    time = 0.f;
    if (face)
      face->Update(faceClip, 0.f, 0.f, 0.f, passed);
    Evaluate(character);
    return;
  }
  const float before = time;
  float after = time + passed;
  if (loop) {
    after = std::fmod(after, length);
    if (after < 0.f)
      after += length;
  } else if (after >= length) {
    after = length;
    playing = false;
  }
  time = after;
  if (face)
    face->Update(faceClip, before, after, length, passed);
  Evaluate(character);
}

void Playback::Seek(const Character& character, const std::optional<ExpressionTargets>& targets, float seconds) {
  if (!animation)
    return;
  const float length = Length();
  time = length > 0.f ? std::clamp(seconds, 0.f, length) : 0.f;
  if (targets && !faceClip.IsEmpty()) {
    face.emplace(*targets);
    for (const auto& cue : faceClip.cues) {
      const float end = cue.time + cue.fadeIn + cue.hold + cue.fadeOut;
      if (cue.time <= time && time <= end)
        face->Start(cue, time - cue.time);
    }
    face->Update(faceClip, time, time, length, 0.f);
  } else {
    face.reset();
  }
  Evaluate(character);
}

void Playback::StepFrame(const Character& character, const std::optional<ExpressionTargets>& targets, int delta) {
  if (!animation || animation->frames <= 1 || animation->framesPerSecond <= 0)
    return;
  playing = false;
  const int count = static_cast<int>(animation->frames);
  int next = static_cast<int>(Frame()) + delta;
  if (loop)
    next = (next % count + count) % count;
  else
    next = std::clamp(next, 0, count - 1);
  Seek(character, targets, static_cast<float>(next) / static_cast<float>(animation->framesPerSecond));
}

void Playback::Evaluate(const Character& character) {
  bones = PoseBones(character, *animation, time);
  MoveVertices(character, bones, vertices, face ? &*face : nullptr);
  positions.resize(vertices.size());
  for (std::size_t i = 0; i < vertices.size(); ++i)
    positions[i] = vertices[i].position;
}

} // namespace vexxed::explorer
