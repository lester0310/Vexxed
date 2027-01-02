#include "camera_shots.hpp"

#include "game/camera_spring.hpp"

#include "files/tree_archive.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace vexxed {
namespace {

using namespace vector_math;

constexpr float kPi = 3.14159265f, kRadians = kPi / 180, kStep = 1 / 60.0f;

double Read(const LinkedLevel::Object& object, const char* name, double other) {
  for (const auto* settings : {&object.camera, &object.type->camera})
    if (*settings)
      if (const TextPart* part = (*settings)->Find(name); part && !part->numbers.empty() && std::isfinite(part->Number()))
        return std::clamp(part->Number(), -1e6, 1e6);
  return other;
}

float WidthToHeight(float degrees) { return 2 * std::atan(std::tan(degrees / 2 * kRadians) * 0.75f) / kRadians; }

// CFreeFollowCameraBehavior::HandleCollisionToActor / CBlendedCamera::DoNextPosition: slide along blocking walls.
Vector SlideCamera(const SolidWorld& world, const Vector& from, const Vector& move, float radius) {
  const auto hit = world.FindHit(from, move, radius);
  if (!hit)
    return from + move;
  const Vector contact = from + move * hit->fraction + hit->surface * 0.002f;
  const Vector remaining = move * (1 - hit->fraction);
  const Vector slide = remaining - hit->surface * Dot(remaining, hit->surface);
  if (Dot(slide, move) < 0 || Length(slide) < 1e-4f)
    return from + move * hit->fraction;
  const auto nextHit = world.FindHit(contact, slide, radius);
  return contact + slide * (nextHit ? nextHit->fraction : 1.0f);
}

} // namespace

const float CameraShots::kUsualWidth = 2 * std::atan(std::tan(30 * kRadians) / 0.75f) / kRadians;

void EasedValue::Go(float to, float seconds) {
  m_from = Get();
  m_to = to;
  m_duration = std::max(seconds, 0.0f);
  m_time = 0;
}

float EasedValue::Get() const {
  return m_time >= m_duration ? m_to : m_from + (m_to - m_from) * (1 - std::cos(m_time / m_duration * kPi)) / 2;
}

Matrix CameraShots::Shot::View() const {
  const Vector back = Direction(eye - lookAt, {0, 0, 1});
  const Vector side = Direction(Cross({0, 1, 0}, back), {1, 0, 0}), above = Cross(back, side);
  const float s = std::sin(roll * kRadians), c = std::cos(roll * kRadians);
  const Vector rows[] = {side * c + above * s, above * c - side * s, back};
  Matrix view;
  for (std::size_t i = 0; i < 3; ++i)
    view[i] = {rows[i][0], rows[i][1], rows[i][2], -Dot(rows[i], eye)};
  return view;
}

CameraShots::CameraShots(const LinkedLevel& level) {
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const auto& object = level.objects[i];
    if (!object.type->camera)
      continue;
    Attractor one{i};
    one.strongest = std::clamp(static_cast<float>(Read(object, "maxstrength", 1)), 0.0f, 1.0f);
    one.toStrongest = static_cast<float>(Read(object, "timetoreachmaxstrength", 0));
    one.toOff = static_cast<float>(Read(object, "timetoturnoff", 0));
    one.pullsTarget = Read(object, "affectstarget", 0) != 0;
    one.isCinematic = Read(object, "cinematicpriority", 0) != 0;
    one.holdsPlayer = Read(object, "preventusercameracontrol", 1) != 0;
    one.backAfter = static_cast<float>(Read(object, "turnbackoncountdown", 0));
    const float fromVexx = static_cast<float>(Read(object, "playercamerahorzoffset", 0)), overVexx = static_cast<float>(Read(object, "playercameravertoffset", 0));
    if (one.pullsTarget && fromVexx > 0 && overVexx > 0 && !SameName(object.type->code, "CameraVector")) {
      one.fromVexx = fromVexx;
      one.overVexx = overVexx;
    }
    if ((one.isCircle = SameName(object.type->code, "CameraCircle"))) {
      one.radius = object.scale[0] / 2;
      one.above = static_cast<float>(Read(object, "playerverticaldifference", 0));
      one.staysLevel = Read(object, "cameraylocked", 0) != 0;
      one.mostBeside = static_cast<float>(Read(object, "maxyawdifference", 0));
      one.behind = static_cast<float>(Read(object, "additionalradius", 0));
      one.leastRadius = static_cast<float>(Read(object, "minimumradius", 0));
    }
    if (SameName(object.type->code, "CameraPath")) {
      constexpr int kOwnWay = 0, kFollows = 2;
      const int behavior = static_cast<int>(Read(object, "behavior", 0));
      if (behavior != kOwnWay && behavior != kFollows)
        continue;
      one.slides = behavior == kFollows;
      if (const LevelPath* path = level.FindPath(one.slides ? object.slide.pathId : object.pathId)) {
        one.path = one.slides ? path->ByDistance() : path->WithLengthOne();
        if (one.slides)
          one.along = one.path->ArriveTime(path->IsAbsolute() ? path->ClosestPoint(object.position) : 0);
      }
    }
    if (SameName(object.type->code, "CameraVector")) {
      one.offset = Transform(object.place, {0, 0, -1}) - Transform(object.place, {});
      one.hitsWalls = Read(object, "camcollisionwhileactive", 0) != 0;
      one.pullsTarget = false; // as in the original, also with the setting
    }
    m_attractors.push_back(std::move(one));
  }
}

void CameraShots::Handle(const LinkEvent& event) {
  constexpr std::uint32_t kWidth = 0x10, kRoll = 0x80, kUpright = 0x100;
  const auto read = [&](std::string_view name, double other) {
    const double value = event.parameters.Number(name, other);
    return std::isfinite(value) ? static_cast<float>(std::clamp(value, -1e4, 1e4)) : 0.0f;
  };
  const std::uint32_t actions = event.parameters.Bits("do");
  if ((actions & kWidth) != 0) {
    const float width = read("tfv", -1); // the default of the original: the usual angle
    m_width.Go(width == -1 ? kUsualWidth : std::clamp(width, 1.0f, 179.0f), read("fvct", 1));
  }
  if ((actions & kUpright) != 0) {
    m_roll.Go(0, 0);
  } else if ((actions & kRoll) != 0) {
    const float now = std::remainder(m_roll.Get(), 360.0f), angle = read("rdt", 0);
    m_roll.Go(now, 0);
    m_roll.Go(event.parameters.Integer("rdr") == 0 ? now - angle : now + angle, read("rtm", 0));
  }
}

bool CameraShots::IsActive() const {
  return std::any_of(m_attractors.begin(), m_attractors.end(), [](const Attractor& one) { return one.holdsPlayer && (one.strength.Get() > 0 || one.isOn); });
}

// GetNextPosition: each point moves the middle of all towards itself. Stronger kinds of points make the others weaker.
Vector CameraShots::Blend(bool ofTarget, const Vector& usual, bool countsUsual) const {
  std::vector<Pull> pulls;
  if (countsUsual)
    pulls.push_back({usual, 1, 0});
  for (const Attractor& one : m_attractors)
    if (one.pullsTarget == ofTarget && one.strength.Get() > 0) {
      const float strength = one.strength.Get();
      const int priority = one.offset ? 1 : (ofTarget ? 1 : 2) + (one.isCinematic ? 1 : 0);
      pulls.push_back({one.place, strength, priority});
    } else if (!ofTarget && one.behindVexx && one.strength.Get() > 0) {
      pulls.push_back({*one.behindVexx, one.strength.Get(), one.isCinematic ? 2 : 1});
    }
  std::array<float, 3> left{1, 1, 1}; // of the weaker kinds
  for (const Pull& pull : pulls)
    for (int weaker = 0; weaker < pull.priority; ++weaker)
      if (float& rest = left[static_cast<std::size_t>(weaker)]; ofTarget) // CBlendedCamera: the product for the look,
        rest *= 1 - pull.weight;
      else // and for the place the smallest. Not the last one: a camera that just fades in must not give the others back.
        rest = std::min(rest, 1 - pull.weight);
  for (Pull& pull : pulls)
    if (static_cast<std::size_t>(pull.priority) < left.size())
      pull.weight *= left[static_cast<std::size_t>(pull.priority)];
  std::erase_if(pulls, [](const Pull& pull) { return pull.weight <= 0; });
  if (pulls.empty())
    return usual;
  Vector middle{};
  for (const Pull& pull : pulls)
    middle = middle + pull.point * (1 / static_cast<float>(pulls.size()));
  Vector result = middle;
  for (const Pull& pull : pulls)
    result = result + (pull.point - middle) * pull.weight;
  return result;
}

// CCameraPathBehavior::UpdateFOLLOW_ACTOR, and AdvanceMovementAlongSlidingPath in PathFollower.cpp: only the speed along the path counts.
void CameraShots::Slide(Attractor& one, float seconds, const Vector& lookAt) {
  constexpr float kNear = 4, kFar = 6, kBackwards = -7.5f, kFastest = 10; // metres, and metres per second
  constexpr float kShort = 0.05f;
  const LevelPath& path = *one.path;
  const Vector now = path.Position(one.along), to = {lookAt[0] - now[0], 0, lookAt[2] - now[2]};
  const float distance = Length(to);
  const float speed = distance < kNear ? kBackwards : std::min((distance - kNear) / (kFar - kNear), 1.0f) * kFastest;
  const Vector along = Direction(path.Position(path.Wrap(one.along + kShort)) - path.Position(path.Wrap(one.along - kShort)), {});
  one.along = path.Wrap(one.along + Dot(Direction(to, {}), along) * speed * seconds);
}

// CCameraBehavior::SuggestedPosition: on the line from the object through Vexx, and above it
Vector CameraShots::BehindVexx(const Attractor& one, const Surroundings& around) {
  constexpr float kRadius = 0.1f;
  const Vector away = Direction(around.followed - one.place, {0, 0, 1});
  const Vector above = Direction(Cross(Cross(away, {0, 1, 0}), away), {0, 1, 0});
  Vector way = away * one.fromVexx + above * one.overVexx;
  if (around.world)
    if (const auto wall = around.world->FindHit(around.followed, way, kRadius))
      way = way * wall->fraction;
  return around.followed + way;
}

// CCameraCircleBehavior::CalculateCurrentPosition. `seconds`: 0 when it begins: then it is where the camera has been
void CameraShots::Circle(Attractor& one, float seconds, const LevelLinks& links, const Shot& usual, const Vector& followed) const {
  constexpr float kFastest = 90, kSlowFrom = 15; // degrees per second; degrees
  constexpr float kMostAside = 30, kNearRing = 5; // degrees; from here on the camera goes aside
  const Vector& middle = links.Get(one.object).position;
  const Vector toTarget = (m_hasTarget ? m_target : usual.lookAt) - middle;
  const auto angleOf = [&](const Vector& point) { return std::atan2(point[0] - middle[0], point[2] - middle[2]) / kRadians; };
  // Radius: the circle grows, so that the camera is always behind him
  const float radius = one.behind > 0 ? std::max(Length(toTarget) + one.behind, one.leastRadius) : one.radius;
  // MinYawOffset: if he is as far from the middle as the camera, it must not stand where he is
  float aside = 0;
  if (const float margin = std::min(kNearRing, one.behind); margin > 0) {
    const float part = std::clamp(1 - std::fabs(radius - std::hypot(toTarget[0], toTarget[2])) / margin, 0.0f, 1.0f);
    aside = std::min(kMostAside, one.mostBeside / kRadians) * part * part; // in the original, too, the setting counts as radians here
  }
  if (seconds <= 0)
    one.angle = angleOf(m_hasEye ? m_eye : usual.eye);
  const float beside = std::remainder(angleOf(followed) - one.angle, 360.0f), size = std::fabs(beside);
  const float wanted = size > one.mostBeside ? one.mostBeside : std::max(size, aside);
  const float way = beside - std::copysign(wanted, beside), left = std::fabs(way);
  const float speed = left < kSlowFrom ? kFastest * (1 - std::cos(left / kSlowFrom * kPi)) / 2 : kFastest;
  one.angle += one.isCinematic ? way : std::copysign(std::min(speed * seconds, left), way);
  const float angle = one.angle * kRadians;
  one.place = {middle[0] + std::sin(angle) * radius, one.staysLevel ? middle[1] : followed[1] + one.above, middle[2] + std::cos(angle) * radius};
}

// DoNextPosition: like something heavy on a spring, sliding along walls when collision is active.
void CameraShots::StepEye(const Vector& wanted, const SolidWorld* world, bool collides) {
  constexpr float kRadius = 0.15f;
  m_speed = m_speed + ((wanted - m_eye) * kCameraStiffness - m_speed * kCameraDamping) * kStep;
  const Vector move = m_speed * kStep;
  if (collides && world)
    m_eye = SlideCamera(*world, m_eye, move, kRadius);
  else
    m_eye = m_eye + move;
}

// DoNextLookAtPosition and AverageRecentLookAtMovements: optional soft blend, then average of last three steps.
void CameraShots::StepTarget(const Vector& wanted) {
  constexpr float kFullSpeed = 3;
  Vector point = wanted;
  if (m_softLookAtTime > 0) {
    point = m_target + (point - m_target) * 0.07f;
    m_softLookAtTime = std::max(m_softLookAtTime - kStep, 0.0f);
  }
  const Vector way = point - m_target;
  const float part = std::clamp(Length(point - m_lastWanted) / kStep / kFullSpeed, 0.25f, 1.0f);
  Vector step = (m_steps[0] + m_steps[1] + m_steps[2] + way) * (part / 4);
  if (Length(step) > Length(way))
    step = way;
  m_steps[m_step++ % m_steps.size()] = step;
  m_target = {m_target[0] + step[0], point[1], m_target[2] + step[2]};
  m_lastWanted = point;
}

void CameraShots::SetPlayerTurns(bool turns) {
  m_playerTurned = m_playerTurns;
  m_playerTurns = turns;
}

// TurnOn, and CameraBehaviorTurnOff
void CameraShots::Switch(Attractor& one, bool isOn, bool& cutsEye, bool& cutsTarget) {
  if (one.isOn == isOn)
    return;
  one.isOn = isOn;
  const float time = isOn ? one.toStrongest : one.toOff;
  one.strength.Go(isOn ? one.strongest : 0, time);
  if (isOn ? time <= 0 : time < 0)
    (one.pullsTarget ? cutsTarget : cutsEye) = true;
  if (!isOn && time >= 0 && (!one.pullsTarget || one.fromVexx > 0) && m_hasEye)
    m_end = m_eye;
}

std::optional<CameraShots::Shot> CameraShots::Update(float seconds, const LevelLinks& links, const Shot& usual, const Surroundings& around) {
  constexpr float kNear = 0.05f; // from here on it is the usual camera again
  m_roll.Update(seconds);
  m_width.Update(seconds);
  bool cutsEye = false, cutsTarget = false;
  for (Attractor& one : m_attractors) {
    one.strength.Update(seconds);
    const LevelLinks::State& state = links.Get(one.object);
    const bool wants = state.isOn && !state.isRemoved, wasOn = one.isOn;
    // PutOnStandby, HandleUserControlEnds and UpdateStandbyState
    if (std::exchange(one.wasOn, wants) != wants) {
      one.waits = false;
      one.back = 0;
      Switch(one, wants, cutsEye, cutsTarget);
    } else if (m_playerTurns && !m_playerTurned && one.isOn) {
      one.waits = one.backAfter > 0;
      Switch(one, false, cutsEye, cutsTarget);
    } else if (!m_playerTurns && m_playerTurned && (one.waits || one.back > 0)) {
      one.waits = false;
      one.back = one.backAfter;
    } else if (one.back > 0 && (one.back -= seconds) <= 0) {
      Switch(one, true, cutsEye, cutsTarget);
    }
    if (one.offset) {
      one.place = around.followed + *one.offset;
      if (one.hitsWalls && one.isOn && around.world) {
        constexpr float kRadius = 0.15f;
        one.place = SlideCamera(*around.world, around.followed, *one.offset, kRadius);
      }
    } else if (one.slides && one.path) {
      if (one.isOn || one.strength.Get() > 0)
        Slide(one, seconds, m_hasTarget ? m_target : usual.lookAt);
      one.place = one.path->Position(one.along);
    } else if (!one.isCircle) {
      one.place = one.path ? one.path->Position(state.told) : state.position;
    } else if (one.isOn || one.strength.Get() > 0) {
      Circle(one, one.isOn && !wasOn ? 0 : seconds, links, usual, around.followed);
    }
    if (one.fromVexx > 0)
      one.behindVexx = around.hasFocus ? std::optional(BehindVexx(one, around)) : std::nullopt; // ShouldGenerateSuggestedPosition
  }
  const auto pulls = [&](bool ofTarget) {
    return std::any_of(m_attractors.begin(), m_attractors.end(), [&](const Attractor& one) { return (one.pullsTarget == ofTarget || (!ofTarget && one.behindVexx)) && one.strength.Get() > 0; });
  };
  const bool pullsEye = pulls(false), pullsTarget = pulls(true);
  if (pullsEye && !m_hasEye) {
    m_eye = usual.eye;
    m_speed = {};
  }
  if (pullsTarget && !m_hasTarget) {
    m_target = m_lastWanted = usual.lookAt;
    m_steps = {};
  }
  m_hasEye = m_hasEye || pullsEye;
  m_hasTarget = m_hasTarget || pullsTarget;

  // CFreeFollowCameraBehavior::Update: a camera that stands adds no place of its own. One point alone then has the camera at once, however
  // slowly its strength grows.
  const Vector eye = Blend(false, usual.eye, !around.stands), target = Blend(true, usual.lookAt, true);
  // CCameraCircleBehavior::Update: a circle of a scene sets the flag 8 in every frame, and CBlendedCamera then puts the camera
  // where it belongs, without the spring. Other cameras of scenes keep the spring.
  cutsEye = cutsEye || std::any_of(m_attractors.begin(), m_attractors.end(), [](const Attractor& one) { return one.isCircle && one.isCinematic && one.strength.Get() > 0; });
  if (cutsEye) {
    m_eye = eye;
    m_speed = {};
  }
  if (cutsTarget) {
    m_target = m_lastWanted = target;
    m_steps = {};
  }
  const bool eyeCollides = std::any_of(m_attractors.begin(), m_attractors.end(), [](const Attractor& one) { return one.hitsWalls && one.isOn; });
  for (m_waiting = std::min(m_waiting + seconds, 0.25f); m_waiting >= kStep; m_waiting -= kStep) {
    if (!cutsEye)
      StepEye(eye, around.world, eyeCollides);
    if (!cutsTarget)
      StepTarget(target);
  }
  m_hasEye = m_hasEye && (pullsEye || Length(m_eye - usual.eye) > kNear);
  m_hasTarget = m_hasTarget && (pullsTarget || Length(m_target - usual.lookAt) > kNear);

  Shot shot{m_hasEye ? m_eye : usual.eye, m_hasTarget ? m_target : usual.lookAt, m_roll.Get(), usual.fieldOfView};
  const float width = m_width.Get();
  if (std::fabs(width - kUsualWidth) > 0.01f)
    shot.fieldOfView = WidthToHeight(width);
  if (!m_hasEye && !m_hasTarget && std::fabs(shot.roll) < 0.01f && shot.fieldOfView == usual.fieldOfView)
    return std::nullopt;
  return shot;
}

} // namespace vexxed
