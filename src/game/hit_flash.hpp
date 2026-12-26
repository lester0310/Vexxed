// When Vexx and the creatures flash after a hit. Without graphics.
// The rules follow CPlayerObject::Render and CCreature::Render of Vexx Decompiled. They count pictures; here there are always 60 in a second.
#pragma once

#include <algorithm>

namespace vexxed {

// Counts the pictures of the original that belong to a frame.
class PictureCounter {
public:
  int Advance(float seconds) {
    m_rest = std::min(m_rest + seconds * 60, 30.0f);
    const int pictures = static_cast<int>(m_rest);
    m_rest -= static_cast<float>(pictures);
    return pictures;
  }

private:
  float m_rest = 0;
};

// He flashes as long as nothing can hurt him: often at first, and then less and less.
class VexxFlash {
public:
  // `left`: seconds for which nothing can hurt him, of `whole`. Whether he flashes now
  bool Update(float seconds, float left, float whole) {
    for (int i = m_pictures.Advance(seconds); i > 0; --i)
      if (left > 0 || m_shown > 0)
        Next(whole > 0 ? std::clamp(left / whole, 0.0f, 1.0f) : 0);
    return m_shown > 0;
  }
  void Stop() { m_shown = 0; }

private:
  void Next(float left) {
    if (m_hidden > 0) {
      m_hidden = m_hidden >= m_pause ? 0 : m_hidden + 1;
    } else if (m_shown > 1) {
      m_shown = 0;
      m_hidden = 1;
      m_pause = 15 - static_cast<int>(left * 15);
    } else {
      ++m_shown;
    }
  }

  PictureCounter m_pictures;
  int m_shown = 0, m_hidden = 0, m_pause = 0; // pictures
};

// Every second picture for 0.2 seconds
class CreatureFlash {
public:
  bool Update(float seconds, float health) {
    if (health < m_health) {
      m_left = 0.2f;
      m_isShown = false;
    }
    m_health = health;
    const int pictures = m_pictures.Advance(seconds);
    if (pictures % 2 != 0)
      m_isShown = !m_isShown;
    const bool flashes = m_left > 0 && m_isShown;
    m_left = std::max(m_left - seconds, 0.0f);
    return flashes;
  }

private:
  PictureCounter m_pictures;
  float m_health = 0, m_left = 0;
  bool m_isShown = false;
};

} // namespace vexxed
