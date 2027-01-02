#include "play.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {

using namespace vector_math;

Play::Play(const Vector& position, float yaw, float lowest) : m_start(position), m_startYaw(yaw), m_lowest(lowest) { Restart(); }

void Play::Restart() {
  m_vexx = {};
  m_vexx.position = m_start;
  m_vexx.yaw = m_startYaw;
  SetFocus(std::nullopt);
  m_allowed = kEverything;
  m_camera.Stand(false);
  m_camera.Start(m_start, m_startYaw);
  m_last = Now();
  m_waiting = m_seconds = 0;
  m_carried = {};
  m_jump = m_attack = false;
  m_degreesRight = m_degreesUp = 0;
  Hold(false);
  m_isInHands = m_isStopped = false;
  m_buttons = {};
  Freeze(false);
}

// CVexxConstraintLinkEvent::Apply
void Play::Allow(std::uint32_t allowed, std::uint32_t forbidden) {
  if ((allowed & 1) != 0)
    m_allowed = ~(forbidden >> 1) & kEverything;
  else if ((forbidden & 1) != 0)
    m_allowed = allowed >> 1;
  else
    m_allowed = (m_allowed | allowed >> 1) & ~(forbidden >> 1);
}

void Play::DropIn() {
  m_dropsIn = true;
  m_vexx.onGround = false;
  m_vexx.Protect(true);
}

void Play::Put(const Vector& position, float yaw) {
  constexpr float kFar = 2;
  const Vector way = position - m_vexx.position;
  m_vexx.position = position;
  m_vexx.yaw = yaw;
  if (Length(way) > kFar) {
    if (!m_focus && !m_camera.Stands())
      m_camera.Start(position, yaw);
    m_last = Now();
    m_waiting = 0;
    m_carried = {};
  } else {
    m_last.position = m_last.position + way;
    m_last.yaw = yaw;
    if (m_focus || m_camera.Stands())
      return;
    m_camera.Carry(way);
    m_last.eye = m_last.eye + way;
    m_last.lookAt = m_last.lookAt + way;
  }
}

void Play::GoThrough(const Play& before, const Matrix& through, const Vector& middle, const Vector& front) {
  const auto turn = [&](const Vector& way) { return Transform(through, way) - Transform(through, {}); };
  const auto turnYaw = [&](float yaw) {
    const Vector ahead = turn({std::sin(yaw), 0, std::cos(yaw)});
    return std::atan2(ahead[0], ahead[2]);
  };
  Vector place = Transform(through, before.m_vexx.position);
  place[1] = std::max(place[1], m_start[1]); // the ground may be a little higher here
  m_vexx.position = place;
  m_vexx.yaw = turnYaw(before.m_vexx.yaw);
  constexpr float kSlower = 0.4f; // CPlayerObject::HandlePortalCrossed
  m_vexx.velocity = turn(before.m_vexx.velocity);
  m_vexx.velocity[0] *= kSlower;
  m_vexx.velocity[2] *= kSlower;
  m_vexx.health = before.m_vexx.health;
  const FollowCamera own = m_camera;
  m_camera = before.m_camera;
  m_camera.TakeWishes(own); // of the links in this level
  m_camera.GoThrough(through, middle, front);
  m_last = Now();
  m_waiting = 0;
  m_carried = {};
}

void Play::ComeBack(const Play& before, const Vector& position, float yaw) {
  Restart();
  Put(position, yaw);
  m_vexx.health = before.m_vexx.health;
}

void Play::Hurt(const VexxSettings& settings, const Vector& source, float damage, const std::optional<Vector>& thrown) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Hurt(settings, source, damage, thrown);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Knock(const VexxSettings& settings, const Vector& source, const std::optional<Vector>& thrown) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Knock(settings, source, thrown);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::JumpHigh(const VexxSettings& settings) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.JumpHigh(settings);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Jump(const VexxSettings& settings) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Jump(settings);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

bool Play::Harm(const VexxSettings& settings, const Vector& source, float damage, HarmKind kind, const std::function<float()>& chance) {
  const Vexx::Action before = m_vexx.action;
  const bool isHurt = m_vexx.Harm(settings, source, damage, kind, chance);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
  return isHurt;
}

void Play::Perform(std::optional<Performance> performance) {
  m_performance = std::move(performance);
  m_performed = 0;
  if (m_performance)
    Put(m_performance->moments[0].position, m_performance->moments[0].yaw);
}

// CPerformance::AdvancePlaying
void Play::StepPerformance() {
  constexpr int kIdle = 1; // 2 to 5: sneaks, walks, jogs and runs. The speed shows which one, as always
  m_performed += Vexx::kStep;
  const Performance::Moment now = m_performance->At(m_performed);
  m_vexx.Perform(now.position, now.yaw, now.mode > kIdle);
  if (m_performed >= m_performance->Length())
    m_performance.reset();
}

void Play::FakeRun(bool runs) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.FakeRun(runs);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Idle() {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Idle();
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Fall() {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Fall();
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Pose(std::string_view mode) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Pose(mode);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::ChangePower(std::string_view mode) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.ChangePower(mode);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Lose() {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Lose();
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::HoldAfterRound() {
  const Vexx::Action before = m_vexx.action;
  m_vexx.HoldAfterRound();
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Kill(const VexxSettings& settings) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Kill(settings);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Throw(const Vector& speed) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Throw(speed);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::ToggleLook() {
  if (m_look.IsOn())
    return m_look.End();
  if (m_focus || m_sceneYaw || m_stays || m_isFrozen)
    return;
  const Vexx::Action before = m_vexx.action;
  if (!m_vexx.StartLooking())
    return;
  m_look.Start(m_vexx.yaw, m_camera.eye, m_camera.lookAt, !m_vexx.HangsStill() ? 0 : m_vexx.action == Vexx::Action::BarHangRight ? -1 : 1, m_vexx.IsAtSurface());
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Lift() {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Lift();
  m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Celebrate() {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Celebrate();
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Bounce(const VexxSettings& settings, bool isHigh) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Bounce(settings, isHigh);
  m_changesBetween.push_back({before, m_vexx.action, false});
}

// How far of `way` his body gets from `from`: a wall stops it, and what is left goes along the wall.
static Vector PastWalls(const SolidWorld& world, std::size_t carrier, const Vector& from, const Vector& way) {
  constexpr float kRadius = 0.3f, kBalls[] = {-0.32f, -0.02f, 0.26f}, kWall = 0.5f, kGap = 0.002f; // as in player/vexx_body.hpp
  const auto blocked = [&](const Vector& start, const Vector& move) {
    std::optional<Hit> first;
    for (const float height : kBalls) {
      const auto hit = world.FindHit(start + Vector{0, height, 0}, move, kRadius, carrier);
      if (hit && std::fabs(hit->normal[1]) < kWall && Dot(hit->normal, move) < 0 && (!first || hit->fraction < first->fraction))
        first = hit;
    }
    return first;
  };
  if (Length(way) < 1e-6f)
    return way;
  const auto wall = blocked(from, way);
  if (!wall)
    return way;
  const Vector reached = way * std::max(wall->fraction - kGap / Length(way), 0.0f), left = way - reached;
  const Vector along = left - wall->normal * Dot(left, wall->normal);
  if (Length(along) < 1e-6f)
    return reached;
  const auto next = blocked(from + reached, along);
  return reached + (next ? along * std::max(next->fraction - kGap / Length(along), 0.0f) : along);
}

void Play::Carry(const Matrix& change, const SolidWorld* world, std::size_t carrier) {
  const Vector ahead = {std::sin(m_vexx.yaw), 0, std::cos(m_vexx.yaw)};
  const float x = Dot({change[0][0], change[0][1], change[0][2]}, ahead), z = Dot({change[2][0], change[2][1], change[2][2]}, ahead);
  const float turned = x == 0 && z == 0 ? 0 : std::remainder(std::atan2(x, z) - m_vexx.yaw, 2 * 3.14159265f);
  const Vector before = m_vexx.position;
  const Vector wanted = Transform(change, before) - before, got = world ? PastWalls(*world, carrier, before, wanted) : wanted;
  if (got != wanted) { // CActor::Move of a passenger: with its collision
    m_vexx.position = before + got;
    m_last.position = m_last.position + got;
  } else {
    for (Vector* const position : {&m_vexx.position, &m_last.position})
      *position = Transform(change, *position); // CActor::Turn: WorldPosition(before * PositionOf(*passenger))
  }
  m_vexx.CarryHands(change);
  const Vector movement = m_vexx.position - before;
  m_carried = m_carried + movement;
  if (!m_focus && !m_camera.Stands()) {
    m_camera.Carry(movement);
    m_last.eye = m_last.eye + movement;
    m_last.lookAt = m_last.lookAt + movement;
  }
  m_vexx.yaw += turned;
  m_last.yaw += turned;
}

void Play::TakeAlong(const Matrix& turn) {
  if (m_vexx.IsDying() || m_vexx.health <= 0)
    return;
  const Vector moved = Transform(turn, m_vexx.position) - m_vexx.position;
  m_vexx.position = m_vexx.position + moved;
  m_last.position = m_last.position + moved;
}

bool Play::Shove(const SolidWorld& world, const Vector& way) {
  const Vector before = m_vexx.position;
  const bool isStuck = m_vexx.Shove(world, way);
  const Vector moved = m_vexx.position - before;
  m_last.position = m_last.position + moved;
  if (Length(moved) > 0.0001f) // ManageCamera: a jolt from something that pushes him does not shake the picture
    m_camera.SoftLookAt();
  return isStuck;
}

void Play::Shock() {
  const Vexx::Action before = m_vexx.action;
  m_vexx.Shock();
  m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

bool Play::Ignite() {
  const Vexx::Action before = m_vexx.action;
  if (!m_vexx.Ignite())
    return false;
  m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
  return true;
}

void Play::HangAt(const Vector& place, Vexx::Grip grip) {
  const Vexx::Action before = m_vexx.action;
  m_vexx.HangAt(place, grip);
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Hold(bool isHeld) {
  if (isHeld && !m_isHeld)
    m_struggle = m_sinceTurn = 0;
  if (!isHeld && m_isHeld)
    m_vexx.Struggle(false);
  m_isHeld = isHeld;
}

void Play::HoldInHands(bool isHeld) {
  if (isHeld && !m_isInHands)
    m_struggle = m_sinceTurn = 0;
  m_isInHands = isHeld;
}

// ManageInhibitedState
void Play::Struggle(const VexxSettings& settings, const VexxControls& controls, float seconds) {
  constexpr float kRest = 0.3f;
  const Vector stick = {controls.right, controls.forward, 0};
  const bool isPushed = Length(stick) >= kRest;
  const bool hasTurned = isPushed && Dot(stick, m_stick) < 0;
  if (isPushed)
    m_stick = stick;
  if (!m_isHeld && !m_isInHands)
    return;
  m_sinceTurn += seconds;
  if (hasTurned) {
    m_struggle += settings.breakIncrease;
    m_sinceTurn = 0;
  } else if (m_sinceTurn > settings.breakDecreaseTime) {
    m_struggle = std::max(m_struggle - settings.breakDecrease, 0.0f);
    m_sinceTurn = 0;
  }
  const Vexx::Action before = m_vexx.action;
  if (m_isInHands) { // SumoGrabAdvance
    if (m_struggle <= settings.breakValue)
      return;
    m_breaksFree = true;
    m_isInHands = false;
    m_vexx.JumpHigh(settings);
  } else if (m_struggle > settings.breakValue) {
    m_breaksFree = true;
    m_isHeld = false;
    m_vexx.BreakFree();
  } else {
    m_vexx.Struggle(m_struggle > settings.struggleValue);
  }
  if (m_vexx.action != before)
    m_changesBetween.push_back({before, m_vexx.action, m_vexx.onGround});
}

void Play::Update(const VexxSettings& settings, const SolidWorld& world, const VexxControls& controls,
                  const FollowControls& camera, float seconds) {
  m_breaksFree = false;
  if (m_isFrozen) {
    m_timeScale = 0;
    m_changes = std::move(m_changesBetween);
    m_changesBetween.clear();
    return;
  }
  Struggle(settings, controls, seconds);
  // The original slows only him. Here the camera goes with his steps, and so only its turns by the stick are as fast as before.
  m_timeScale = m_isHeld ? settings.heldTime : 1;
  seconds *= m_timeScale;
  // The level moves after him, so this is from the frame before.
  m_vexx.carriedSpeed = m_seconds > 0 ? m_carried * (1 / m_seconds) : Vector{};
  m_carried = {};
  m_seconds = seconds;
  m_waiting += seconds;
  m_changes = std::move(m_changesBetween);
  m_changesBetween.clear();
  m_jump = m_jump || (controls.jump && May(Deed::Jump));
  m_attack = m_attack || (controls.attack && May(Deed::Attack));
  m_degreesRight += camera.degreesRight;
  m_degreesUp += camera.degreesUp;
  if (std::exchange(m_turnsBehind, false) && !m_look.IsOn() && !m_focus)
    m_camera.TurnBehind(m_vexx.yaw);
  while (m_waiting >= Vexx::kStep) {
    m_waiting -= Vexx::kStep;
    m_last = Now();
    VexxControls now = controls;
    now.jump = m_jump;
    now.attack = m_attack;
    now.crouchHeld = now.crouchHeld && May(Deed::Crouch);
    now.attackHeld = now.attackHeld && May(Deed::Attack);
    m_buttons.Apply(now);
    const Vexx::Action before = m_vexx.action;
    const Vector place = m_vexx.position;
    if (m_stays && m_vexx.IsUnderWater()) // links ask for the mode "underwater_idle" then
      now = {};
    if (m_look.IsOn() || m_isStopped)
      now = {};
    if (m_dropsIn && m_vexx.onGround) {
      m_dropsIn = false;
      m_vexx.Protect(false);
    } else if (m_dropsIn) {
      now = {};
      m_vexx.velocity[0] = m_vexx.velocity[2] = 0;
    }
    m_vexx.SetPush(m_pushAt ? m_pushAt(m_vexx.position) : RegionPush{});
    static const SolidWorld kNothing;
    if (m_performance)
      StepPerformance();
    else if (m_sits && !m_vexx.IsDying())
      m_vexx.Rest();
    else if (m_floats) {
      VexxSettings light = settings;
      light.gravity = 0;
      m_vexx.Step(light, m_passes ? kNothing : world, now, SteeringYaw());
    } else
      m_vexx.Step(settings, m_passes ? kNothing : world, now, SteeringYaw());
    if (m_stays && !m_vexx.IsDying()) {
      m_vexx.position = place;
      m_vexx.velocity = {};
    }
    const bool looked = m_look.IsOn();
    if (looked && (!m_vexx.CanLook() || m_focus || m_sceneYaw))
      m_look.Stop();
    LookAround::Turn turn;
    if (looked)
      turn = {std::clamp(controls.right + camera.turnRight, -1.0f, 1.0f), std::clamp(controls.forward + camera.turnUp, -1.0f, 1.0f), m_degreesRight, m_degreesUp};
    m_vexx.yaw = m_look.Step(world, m_vexx.position, m_vexx.yaw, turn,
                             {settings.lookPitchDown, settings.lookPitchRate, settings.lookYawMax, settings.lookYawRate});
    m_vexx.TurnsWhileLooking(m_look.IsOn() && m_look.TurnsBody());
    if (looked && !m_look.IsOn()) {
      m_vexx.EndLooking();
      m_camera.Start(m_vexx.CameraTarget(), m_vexx.yaw); // behind him
    }
    if (m_vexx.action != before)
      m_changes.push_back({before, m_vexx.action, m_vexx.onGround});
    if (m_vexx.IsUnderWater()) // UseUnderwaterSwimCam, and its end, take the place of what a link wanted
      m_camera.StayBehind(std::nullopt);
    const auto ahead = m_focus ? std::nullopt : m_vexx.IsUnderWater() ? std::optional(m_vexx.Ahead()) : m_camera.StaysBehind() ? std::optional(m_vexx.Forward()) : std::nullopt;
    constexpr float kBlast = -1.5f; // DesiredLookAtYCoordinateOffset
    m_camera.LookHigher(m_vexx.IsFlying() ? std::optional(0.0f) : m_vexx.action == Vexx::Action::GroundBlast ? std::optional(kBlast) : std::nullopt);
    if (m_vexx.IsFlying() && !m_focus && !m_camera.Stands()) // AddFollowAdditionalMovement: it rises and sinks with him
      m_camera.Carry({0, m_vexx.position[1] - place[1], 0});
    if (m_focus) {
      m_camera.Walks(false);
    } else { // RunningUphill and RunningDownhill
      const Vector flat = {m_vexx.velocity[0], 0, m_vexx.velocity[2]};
      const Vector ground = m_vexx.Ground();
      float slope = 0;
      if (m_vexx.onGround && Dot(flat, flat) > 0.01f && ground[1] > 0.1f) {
        const float climb = -Dot(ground, Direction(flat, {})) / ground[1];
        constexpr float kSteep = 0.70710678f; // of a slope of 45 degrees
        slope = climb / std::sqrt(1 + climb * climb) / kSteep;
      }
      m_camera.Walks(m_vexx.onGround, slope, m_vexx.position[1] - place[1], std::min(Length(flat) * settings.slowDownTime / settings.runSpeed, 1.0f));
    }
    m_camera.Step(world, m_focus.value_or(m_vexx.CameraTarget()), m_focus ? Vector{} : m_vexx.velocity, {camera.turnRight / m_timeScale, camera.turnUp / m_timeScale, m_degreesRight, m_degreesUp},
                  ahead, m_vexx.IsAtSurface() && !m_focus,
                  m_focus ? std::nullopt : m_vexx.PullUpEnds(), m_focus ? std::nullopt : m_vexx.ClimbedWall());
    m_jump = m_attack = false;
    m_degreesRight = m_degreesUp = 0;
    if (m_vexx.position[1] < m_lowest || m_vexx.hasDrowned || m_vexx.hasDied) {
      m_hasDied = !m_isOver;
      m_isOver = m_isLastLife;
      if (!m_isLastLife)
        Restart();
    }
  }
  if (std::exchange(m_isSeated, m_sits) && !m_sits)
    m_vexx.GetUpFromSeat();
  m_stays = m_sits = m_passes = m_floats = false;
}

Play::Moment Play::Now() const {
  Vector eye = m_camera.eye, lookAt = m_camera.lookAt;
  m_look.Blend(eye, lookAt);
  return {m_vexx.position + Vector{0, m_vexx.bob, 0}, eye, lookAt, m_vexx.yaw, m_vexx.lean, m_vexx.bank};
}

Play::Moment Play::Between() const {
  const Moment now = Now();
  const float amount = m_waiting / Vexx::kStep;
  const auto blend = [&](const Vector& from, const Vector& to) { return from + (to - from) * amount; };
  return {blend(m_last.position, now.position), blend(m_last.eye, now.eye), blend(m_last.lookAt, now.lookAt),
          m_last.yaw + std::remainder(now.yaw - m_last.yaw, 2 * 3.14159265f) * amount,
          m_last.lean + (now.lean - m_last.lean) * amount, m_last.bank + (now.bank - m_last.bank) * amount};
}

bool Play::IsCameraInside() const {
  constexpr float kTooClose = 0.7f;
  return Length(m_camera.eye - m_vexx.position) < kTooClose;
}

static Matrix PlaceModel(const Vector& position, float yaw, float lean, float bank, float size) {
  const float s = std::sin(yaw), c = std::cos(yaw);
  const auto& [x, y, z] = position;
  const float ls = std::sin(lean), lc = std::cos(lean);
  const float bs = std::sin(bank), bc = std::cos(bank);
  // He leans around the middle of his body, which is this much higher than the origin of the model. First to the side
  const Matrix leaning = {{{bc, -bs, 0, Vexx::kSole * bs},
                           {lc * bs, lc * bc, -ls, -Vexx::kSole * lc * bc},
                           {ls * bs, ls * bc, lc, -Vexx::kSole * ls * bc}}};
  const Matrix place = Multiply({{{c, 0, s, x}, {0, 1, 0, y}, {-s, 0, c, z}}}, leaning);
  const float up = Vexx::kSole * (1 - size);
  return size == 1 ? place : Multiply(place, {{{size, 0, 0, 0}, {0, size, 0, up}, {0, 0, size, 0}}});
}

Matrix Play::Place() const {
  const Moment moment = Between();
  return PlaceModel(moment.position, moment.yaw, moment.lean, moment.bank, m_vexx.Size());
}

Matrix PlaceOf(const Vexx& vexx) { return PlaceModel(vexx.position + Vector{0, vexx.bob, 0}, vexx.yaw, vexx.lean, vexx.bank, vexx.Size()); }

Matrix Play::View() const {
  const Moment moment = Between();
  return LookFrom(moment.eye, moment.lookAt);
}

} // namespace vexxed
