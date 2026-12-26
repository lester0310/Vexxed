#include "countdowns.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

enum Action { kStart = 1, kRestart = 2, kAdd = 4, kEnd = 8, kEndAll = 16, kPause = 32, kGoOn = 64 }; // TODO: 128 saves the time; no level uses it
constexpr float kFading = 0.3f, kSliding = 0.9f, kPulse = 0.1f; // seconds
constexpr float kPi = 3.14159265f;

std::string WithWidth(int number, int width, bool hasZeros) {
  const std::string digits = std::to_string(number);
  const auto wanted = static_cast<std::size_t>(std::clamp(width, 1, 4));
  return std::string(wanted > digits.size() ? wanted - digits.size() : 0, hasZeros ? '0' : ' ') + digits;
}

} // namespace

int Countdown::Number() const {
  if (decimals == 0)
    return static_cast<int>(time + 0.99f);
  const float parts = decimals == 1 ? 10.0f : decimals == 2 ? 100.0f : 1000.0f;
  return static_cast<int>(time * parts + 0.5f) / static_cast<int>(parts);
}

std::string Countdown::Text() const {
  const int number = Number();
  if (hasMinutes)
    return WithWidth(number / 60, digits > 3 ? 2 : 1, hasZeros) + ":" + WithWidth(number % 60, 2, true);
  std::string text = WithWidth(number, digits, hasZeros);
  if (decimals > 0 && text.size() <= 2) {
    text += '.';
    float rest = std::max(time - static_cast<float>(number), 0.0f);
    for (int i = 0; i < decimals; ++i) {
      rest *= 10;
      const int digit = std::min(static_cast<int>(rest), 9);
      rest -= static_cast<float>(digit);
      text += std::to_string(digit);
    }
  }
  return text;
}

Countdown* Countdowns::Find(const std::string& name) {
  const auto found = std::find_if(m_all.begin(), m_all.end(), [&](const Countdown& one) { return one.state != Countdown::State::Leaves && SameName(one.name, name); });
  return found == m_all.end() ? nullptr : &*found;
}

void Countdowns::Handle(std::size_t object, const LinkParameters& values) {
  const int actions = values.Integer("a", kStart);
  const std::string& name = values.Text("n");
  const double written = values.Number("t");
  const float time = std::isfinite(written) ? static_cast<float>(std::clamp(written, 0.0, 1e5)) : 0;
  const auto stop = [&](bool all) { // they leave the screen, and nobody hears of it
    for (Countdown& one : m_all)
      if (all || SameName(one.name, name))
        one.state = Countdown::State::Leaves;
  };
  if ((actions & (kEndAll | kEnd)) != 0)
    stop((actions & kEndAll) != 0 || name.empty());
  if ((actions & kStart) != 0) {
    stop(false);
    Start(object, values, time);
  }
  Countdown* const one = Find(name);
  if ((actions & kRestart) != 0) {
    if (!one)
      return Start(object, values, time);
    if (time != 0)
      one->whole = time;
    SetTime(*one, one->countsUp ? 0 : one->whole);
  }
  if (!one)
    return;
  if ((actions & kAdd) != 0)
    SetTime(*one, one->whole != 0 ? std::min(one->time + time, one->whole) : one->time + time);
  if ((actions & kPause) != 0)
    one->isPaused = true;
  if ((actions & kGoOn) != 0)
    one->isPaused = false;
}

void Countdowns::Start(std::size_t object, const LinkParameters& values, float time) {
  Countdown one;
  one.name = values.Text("n");
  one.owner = object;
  one.whole = time;
  one.countsUp = values.Integer("k") != 0;
  one.time = one.countsUp ? 0 : time;
  const std::uint32_t format = values.Bits("f");
  one.hasMinutes = (format & 1) != 0;
  one.hasZeros = (format & 2) != 0;
  one.digits = std::clamp(values.Integer("d", 1), 0, 4);
  one.decimals = std::clamp(values.Integer("dp"), 0, 3);
  while (one.digits + one.decimals > 3 && one.decimals > 0)
    --one.decimals;
  m_all.push_back(std::move(one));
}

void Countdowns::SetTime(Countdown& one, float time) {
  one.time = time;
  if (one.countsUp ? one.whole > 0 && one.time >= one.whole : one.time <= 0) {
    one.time = one.countsUp ? one.whole : 0;
    End(one);
  }
}

void Countdowns::End(Countdown& one) {
  one.state = Countdown::State::Leaves;
  m_expired.push_back({one.owner, one.name});
}

std::vector<Countdowns::Expired> Countdowns::Update(float seconds) {
  using State = Countdown::State;
  for (Countdown& one : m_all) {
    if (!one.isPaused && one.state == State::Runs) {
      one.time += one.countsUp ? seconds : -seconds;
      if (one.countsUp ? one.whole > 0 && one.time > one.whole : one.time < 0) {
        one.time = one.countsUp ? one.whole : 0;
        End(one);
      }
    }
    const bool leaves = one.state == State::Leaves;
    one.pulse = std::max(one.pulse - seconds, 0.0f);
    if (!leaves) {
      one.slide = std::min(one.slide + seconds / kSliding, 1.0f);
      if (one.slide == 1)
        one.opacity = std::min(one.opacity + seconds / kFading, 1.0f);
      if (one.opacity == 1)
        one.state = State::Runs;
    } else if (one.opacity > 0) {
      one.opacity = std::max(one.opacity - seconds / kFading, 0.0f);
    } else {
      one.slide = std::max(one.slide - seconds / kSliding, 0.0f);
    }
    if (const int number = one.Number(); number != one.shown) {
      one.shown = number;
      one.pulse = kPulse;
      m_ticks = m_ticks || one.state == State::Runs;
    }
    one.size = 1 + 0.05f * std::sin(one.pulse / kPulse * kPi);
  }
  std::erase_if(m_all, [](const Countdown& one) { return one.state == State::Leaves && one.opacity == 0 && one.slide == 0; });
  return std::exchange(m_expired, {});
}

bool Countdowns::TakeTick() { return std::exchange(m_ticks, false); }

} // namespace vexxed
