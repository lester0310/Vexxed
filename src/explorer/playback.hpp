// Skeletal and facial expression playback for a previewed character, independent of ImGui and GX.
#pragma once

#include "preview.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace vexxed::explorer {

struct Playback {
  std::string name;
  std::optional<Animation> animation;
  FaceClip faceClip;
  std::optional<Face> face;
  std::vector<Matrix> bones;
  std::vector<Character::Vertex> vertices;
  std::vector<Vector> positions;
  std::optional<Framing> framing;
  float time = 0;
  float speed = 1.f;
  bool playing = true;
  bool loop = true;

  bool Active() const { return animation.has_value(); }
  float Length() const { return animation ? animation->Length() : 0.f; }
  std::size_t Frame() const;
  std::size_t FrameCount() const { return animation ? animation->frames : 0; }
  void Clear();
  bool Start(const Character& character, const std::optional<ExpressionTargets>& targets, Clip clip);
  void Advance(const Character& character, float dt);
  void Seek(const Character& character, const std::optional<ExpressionTargets>& targets, float seconds);
  void StepFrame(const Character& character, const std::optional<ExpressionTargets>& targets, int delta);

private:
  void Evaluate(const Character& character);
};

} // namespace vexxed::explorer
