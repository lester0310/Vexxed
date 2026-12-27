// Shows facial expressions: moves some vertices of a character before its bones move them.
//
// Two kinds of expressions add up:
//   - the one that plays together with an animation, at the same time and speed. When the animation changes, it changes at
//     once, also while the bones are still between the two. Without one, the face is that of the model at rest.
//   - cues: an event at a moment of an animation starts one. It fades in and out by itself, also after the animation has
//     changed. At most 6 at once; more are left out. Vexx blinks in the same way, at random moments.
// Strengths below 0.05 count as nothing, and one target is never stronger than 1.
// The rules follow UpdateMorphs and EvaluateMorphs in hud_ui_overlay_suite.cpp, SetMorphLayerAnimation in
// engine_actors_animations.cpp, morph_evaluate.cpp, morph_targets.cpp, and for the moments of the cues
// CTimeLinkCause::ConditionIsTrue in link_event_parameters.cpp of Vexx Decompiled. That the vertices move before the bones, and
// the normals not at all, is in enemies_world_combat_tail.cpp.
// One rule is left out: the game keeps only 4 targets for a group of vertices. Only 4 pictures in two films have a fifth.
#pragma once

#include "files/character.hpp"
#include "files/expression.hpp"
#include "files/expression_names.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace vexxed {

// The expressions of one animation, for one model.
struct FaceClip {
  struct Cue {
    std::vector<std::size_t> targets;
    float time = 0; // seconds from the start of the animation
    float strength = 1;
    float fadeIn = 0, hold = 0, fadeOut = 0; // seconds
  };

  std::optional<Expression> expression;
  std::vector<Cue> cues;

  bool IsEmpty() const { return !expression && cues.empty(); }

  using ReadFile = std::function<std::optional<std::vector<std::uint8_t>>(const std::string& name, std::string& error)>;
  // Leaves out what cannot be read or does not fit the model, as the game does, and calls `warn` with the reason.
  using Warn = std::function<void(const std::string& message)>;
  static FaceClip Load(const ExpressionNames& names, const ExpressionTargets& targets, const ReadFile& read, const Warn& warn);
  static std::optional<Cue> LoadCue(const ExpressionNames::Cue& cue, const ExpressionTargets& targets, const ReadFile& read,
                                    const Warn& warn);
};

class Face {
public:
  explicit Face(ExpressionTargets targets);

  const ExpressionTargets& Targets() const { return m_targets; }

  // Goes on with the same expressions on another model. Returns false, and changes nothing, if it has another number of targets.
  bool ChangeTargets(ExpressionTargets targets);

  // `cue`: that of `names`
  void SetBlink(FaceClip::Cue cue, const BlinkNames& names);

  // Shows it at once. `time`: since it began
  void Start(const FaceClip::Cue& cue, float time);

  // Call this once for each frame. `before` and `after`: the time in the animation at the last frame and now. If it has
  // started again since then, `after` is the smaller one. `length`: of the animation. `passed`: since the last frame.
  // All in seconds.
  void Update(const FaceClip& clip, float before, float after, float length, float passed);

  // How strong each target is now, from 0 to 1.
  const std::vector<float>& Strengths() const { return m_strengths; }

  // `vertices`: all those of the model, at rest
  void Move(std::vector<Character::Vertex>& vertices) const;

private:
  struct Layer {
    std::vector<std::size_t> targets;
    float time = 0, strength = 0, fadeIn = 0, hold = 0, fadeOut = 0;
    bool isActive = false;
    float Weight() const;
  };
  void UpdateBlink(float passed);
  float Random(float middle, float range);
  void Add(std::size_t target, float strength);

  ExpressionTargets m_targets;
  std::vector<float> m_strengths; // one for each target
  std::array<Layer, 6> m_layers;
  struct Blink {
    FaceClip::Cue cue;
    BlinkNames names;
    float untilNext = 0;        // seconds until the next round
    std::vector<float> waiting; // the same for each blink of the rounds that have begun
  };
  std::optional<Blink> m_blink;
  std::minstd_rand m_random; // always the same numbers, so that measurements can be compared
};

} // namespace vexxed
