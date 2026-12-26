#include "path_follower.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

Vector PathFollower::Start(const LevelPath& path, const Vector& position) {
  m_path = &path;
  const std::size_t point = path.IsAbsolute() ? path.ClosestPoint(position) : 0;
  m_time = path.ArriveTime(point);
  m_offset = path.IsAbsolute() ? Vector{} : position - path.Points()[point].position;
  m_hasJumped = true;
  return Position();
}

void PathFollower::Reset() {
  m_time = 0;
  m_hasJumped = true;
}

Vector PathFollower::Position() const { return m_path->Position(m_time) + m_offset; }

bool PathFollower::IsAtEnd() const {
  return m_path->Length() <= 0 ||
         (m_path->Kind() == LevelPath::Type::Once && (m_isForward ? m_time >= m_path->Length() : m_time <= 0));
}

// FindToAndFromNodes: while it waits, where it will go next
PathFollower::Way PathFollower::FindWay() const {
  const auto& parts = m_path->Parts();
  const std::size_t index = m_path->FindPart(m_time);
  const LevelPath::Part& part = parts[index];
  if (!part.IsWaiting())
    return m_isForward ? Way{part.from, part.to, false} : Way{part.to, part.from, false};
  const bool wraps = m_path->Kind() != LevelPath::Type::Once;
  if (m_isForward ? !wraps && index + 1 == parts.size() : !wraps && index == 0)
    return {part.from, part.from, true};
  const LevelPath::Part& next = parts[(index + (m_isForward ? 1 : parts.size() - 1)) % parts.size()];
  return {part.from, m_isForward ? next.to : next.from, true};
}

std::optional<float> PathFollower::TimeUntilStop() const {
  if (!m_stopPoint)
    return std::nullopt;
  std::optional<float> least;
  const bool wraps = m_path->Kind() != LevelPath::Type::Once;
  for (const LevelPath::Part& part : m_path->Parts()) {
    if (!part.IsWaiting() || part.from != *m_stopPoint)
      continue;
    float left = m_isForward ? part.begin - m_time : m_time - part.begin;
    if (left <= 0 && wraps)
      left += m_path->Length();
    if (left > 0 && (!least || left < *least))
      least = left;
  }
  return least;
}

PathFollower::Reached PathFollower::Advance(float seconds) {
  m_hasJumped = false;
  if (!m_path || m_isStopped || seconds <= 0)
    return {};
  const Way before = FindWay();
  if (const auto left = TimeUntilStop(); left && *left <= seconds) {
    seconds = *left;
    m_stopPoint.reset();
    m_isStopped = true;
  }
  m_time = m_path->Wrap(m_isForward ? m_time + seconds : m_time - seconds);
  const Way now = FindWay();
  Reached reached;
  if (now.from != before.from || now.to != before.to) {
    reached.arrived = now.from;
    if (!now.isWaiting)
      reached.departed = now.to;
  } else if (before.isWaiting && !now.isWaiting) {
    reached.departed = now.to;
  }
  return reached;
}

// CPathFollower::DoActions
void PathFollower::Do(std::uint32_t actions, std::optional<std::size_t> point) {
  if (!m_path)
    return;
  if ((actions & kLeavePath) != 0) {
    m_path = nullptr;
    return;
  }
  if (point && *point >= m_path->Points().size())
    return;
  if ((actions & kNeverStopAt) != 0)
    m_stopPoint.reset();
  if ((actions & kStop) != 0)
    m_isStopped = true;
  if ((actions & kForward) != 0)
    m_isForward = true;
  if ((actions & kBackward) != 0)
    m_isForward = false;
  if ((actions & kReverse) != 0)
    m_isForward = !m_isForward;
  if ((actions & kTowards) != 0 && point)
    TurnTowards(*point);
  if ((actions & kStopAt) != 0)
    m_stopPoint = point ? *point : FindWay().to;
  if ((actions & kJumpTo) != 0) {
    const std::size_t to = point ? *point : FindWay().to;
    m_time = m_path->ArriveTime(to);
    m_hasJumped = true;
    if (m_stopPoint == to) {
      m_stopPoint.reset();
      m_isStopped = true;
    }
  }
  if ((actions & kStopOrGo) != 0)
    m_isStopped = !m_isStopped;
  else if ((actions & kGo) != 0)
    m_isStopped = false;
}

// The direction in which it gets there sooner
void PathFollower::TurnTowards(std::size_t point) {
  const LevelPath::Type type = m_path->Kind();
  if (type == LevelPath::Type::Once) {
    m_isForward = m_path->ArriveTime(point) > m_time;
    return;
  }
  float forward = m_path->Length(), backward = m_path->Length();
  for (const LevelPath::Part& part : m_path->Parts())
    if (part.IsWaiting() && part.from == point) {
      forward = std::min(forward, m_path->Wrap(part.begin - m_time));
      backward = std::min(backward, m_path->Wrap(m_time - part.begin));
    }
  m_isForward = forward <= backward;
}

} // namespace vexxed
