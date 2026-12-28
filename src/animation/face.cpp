#include "face.hpp"

#include <algorithm>
#include <utility>

namespace vexxed {

namespace {

std::optional<Expression> LoadExpression(const std::string& name, const ExpressionTargets& targets, const FaceClip::ReadFile& read,
                                         const FaceClip::Warn& warn) {
  std::string error;
  const auto data = read(name, error);
  auto expression = data ? Expression::Parse(*data, error) : std::nullopt;
  if (expression && expression->modelTargets != targets.targets.size()) {
    expression.reset();
    error = "it belongs to another model";
  }
  if (!expression)
    warn(name + ": " + error);
  return expression;
}

} // namespace

std::optional<FaceClip::Cue> FaceClip::LoadCue(const ExpressionNames::Cue& cue, const ExpressionTargets& targets, const ReadFile& read,
                                               const Warn& warn) {
  auto expression = LoadExpression(cue.file, targets, read, warn);
  if (!expression)
    return std::nullopt;
  const float second = static_cast<float>(expression->framesPerSecond);
  return Cue{std::move(expression->targets), cue.time, cue.strength, cue.fadeIn / second, cue.hold / second, cue.fadeOut / second};
}

FaceClip FaceClip::Load(const ExpressionNames& names, const ExpressionTargets& targets, const ReadFile& read, const Warn& warn) {
  FaceClip clip;
  if (!names.file.empty())
    clip.expression = LoadExpression(names.file, targets, read, warn);
  for (const ExpressionNames::Cue& name : names.cues) {
    if (auto cue = LoadCue(name, targets, read, warn))
      clip.cues.push_back(std::move(*cue));
  }
  return clip;
}

Face::Face(ExpressionTargets targets) : m_targets(std::move(targets)), m_strengths(m_targets.targets.size()) {}

bool Face::ChangeTargets(ExpressionTargets targets) {
  if (targets.targets.size() != m_targets.targets.size())
    return false;
  m_targets = std::move(targets);
  return true;
}

float Face::Layer::Weight() const {
  if (time < fadeIn)
    return strength * time / fadeIn;
  if (time > fadeIn + hold)
    return fadeOut > 0 ? strength * std::max(1 - (time - fadeIn - hold) / fadeOut, 0.0f) : 0;
  return strength;
}

void Face::Start(const FaceClip::Cue& cue, float time) {
  const auto free = std::find_if(m_layers.begin(), m_layers.end(), [](const Layer& layer) { return !layer.isActive; });
  if (free == m_layers.end())
    return;
  free->targets.assign(cue.targets.begin(), cue.targets.end()); // keeps its memory
  free->time = time;
  free->strength = cue.strength;
  free->fadeIn = cue.fadeIn;
  free->hold = cue.hold;
  free->fadeOut = cue.fadeOut;
  free->isActive = true;
}

void Face::SetBlink(FaceClip::Cue cue, const BlinkNames& names) {
  m_blink = Blink{std::move(cue), names, 0, {}};
  m_blink->waiting.reserve(8);
}

float Face::Random(float middle, float range) {
  const float part = static_cast<float>(m_random() - m_random.min()) / static_cast<float>(m_random.max() - m_random.min());
  return middle + range * (2 * part - 1);
}

// CLinkEventState::Update in link_event.cpp
void Face::UpdateBlink(float passed) {
  Blink& blink = *m_blink;
  for (float& wait : blink.waiting)
    wait -= passed;
  blink.untilNext -= passed;
  while (blink.untilNext <= 0) {
    blink.waiting.push_back(blink.untilNext + Random(blink.names.delay, blink.names.delayRange));
    blink.untilNext += std::max(Random(blink.names.again, blink.names.againRange), 0.1f);
  }
  std::erase_if(blink.waiting, [&](float wait) {
    if (wait > 0)
      return false;
    Start(blink.cue, -wait);
    return true;
  });
}

void Face::Add(std::size_t target, float strength) {
  constexpr float kWeakest = 0.05f;
  if (strength >= kWeakest)
    m_strengths[target] = std::min(m_strengths[target] + strength, 1.0f);
}

void Face::Update(const FaceClip& clip, float before, float after, float length, float passed) {
  for (Layer& layer : m_layers) {
    layer.time += passed;
    layer.isActive = layer.isActive && layer.time <= layer.fadeIn + layer.hold + layer.fadeOut;
  }
  for (const FaceClip::Cue& cue : clip.cues) {
    const bool hasRestarted = after < before;
    if (hasRestarted ? cue.time < before && cue.time >= after : cue.time < before || cue.time >= after)
      continue;
    // The game starts it at 0 and shows it one frame later. Here it does not depend on how long a frame takes.
    const float since = after - cue.time + (cue.time < after ? 0 : length);
    Start(cue, std::clamp(since, 0.0f, std::max(passed, 0.0f)));
  }
  if (m_blink)
    UpdateBlink(passed);

  std::fill(m_strengths.begin(), m_strengths.end(), 0.0f);
  if (clip.expression) {
    const Expression& expression = *clip.expression;
    const float position = std::max(after, 0.0f) * static_cast<float>(expression.framesPerSecond);
    const float last = static_cast<float>(expression.frames - 1);
    const auto first = static_cast<std::size_t>(std::min(position, last));
    const std::size_t second = std::min(first + 1, expression.frames - 1);
    const float part = std::min(position, last) - static_cast<float>(first);
    const std::size_t curves = expression.targets.size();
    for (std::size_t i = 0; i < curves; ++i) {
      const float a = expression.strengths[first * curves + i], b = expression.strengths[second * curves + i];
      Add(expression.targets[i], a + (b - a) * part);
    }
  }
  for (const Layer& layer : m_layers) {
    if (!layer.isActive)
      continue;
    const float weight = layer.Weight();
    for (const std::size_t target : layer.targets)
      Add(target, weight);
  }
}

// Morph::CMorphTable::Add: keeps at most the last 4 active morph targets per vertex.
void Face::Move(std::vector<Character::Vertex>& vertices) const {
  constexpr std::uint8_t kMaxPerVertex = 4;
  std::vector<std::uint8_t> applied(vertices.size(), 0);
  for (std::size_t target = m_strengths.size(); target-- > 0;) {
    const float strength = m_strengths[target];
    if (strength == 0)
      continue;
    for (const ExpressionTargets::Move& move : m_targets.targets[target]) {
      if (applied[move.vertex] >= kMaxPerVertex)
        continue;
      ++applied[move.vertex];
      auto& position = vertices[move.vertex].position;
      for (std::size_t i = 0; i < 3; ++i)
        position[i] += move.move[i] * strength;
    }
  }
}

} // namespace vexxed
