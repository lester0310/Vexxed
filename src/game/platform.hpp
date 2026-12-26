// Platforms that do something when Vexx stands on them: they sink under his weight, fall down and come back, or start on
// their path. Without graphics. The rules follow CPlatformBehaviour in PlatformBehaviour.cpp of Vexx Decompiled.
#pragma once

#include "files/compiled_text.hpp"
#include "files/vector.hpp"

#include <cstdint>

namespace vexxed {

struct PlatformSettings {
  enum class Sinking { No, Evenly, Faster }; // SagType
  enum class Entered { Nothing, Goes, Stops, Falls, ComesBack };
  enum class Left { Nothing, Stops, Goes, GoesToStart, Falls, ComesBack };
  static constexpr std::uint32_t kBeginsAgain = 1, kEndsOther = 2; // what a new wait does

  Sinking sinking = Sinking::No;
  float depth = 0;                     // under the weight `mass`, or under any weight if that is 0
  float mass = 0;
  float deeper = 0;                    // so much more at first, before it comes back to `depth`
  float time = 1, returnTime = 0;      // seconds for the whole way; 0 on the way back: it stays down
  float returnDelay = 0;
  float leastSpeed = 0;                // if above 0: only sinks when he lands at least so fast
  Entered whenEntered = Entered::Nothing;
  Left whenLeft = Left::Nothing;
  float enteredDelay = 0, leftDelay = 0; // seconds
  std::uint32_t enteredBits = 0, leftBits = 0;
  float gravity = 0;       // while it falls
  Vector middle{}, size{}; // of the model

  void Apply(const TextPart& settings); // actor_variables, first of the type and then of the object
  bool DoesSomething() const { return sinking != Sinking::No || whenEntered != Entered::Nothing || whenLeft != Left::Nothing; }
};

// How deep a platform is now
class Sinker {
public:
  explicit Sinker(const PlatformSettings& settings);

  void Land(float speed); // somebody comes down on it with this speed
  // `mass`: of all who stand on it
  void Update(float mass, float seconds);
  float Depth() const { return m_depth; }
  bool IsDown() const;
  bool IsUp() const;

private:
  enum class State { Up, Fixed, TooDeep, Sunk, Returning, Waiting };

  const PlatformSettings* m_settings;
  State m_state;
  float m_depth = 0, m_goal = 0, m_speed = 0, m_wait = 0;
};

} // namespace vexxed
