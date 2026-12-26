// Vexx and the camera that follows him, at the speed of the game: it calculates 60 steps a second, however often
// the picture is drawn.
#pragma once

#include "collision/solid_world.hpp"
#include "player/vexx.hpp"
#include "video/follow_camera.hpp"

#include <optional>
#include <utility>
#include <vector>

namespace vexxed {

class Play {
public:
  // `position`: that of his start in the level; `yaw` in radians. `lowest`: below it, he starts again.
  Play(const Vector& position, float yaw, float lowest);

  void Update(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls,
              const FollowControls& camera, float seconds);
  void Restart();
  // What creatures do to him. See the class Vexx.
  void Hurt(const VexxSettings& settings, const Vector& source, float damage, const std::optional<Vector>& thrown = std::nullopt);
  void Bounce(const VexxSettings& settings, bool isHigh);
  void SetHealth(float health) { m_vexx.health = health; }
  void Celebrate();
  void JumpHigh(const VexxSettings& settings);
  // Whether he has died since the last call. Then he is already back at his start, except if it was his last life.
  bool TakeDeath() { return std::exchange(m_hasDied, false); }
  void SetLastLife(bool isLast) { m_isLastLife = isLast; }
  void Push(const Vector& speed) { m_vexx.Push(speed); }
  // The ground under him, or what he holds on to, has moved like this, and takes him along, and the camera too.
  void Carry(const Matrix& change);

  // Links put him somewhere, or turn him (`yaw` in radians). Far away, the camera begins anew behind him.
  void Put(const Vector& position, float yaw);
  // He came through a rift, as he was in another level before: `through` leads from there to here. See FollowCamera::GoThrough
  void GoThrough(const Play& before, const Matrix& through, const Vector& middle, const Vector& front);
  void SetSpeed(const Vector& speed) { m_vexx.velocity = speed; }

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
  std::vector<Change> m_changes, m_changesBetween; // the second ones: not in an Update
  Moment m_last;
  float m_waiting = 0; // time that is less than a step
  float m_seconds = 0; // that the last Update took
  Vector m_carried{};  // the way that he was carried since then
  bool m_hasDied = false, m_isLastLife = false;
  bool m_attack = false, m_jump = false; // pressed, but there was no step yet
  float m_degreesRight = 0, m_degreesUp = 0;
};

} // namespace vexxed
