// Moves an object along a path of the level: when it goes, waits, stops and turns back.
//
//   PathFollower follower;
//   position = follower.Start(path, position);
//   const auto reached = follower.Advance(seconds); // once a frame, as long as IsMoving
//   position = follower.Position();
//
// The rules follow path_followers.cpp of Vexx Decompiled. Objects that slide on a path when they are pushed (the setting
// SLIDESONPATH, 26 objects) are not supported: they stay where they are.
#pragma once

#include "files/paths.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace vexxed {

class PathFollower {
public:
  // What the link event "Path" can do, its parameter Do
  enum Action : std::uint32_t {
    kChangePath = 2, kLeavePath = 4, kStop = 8, kGo = 0x10, kStopOrGo = 0x20, kForward = 0x40, kBackward = 0x80, kReverse = 0x100,
    kTowards = 0x200, kStopAt = 0x400, kJumpTo = 0x800, kNeverStopAt = 0x1000,
  };
  // Points of the path, for the causes PathArrive and PathDepart
  struct Reached {
    std::optional<std::size_t> arrived;
    std::optional<std::size_t> departed; // the point that comes next
  };

  // Follows a path from its start. The path must stay where it is. Returns where the object is now.
  Vector Start(const LevelPath& path, const Vector& position);
  void Reset(); // back to the start of the path
  const LevelPath* Path() const { return m_path; }

  Reached Advance(float seconds);
  Vector Position() const; // only with a path
  Matrix Turn() const { return m_path->Turn(m_time); }

  // `point`: from 0, or nothing for the next one. All but kChangePath.
  void Do(std::uint32_t actions, std::optional<std::size_t> point);
  // Whether Advance and Position give anything new
  bool IsMoving() const { return m_path && (m_hasJumped || (!m_isStopped && !IsAtEnd())); }

private:
  struct Way { // where it comes from, and where it goes
    std::size_t from, to;
    bool isWaiting;
  };
  Way FindWay() const;
  bool IsAtEnd() const;
  void TurnTowards(std::size_t point);
  std::optional<float> TimeUntilStop() const; // seconds

  const LevelPath* m_path = nullptr;
  Vector m_offset{};
  float m_time = 0;
  bool m_isForward = true, m_isStopped = false;
  bool m_hasJumped = false; // the object is not yet where it should be
  std::optional<std::size_t> m_stopPoint;
};

} // namespace vexxed
