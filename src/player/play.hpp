// Vexx and the camera that follows him, at the speed of the game: it calculates 60 steps a second, however often
// the picture is drawn.
#pragma once

#include "collision/solid_world.hpp"
#include "player/vexx.hpp"
#include "video/follow_camera.hpp"

#include <vector>

namespace vexxed {

class Play {
public:
  // `position`: that of his start in the level; `yaw` in radians. `lowest`: below it, he starts again.
  Play(const Vector& position, float yaw, float lowest);

  void Update(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls,
              const FollowControls& camera, float seconds);
  void Restart();
  // The ground under him, or what he holds on to, has moved like this, and takes him along, and the camera too.
  void Carry(const Matrix& change);

  // What he began to do in the last Update, in order. There can be several, or none.
  struct Change {
    Vexx::Action from, to;
    bool onGround; // after it
  };
  const std::vector<Change>& Changes() const { return m_changes; }

  const Vexx& Get() const { return m_vexx; }
  // Where walls leave the camera no room, it would show him from inside.
  bool IsCameraInside() const;
  // What to show now: between the last two steps, so that he moves smoothly
  Matrix Place() const;  // of his model, which stands on height 0
  Matrix View() const;   // from the level to the camera

private:
  struct Moment {
    Vector position{}, eye{}, lookAt{};
    float yaw = 0, lean = 0, bank = 0;
  };
  Moment Now() const;
  Moment Between() const;

  Vector m_start;
  float m_startYaw, m_lowest;
  Vexx m_vexx;
  FollowCamera m_camera;
  std::vector<Change> m_changes;
  Moment m_last;
  float m_waiting = 0; // time that is less than a step
  float m_seconds = 0; // that the last Update took
  Vector m_carried{};  // the way that he was carried since then
  bool m_attack = false, m_jump = false; // pressed, but there was no step yet
  float m_degreesRight = 0, m_degreesUp = 0;
};

} // namespace vexxed
