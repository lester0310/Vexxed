// Clocks on the screen, for example for the time that Vexx has to reach something. Without graphics.
// The rules follow CCountdownDisplay in CountdownDisplay.cpp and CVexxCountdownLinkEvent in GameEvents.cpp of Vexx Decompiled.
#pragma once

#include "files/links.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace vexxed {

struct Countdown {
  std::string name;      // may be empty
  std::size_t owner = 0; // the object that hears when the time is over
  float whole = 0, time = 0; // seconds
  bool countsUp = false, isPaused = false;
  bool hasMinutes = false, hasZeros = false;
  int digits = 1, decimals = 0;

  float opacity = 0; // of the digits
  float slide = 0;   // of the picture behind them: 0 outside of the screen, 1 at its place
  float size = 1;    // of the digits: a new number is larger for a moment

  std::string Text() const;

private:
  friend class Countdowns;
  enum class State { Appears, Runs, Leaves } state = State::Appears;
  float pulse = 0;
  int shown = -1;
  int Number() const; // whole seconds, before they are split into minutes
};

class Countdowns {
public:
  struct Expired {
    std::size_t owner;
    std::string name;
  };
  // The event "JCntDwn." for this object
  void Handle(std::size_t object, const LinkParameters& values);
  // Once a frame, with the real time. Those whose time is over, once each
  std::vector<Expired> Update(float seconds);
  const std::vector<Countdown>& Get() const { return m_all; }
  // Whether a clock has begun to show a new number since the last call: it ticks.
  bool TakeTick();

private:
  Countdown* Find(const std::string& name);
  void Start(std::size_t object, const LinkParameters& values, float time);
  void SetTime(Countdown& one, float time);
  void End(Countdown& one);

  std::vector<Countdown> m_all;
  std::vector<Expired> m_expired;
  bool m_ticks = false;
};

} // namespace vexxed
