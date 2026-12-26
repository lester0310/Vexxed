#include "platform.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

void PlatformSettings::Apply(const TextPart& settings) {
  const auto read = [&](const char* name, float& value) {
    const TextPart* part = settings.Find(name);
    if (const double number = part ? part->Number() : value; std::isfinite(number))
      value = static_cast<float>(number);
  };
  const auto choose = [&](const char* name, int now, int most) {
    const TextPart* part = settings.Find(name);
    const double number = part ? part->Number() : now;
    return number >= 0 && number <= most ? static_cast<int>(number) : 0;
  };
  sinking = static_cast<Sinking>(choose("sagtype", static_cast<int>(sinking), 2));
  read("maxsag", depth);
  read("sagmass", mass);
  read("oversag", deeper);
  read("sagtime", time);
  read("sagrt", returnTime);
  read("sagrd", returnDelay);
  read("sagmins", leastSpeed);
  if (time <= 0)
    time = 1;
  whenEntered = static_cast<Entered>(choose("embarks", static_cast<int>(whenEntered), 4));
  whenLeft = static_cast<Left>(choose("disembarks", static_cast<int>(whenLeft), 5));
  read("embarkdelay", enteredDelay);
  read("disembarkdelay", leftDelay);
  read("gravity", gravity);
  enteredBits = static_cast<std::uint32_t>(choose("ap_ec", static_cast<int>(enteredBits), 3));
  leftBits = static_cast<std::uint32_t>(choose("ap_dc", static_cast<int>(leftBits), 3));
}

Sinker::Sinker(const PlatformSettings& settings) : m_settings(&settings), m_state(settings.leastSpeed > 0 ? State::Fixed : State::Up) {}

void Sinker::Land(float speed) {
  if (m_state == State::Fixed && speed >= m_settings->leastSpeed)
    m_state = State::Up;
}

bool Sinker::IsDown() const { return m_settings->sinking != PlatformSettings::Sinking::No && m_depth >= m_settings->depth && m_state == State::Sunk; }

bool Sinker::IsUp() const { return m_settings->sinking != PlatformSettings::Sinking::No && m_depth == 0 && m_state == State::Up; }

// CSagInfo::Update
void Sinker::Update(float mass, float seconds) {
  const PlatformSettings& settings = *m_settings;
  if (settings.sinking == PlatformSettings::Sinking::No)
    return;
  if (m_state == State::Waiting && settings.returnTime != 0 && (m_wait -= seconds) <= 0)
    m_state = State::Returning;

  float goal = 0;
  if (m_state != State::Fixed && mass > 0)
    goal = settings.depth * (settings.mass > 0 ? std::min(mass / settings.mass, 1.0f) : 1);
  const bool begins = mass > 0 && goal == 0 && m_state == State::Up;
  if ((goal != m_goal && (m_state != State::Waiting || goal != m_depth)) || begins) {
    m_speed = 0;
    if (m_depth <= goal) {
      m_state = settings.deeper == 0 ? State::Sunk : State::TooDeep;
    } else {
      m_state = State::Waiting;
      m_wait = settings.returnDelay;
    }
  }
  m_goal = goal;
  if (m_state == State::TooDeep)
    goal += settings.deeper;
  else if (m_state == State::Waiting)
    goal = m_depth;

  const float way = goal - m_depth;
  if (way == 0) {
    m_speed = 0;
    if (m_state != State::Fixed && m_state != State::Waiting)
      m_state = State::Sunk;
    if (m_state == State::Sunk && mass == 0)
      m_state = settings.leastSpeed > 0 && goal == 0 ? State::Fixed : State::Up;
    return;
  }
  const float rate = (settings.depth + settings.deeper) / (m_state == State::Returning ? settings.returnTime : settings.time);
  m_speed = settings.sinking == PlatformSettings::Sinking::Evenly ? rate : m_speed + rate * seconds;
  const float step = m_speed * seconds;
  m_depth = m_speed == 0 || step >= std::fabs(way) ? goal : m_depth + std::copysign(step, way);
}

} // namespace vexxed
