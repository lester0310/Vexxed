// How the objects of a level move: along paths, driven by other objects, fixed to them, or once to a place.
#include "level_links.hpp"

#include "collision/solid_world.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <utility>

namespace vexxed {
namespace {

using namespace vector_math;
using namespace output_channel;

constexpr Vector kFullSize{1, 1, 1};

Vector ColumnOf(const Matrix& m, std::size_t i) { return Direction({m[0][i], m[1][i], m[2][i]}, {}); }
Matrix TurnOf(const Vector& degrees) { return PlaceObject({}, degrees, kFullSize); }
Matrix Opposite(const Matrix& turn) {
  Matrix out = kNoChange;
  for (std::size_t i = 0; i < 3; ++i)
    for (std::size_t j = 0; j < 3; ++j)
      out[i][j] = turn[j][i];
  return out;
}

bool IsIn(int channel, int first) { return channel >= first && channel < first + 3; }
std::size_t AxisOf(int channel, int first) { return static_cast<std::size_t>(channel - first); }

// ClampAngle in machine_connection.cpp, in degrees
float ClampAngle(float angle, float low, float high) {
  if (low >= high)
    return angle;
  const float positive = angle - std::floor(angle / 360) * 360;
  if (low >= 0)
    return std::clamp(positive, low, high);
  if (high <= 0)
    return std::clamp(positive == 0 ? 0 : positive - 360, low, high);
  const float first = std::remainder(low, 360.0f), last = std::remainder(high, 360.0f);
  return first <= last ? std::clamp(std::remainder(angle, 360.0f), first, last) : angle;
}

// Objects look towards smaller z.
float HeadingTo(const Vector& from, const Vector& to) { return std::atan2(to[0] - from[0], to[2] - from[2]) * (180 / 3.14159265f) - 180; }

float ReadFloat(const LinkParameters& parameters, std::string_view name) {
  const double value = parameters.Number(name);
  return std::isfinite(value) && std::fabs(value) < 1e6 ? static_cast<float>(value) : 0;
}

} // namespace

// Returns true if it is one of the events of this file.
bool LevelLinks::Handles(std::size_t self, const LinkEvent& event, std::size_t target, std::uint32_t other) {
  switch (event.kind) {
    case EventKind::Path:
      if (target != m_vexx.object)
        ChangePath(target, event.parameters);
      return true;
    case EventKind::ConnectChannel:
    case EventKind::DisconnectChannel:
    case EventKind::MachineConnect:
    case EventKind::Move:
    case EventKind::Turn:
    case EventKind::Velocity:
      break;
    default:
      return false;
  }
  if (event.kind == EventKind::MachineConnect && event.parameters.Integer("a") == 1) {
    Detach(target);
    return true;
  }
  const std::size_t source = FindSource(self, event, target, other);
  if (source == kNone)
    return true;
  if (event.kind == EventKind::Move || event.kind == EventKind::Turn)
    StartMotion(self, event, source, target);
  else if (event.kind == EventKind::Velocity)
    StartFlight(self, event, source, target);
  else if (event.kind == EventKind::MachineConnect && target == m_vexx.object && event.parameters.Integer("a") == 4) {
    Attach(source, target, event.parameters); // the source to him
  } else if (event.kind == EventKind::MachineConnect && target == m_vexx.object && source != target && !m_level.objects[source].type->creature) {
    Attach(source, target, event.parameters); // he sits on it. What creatures hold or swallow, their own code moves
  } else if (m_objects[source].state.isRemoved || (source == m_vexx.object && event.kind == EventKind::MachineConnect) ||
             (target == m_vexx.object && event.kind == EventKind::MachineConnect))
    return true;
  else if (event.kind == EventKind::ConnectChannel)
    Connect(source, target, event.parameters);
  else if (event.kind == EventKind::DisconnectChannel)
    Disconnect(source, target, event.parameters);
  else
    Attach(source, target, event.parameters);
  return true;
}

std::vector<std::size_t> LevelLinks::FindTargets(LinkTarget target, std::uint32_t id, const std::string& name, std::size_t self,
                                                 std::uint32_t other) const {
  const auto one = [](std::size_t object) { return object == kNone ? std::vector<std::size_t>() : std::vector{object}; };
  const auto named = [&] {
    const auto found = id == 0 ? m_byId.end() : m_byId.find(id);
    return id == 0 ? self : found == m_byId.end() ? kNone : found->second;
  };
  switch (target) {
    case LinkTarget::Object:
      return one(named());
    case LinkTarget::FingerOfThis:
      return one(m_objects[self].finger);
    case LinkTarget::FingerOfObject:
      return one(named() == kNone ? kNone : m_objects[named()].finger);
    case LinkTarget::LevelFinger1:
    case LinkTarget::LevelFinger2:
    case LinkTarget::LevelFinger3:
    case LinkTarget::LevelFinger4:
    case LinkTarget::LevelFinger5:
      return one(m_fingers[static_cast<std::size_t>(target) - static_cast<std::size_t>(LinkTarget::LevelFinger1)]);
    case LinkTarget::FingerChain: {
      std::vector<std::size_t> chain;
      for (std::size_t next = named(); next != kNone && std::find(chain.begin(), chain.end(), next) == chain.end(); next = m_objects[next].finger)
        chain.push_back(next);
      return chain;
    }
    case LinkTarget::Other: // a cause without another object, such as Time, means the object itself
      return {other == 0 ? self : static_cast<std::size_t>(other - 1)};
    case LinkTarget::Player:
      return m_vexx.object == kNone ? std::vector<std::size_t>() : std::vector{m_vexx.object};
    case LinkTarget::Deity:
      return {0};
    case LinkTarget::DrivingThis:
      return one(m_objects[self].fixed.to);
    case LinkTarget::DrivenByThis:
      return m_objects[self].carried.empty() ? std::vector<std::size_t>() : std::vector{m_objects[self].carried[0]};
    case LinkTarget::DrivingObject:
      return one(named() == kNone ? kNone : m_objects[named()].fixed.to);
    case LinkTarget::DrivenByObject: {
      const std::size_t owner = named();
      return owner == kNone || m_objects[owner].carried.empty() ? std::vector<std::size_t>() : std::vector{m_objects[owner].carried[0]};
    }
    case LinkTarget::SpawnedByThis:
      return one(m_objects[self].spawned);
    case LinkTarget::SpawnedByObject:
      return one(named() == kNone ? kNone : m_objects[named()].spawned);
    case LinkTarget::Focus:
      return one(m_focus);
    case LinkTarget::PreviousFocus:
      return one(m_previousFocus);
    case LinkTarget::Named: {
      auto found = m_level.FindTargets(target, id, name, self);
      for (const std::size_t spare : m_spares)
        if (!name.empty() && !m_objects[spare].state.isRemoved && SameName(m_objects[spare].givenName, name))
          found.push_back(spare);
      return found;
    }
    default:
      return {};
  }
}

std::size_t LevelLinks::FindSource(std::size_t self, const LinkEvent& event, std::size_t target, std::uint32_t other) const {
  LinkTarget kind = event.source;
  if (kind == LinkTarget::FingerOfObject) {
    self = target;
    kind = LinkTarget::FingerOfThis;
  } else if (kind == LinkTarget::SpawnedByObject) {
    self = target;
    kind = LinkTarget::SpawnedByThis;
  } else if (kind == LinkTarget::DrivingObject) {
    self = target;
    kind = LinkTarget::DrivingThis;
  } else if (kind == LinkTarget::DrivenByObject) {
    self = target;
    kind = LinkTarget::DrivenByThis;
  }
  const auto found = FindTargets(kind, 0, "", self, other);
  return found.empty() ? kNone : found[0];
}

// -- Paths -----------------------------------------------------------------------------------------------------------------

void LevelLinks::StartPath(std::size_t object, const LevelPath& path) {
  Object& one = m_objects[object];
  one.follower.Start(path, one.state.position);
  PlaceOnPath(object);
  Work(object);
}

void LevelLinks::PlaceOnPath(std::size_t object) {
  Object& one = m_objects[object];
  one.state.position = one.follower.Position();
  if (const Platform* platform = PlatformOf(object))
    one.state.position[1] -= platform->sinker.Depth();
  if (one.follower.Path()->Turns())
    one.state.degrees = DegreesOf(one.follower.Turn());
  SetPlace(object);
}

// CLinkEventToChangePath::Apply
void LevelLinks::ChangePath(std::size_t object, const LinkParameters& parameters) {
  std::uint32_t actions = parameters.Bits("do");
  PathFollower& follower = m_objects[object].follower;
  if ((actions & PathFollower::kChangePath) != 0) {
    if (const LevelPath* path = m_level.FindPath(parameters.Text("new")))
      StartPath(object, *path);
    actions &= ~static_cast<std::uint32_t>(PathFollower::kChangePath | PathFollower::kLeavePath);
  }
  if (!follower.Path())
    return;
  const int node = parameters.Integer("node"); // from 1; -1 is the last one
  std::optional<std::size_t> point;
  if (node != 0)
    point = node < 0 ? follower.Path()->Points().size() - 1 : static_cast<std::size_t>(node - 1);
  follower.Do(actions, point);
  Work(object);
}

void LevelLinks::AdvancePath(std::size_t object, float seconds) {
  Object& one = m_objects[object];
  if (!one.state.isOn || one.state.heldFor != 0 || !one.follower.IsMoving())
    return;
  const LevelPath& path = *one.follower.Path();
  const PathFollower::Reached reached = one.follower.Advance(seconds);
  PlaceOnPath(object);
  const auto handle = [&](CauseKind kind, std::optional<std::size_t> point) {
    if (!point)
      return;
    LinkTrigger trigger;
    trigger.kind = kind;
    trigger.number = static_cast<int>(*point) + 1;
    trigger.value = static_cast<int>(path.Points().size());
    trigger.name = path.Name();
    Handle(object, trigger);
  };
  handle(CauseKind::PathDepart, reached.departed);
  handle(CauseKind::PathArrive, reached.arrived);
}

// -- Channels that drive others --------------------------------------------------------------------------------------------

void LevelLinks::Connect(std::size_t source, std::size_t target, const LinkParameters& parameters) {
  const State& state = m_objects[source].state;
  Drive drive{target, MachineFormula(parameters), state.position, state.degrees, m_objects[target].state.position};
  const int channel = drive.formula.TargetChannel();
  const bool canSpeed = target == m_vexx.object || m_level.objects[target].isSpare || m_level.objects[target].type->flyRadius > 0 || m_objects[target].slidePath.has_value();
  const bool isKnown = ((IsIn(channel, kSpeedX) || IsIn(channel, kLocalSpeedX)) && canSpeed) || (channel >= kX && channel <= kAnimationSpeed) || channel == kOpacity ||
                       (channel >= kVolume && channel <= kSpeed) || channel == kFractionOfDay || IsIn(channel, kMoveX) || (target == m_vexx.object && channel == kHealth) ||
                       LevelFog::IsChannel(channel) || (LevelLight::IsChannel(channel) && LightOf(target)) || LevelTuning::IsChannel(channel);
  if (!isKnown || !ReadInput(source, drive, drive.formula.FirstChannel()) || !ReadInput(source, drive, drive.formula.SecondChannel()))
    return; // not supported
  m_objects[source].drives.push_back(std::move(drive));
  Work(source);
}

// CLinkEventToDisconnectChannels::Apply
void LevelLinks::Disconnect(std::size_t source, std::size_t target, const LinkParameters& parameters) {
  constexpr std::uint32_t kFromSource = 1, kFromTarget = 2, kAllToTarget = 4, kAllFromTarget = 8;
  const int channel = parameters.Integer("ch");
  std::uint32_t which = parameters.Bits("co");
  which = which == 0 ? kAllToTarget : which;
  const auto remove = [&](std::size_t from, std::size_t to) { // kNone: to all
    std::erase_if(m_objects[from].drives, [&](const Drive& drive) {
      return (to == kNone || drive.target == to) && (channel == 0 || drive.formula.TargetChannel() == channel);
    });
  };
  if ((which & kFromSource) != 0)
    remove(source, target);
  if ((which & kFromTarget) != 0)
    remove(target, source);
  if ((which & kAllToTarget) != 0)
    for (std::size_t i = 0; i < m_objects.size(); ++i)
      remove(i, target);
  if ((which & kAllFromTarget) != 0)
    remove(target, kNone);
}

// CMachinePartFormula::ChannelValue. Positions and angles are measured from those that `drive` keeps.
std::optional<MachineFormula::Input> LevelLinks::ReadInput(std::size_t object, const Drive& drive, int channel) const {
  constexpr int kInX = 2, kInLocalX = 5, kInAngleX = 8, kInPhase = 21, kInSignedAngleX = 54;
  const State& state = m_objects[object].state;
  const bool isChange = !drive.formula.Sets();
  const Vector way = state.position - drive.position;
  if (IsIn(channel, kInX))
    return MachineFormula::Input{way[AxisOf(channel, kInX)], isChange};
  if (IsIn(channel, kInLocalX))
    return MachineFormula::Input{Dot(way, ColumnOf(state.place, AxisOf(channel, kInLocalX))), isChange};
  for (const int first : {kInAngleX, kInSignedAngleX})
    if (IsIn(channel, first)) {
      const std::size_t axis = AxisOf(channel, first);
      return MachineFormula::Input{std::remainder(state.degrees[axis] - drive.degrees[axis], 360.0f), isChange};
    }
  if (channel == kInPhase)
    return MachineFormula::Input{drive.formula.Phase()};
  if (const auto value = ReadChannel(object, channel))
    return MachineFormula::Input{*value};
  return std::nullopt;
}

// CMachinePartFormula::ApplyValue
void LevelLinks::WriteOutput(const Drive& drive, float value) {
  const std::size_t object = drive.target;
  const MachineFormula& formula = drive.formula;
  const bool sets = formula.Sets();
  const Vector& start = m_level.objects[object].position;
  State& state = m_objects[object].state;
  int channel = formula.TargetChannel();
  if (IsIn(channel, kMoveX))
    channel += kX - kMoveX;

  if (IsIn(channel, kX)) {
    const std::size_t axis = AxisOf(channel, kX);
    float& position = state.position[axis];
    position = sets ? drive.targetPosition[axis] + formula.Limit(value) : start[axis] + formula.Limit(position - start[axis] + value);
  } else if (IsIn(channel, kLocalX)) {
    const Vector axis = ColumnOf(state.place, AxisOf(channel, kLocalX));
    const float along = Dot(state.position - (sets ? drive.targetPosition : start), axis);
    state.position = state.position + axis * (formula.Limit(sets ? value : along + value) - along);
  } else if (IsIn(channel, kAngleX)) {
    float& angle = state.degrees[AxisOf(channel, kAngleX)];
    angle = std::remainder(ClampAngle(sets ? value : angle + value, formula.Low(), formula.High()), 360.0f);
  } else {
    const float now = GetChannel(object, channel), next = formula.Limit(sets ? value : now + value);
    if (next != now)
      SetChannel(object, channel, next);
    return;
  }
  SetPlace(object);
}

// CActor::DriveMachineParts and ConstrainByFormulaConnection
void LevelLinks::AdvanceDrives(std::size_t object, float seconds) {
  Object& one = m_objects[object];
  const auto random = [this] { return Random(0, 1); };
  std::erase_if(one.drives, [&](Drive& drive) {
    const State& target = m_objects[drive.target].state;
    if (target.isRemoved)
      return true;
    drive.formula.Advance(seconds);
    const auto first = ReadInput(object, drive, drive.formula.FirstChannel()), second = ReadInput(object, drive, drive.formula.SecondChannel());
    if (first && second)
      WriteOutput(drive, drive.formula.Value(*first, *second, seconds, random));
    if (!drive.formula.Sets()) {
      drive.position = one.state.position;
      drive.degrees = one.state.degrees;
    }
    return drive.formula.IsOver();
  });
}

// -- Objects that are fixed to others --------------------------------------------------------------------------------------

// CLinkEventToAttach::Apply and CMachineConnection::ConnectMachineParts
void LevelLinks::Attach(std::size_t source, std::size_t target, const LinkParameters& parameters) {
  constexpr int kOtherWayRound = 4;
  const int action = parameters.Integer("a"), type = parameters.Integer("type"); // of ConnectionType, without kChannel
  if (action == kOtherWayRound)
    std::swap(source, target);
  else if (action != 0)
    return;
  const auto find = [&](std::size_t object, const std::string& name) {
    const auto& points = m_level.objects[object].type->hotPoints;
    const auto found = std::find_if(points.begin(), points.end(), [&](const auto& point) { return SameName(point.name, name); });
    return name.empty() || found == points.end() ? -1 : static_cast<int>(found - points.begin());
  };
  constexpr int kWheelToRod = 3, kRodToPiston = 5;
  if (type >= kWheelToRod && type <= kRodToPiston)
    return AddRod(source, target, find(source, parameters.Text("shp")), find(target, parameters.Text("thp")), type);
  if (type > 1)
    return;
  Object &from = m_objects[source], &to = m_objects[target];
  if ((parameters.Bits("f") & 1) != 0) {
    to.state.degrees = from.state.degrees;
    SetPlace(target);
  }
  const auto inverse = Invert(from.state.place);
  if (source == target || to.fixed.to != kNone || !inverse)
    return;
  to.fixed.to = source;
  to.fixed.turns = type == 0;
  to.fixed.offset = Transform(*inverse, to.state.position);
  // In this order, as in the original: it is exact if both stand in the same direction, or turn around the same axis.
  to.fixed.turn = Multiply(TurnOf(to.state.degrees), Opposite(TurnOf(from.state.degrees)));
  if (type == 0) { // only these meet in certain points
    const int own = find(target, parameters.Text("thp"));
    to.fixed.point = find(source, parameters.Text("shp"));
    if (own >= 0)
      to.fixed.joint = m_level.objects[target].type->hotPoints[static_cast<std::size_t>(own)].position;
    if (to.fixed.point >= 0) {
      const Matrix point = PointOf(source, to.fixed.point);
      to.fixed.turn = Multiply(Opposite(TurnOf(DegreesOf(point))), TurnOf(to.state.degrees));
      to.fixed.offset = {};
    } else if (own >= 0) {
      to.fixed.turn = kNoChange;
      to.fixed.offset = {};
    }
  }
  from.carried.push_back(target);
  if (to.fixed.point >= 0 || to.fixed.joint != Vector{})
    SetPlace(target);
}

// His angles as those of an object, which looks towards smaller z
void LevelLinks::ReadVexx() {
  Object& vexx = m_objects[m_vexx.object];
  const Matrix& place = m_vexx.place;
  vexx.state.position = m_vexx.middle;
  vexx.state.degrees = {0, std::remainder(std::atan2(place[0][2], place[2][2]) * (180 / 3.14159265f), 360.0f), 0};
  vexx.state.place = PlaceObject(vexx.state.position, vexx.state.degrees, kFullSize);
  for (const std::size_t other : vexx.carried)
    SetPlace(other);
}

namespace {

bool ChannelReachesVexx(int channel) {
  return (channel >= kX && channel < kLocalX + 3) || (channel >= kMoveX && channel < kMoveX + 3) || channel == kAngleX + 1 || channel == kOpacity ||
         channel == kFractionOfDay || channel == kHealth || channel == kSpeed || (channel >= kSpeedX && channel < kLocalSpeedX + 3);
}

} // namespace

std::string LevelLinks::MissingForVexx(const LinkEvent& event) {
  const LinkParameters& parameters = event.parameters;
  char text[96] = "";
  switch (event.kind) {
    case EventKind::Set:
      if (const std::uint32_t rest = (parameters.Bits("on") | parameters.Bits("off")) & ~VexxBits::kAll; rest != 0)
        std::snprintf(text, sizeof text, "Set: the settings 0x%X", rest);
      break;
    case EventKind::ChangeChannel:
      if (const int channel = parameters.Integer("tach") + 1; !ChannelReachesVexx(channel))
        std::snprintf(text, sizeof text, "ChCh: the channel %d", channel);
      break;
    case EventKind::Hide:
    case EventKind::Unhide:
    case EventKind::TurnInvisible:
    case EventKind::TurnVisible:
    case EventKind::TurnOffCollision:
    case EventKind::TurnOnCollision:
    case EventKind::Hold:
    case EventKind::Release:
      break;
    default: {
      const std::string_view name = NameOf(event.kind);
      std::snprintf(text, sizeof text, "%.*s: the whole event", static_cast<int>(name.size()), name.data());
    }
  }
  return text;
}

// What links may do with him. All else would take him away from the player.
void LevelLinks::ApplyToVexx(const LinkEvent& event) {
  const LinkParameters& parameters = event.parameters;
  State& state = m_objects[m_vexx.object].state;
  constexpr std::uint32_t kRendered = VexxBits::kRendered, kCollision = VexxBits::kCollision;
  if (const std::string missing = MissingForVexx(event); !missing.empty()) {
    static std::set<std::string> told;
    if (told.insert(missing).second)
      std::fprintf(stderr, "WARNING: a link wants something of Vexx that the port does not do. %s\n", missing.c_str());
  }
  switch (event.kind) {
    case EventKind::Set:
      state.isRendered = (state.isRendered || (parameters.Bits("on") & kRendered) != 0) && (parameters.Bits("off") & kRendered) == 0;
      state.isSolid = (state.isSolid || (parameters.Bits("on") & kCollision) != 0) && (parameters.Bits("off") & kCollision) == 0;
      m_output->Direct(m_vexx.object, event); // for what only he has
      break;
    case EventKind::Hide: // a scene shows someone else in his place. TODO: for some seconds
    case EventKind::Unhide:
      state.isRendered = state.showsEffects = event.kind == EventKind::Unhide;
      m_isVexxHidden = !state.isRendered;
      break;
    case EventKind::TurnInvisible:
    case EventKind::TurnVisible:
      state.isRendered = state.showsEffects = event.kind == EventKind::TurnVisible;
      m_isVexxHidden = m_isVexxHidden && !state.isRendered;
      break;
    case EventKind::TurnOffCollision:
    case EventKind::TurnOnCollision:
      state.isSolid = event.kind == EventKind::TurnOnCollision;
      break;
    case EventKind::Hold:
      Hold(m_vexx.object, static_cast<float>(std::clamp(parameters.Number("p1f"), -1.0, 1e6)));
      break;
    case EventKind::Release:
      Hold(m_vexx.object, 0);
      break;
    case EventKind::ChangeChannel: {
      if (ChannelReachesVexx(parameters.Integer("tach") + 1))
        ChangeChannel(m_vexx.object, parameters);
      break;
    }
    default:
      break;
  }
}

// CActor::HandleModeChange
void LevelLinks::ChangeVexxMode(std::string_view from, std::string_view to, Output& output) {
  if (m_vexx.object == kNone)
    return;
  const OutputInUse inUse(*this, output);
  LinkTrigger change;
  change.kind = CauseKind::ParentModeChange;
  change.previousName = from;
  change.name = to;
  change.other = OtherOf(m_vexx.object);
  for (const std::size_t other : std::vector(m_objects[m_vexx.object].carried)) // a link may take some off
    Handle(other, change);
}

void LevelLinks::HappenToVexx(const LinkEvent& event, Output& output) {
  if (m_vexx.object == kNone)
    return;
  const OutputInUse inUse(*this, output);
  Happen(m_vexx.object, event, 0);
}

void LevelLinks::Detach(std::size_t object) {
  std::erase_if(m_rods, [&](const Rod& rod) { return rod.to == object; });
  Fixed& fixed = m_objects[object].fixed;
  if (fixed.to == kNone)
    return;
  std::erase(m_objects[fixed.to].carried, object);
  fixed = {};
}

// CMachineConnection::ApplyWeldConnection
void LevelLinks::FollowOther(std::size_t object) {
  Object& one = m_objects[object];
  const Vector before = one.state.position;
  const State& other = m_objects[one.fixed.to].state;
  if (one.fixed.point >= 0) {
    const Matrix point = PointOf(one.fixed.to, one.fixed.point);
    one.state.degrees = DegreesOf(Multiply(TurnOf(DegreesOf(point)), one.fixed.turn));
    one.state.position = Vector{point[0][3], point[1][3], point[2][3]} - Rotate(PlaceObject({}, one.state.degrees, one.state.scale), one.fixed.joint);
  } else {
    one.state.position = Transform(other.place, one.fixed.offset);
    if (one.fixed.turns)
      one.state.degrees = DegreesOf(Multiply(one.fixed.turn, TurnOf(other.degrees)));
    one.state.position = one.state.position - Rotate(PlaceObject({}, one.state.degrees, one.state.scale), one.fixed.joint);
  }
  const float radius = m_level.objects[object].type->hitRadius * one.state.scale[0];
  if (m_output && one.state.isSolid && radius > 0) {
    const Vector way = one.state.position - before;
    if (Length(way) > 1e-4f)
      if (const auto bump = m_output->FindBump(object, before, way, radius))
        one.state.position = before + way * bump->part;
  }
}

Matrix LevelLinks::PointOf(std::size_t object, int point) const {
  const std::optional<Matrix> now = m_output ? m_output->PlacePoint(object, point) : std::nullopt;
  return now ? *now : PlaceHotPoint(*m_level.objects[object].type, static_cast<std::size_t>(point), m_objects[object].state.place);
}

void LevelLinks::FollowPoints(Output& output) {
  const OutputInUse inUse(*this, output);
  for (std::size_t i = 0; i < m_objects.size(); ++i)
    if (m_objects[i].fixed.to != kNone && m_objects[i].fixed.point >= 0 && !m_objects[i].state.isRemoved)
      SetPlace(i);
}

// -- To a place, once ------------------------------------------------------------------------------------------------------

Vector LevelLinks::PositionOf(std::size_t object) const { return object == m_vexx.object ? m_vexx.middle : m_objects[object].state.position; }

// CLinkEventToMove::Apply and CLinkEventToTurn::Apply (CMoveInfo::GetActors)
std::size_t LevelLinks::SelectObject(int which, std::size_t self, std::size_t source, std::size_t target) const { // SelectActor
  const auto fingerOrOwner = [&](std::size_t object) {
    if (object == kNone)
      return kNone;
    return m_objects[object].finger != kNone ? m_objects[object].finger : m_objects[object].fixed.to;
  };
  switch (which) {
  case 1: return source;
  case 2: return target;
  case 3: return self;
  case 4: return fingerOrOwner(source);
  case 5: return fingerOrOwner(target);
  case 6: return m_vexx.object;
  default: return kNone;
  }
}

// CVelocityLinkEvent::Apply: straight velocity (0), timed arc (1), and distance-scaled arc (2).
void LevelLinks::StartFlight(std::size_t self, const LinkEvent& event, std::size_t source, std::size_t target) {
  constexpr int kStraight = 0, kScaledArc = 2;
  constexpr float kUsualGravity = 9.8f, kLeast = 0.001f;
  const LinkParameters& parameters = event.parameters;
  const std::size_t object = SelectObject(parameters.Integer("ac") + 1, self, source, target);
  const int kind = parameters.Integer("p");
  if (object == kNone || m_objects[object].state.isRemoved || kind < kStraight || kind > kScaledArc)
    return;
  Motion motion;
  motion.target = SelectObject(parameters.Integer("to"), self, source, target);
  motion.offset = {ReadFloat(parameters, "x"), ReadFloat(parameters, "y"), ReadFloat(parameters, "z")};
  motion.isLocal = true;
  if (parameters.Integer("ok") == 0)
    motion.target = kNone;
  else if (motion.target == kNone)
    return;
  motion.end = FindEnd(motion);
  const Vector from = PositionOf(object);
  const Vector way = motion.end - from;
  const float length = Length(way);
  if (length <= kLeast)
    return;
  const float givenSpeed = ReadFloat(parameters, "s"), givenTime = ReadFloat(parameters, "t");
  float speed = givenSpeed != 0 ? givenSpeed : givenTime == 0 ? SpeedOf(object) : 0;
  float time = givenSpeed == 0 ? givenTime : 0;
  if (speed < kLeast)
    speed = 0;
  if (time < kLeast)
    time = 0;
  if (speed == 0 && time == 0)
    return;
  const bool faces = (parameters.Bits("f") & 1) != 0;
  if (kind == kScaledArc && time > 0)
    time = time * std::sqrt(std::hypot(way[0], way[2])) * 0.2f;
  if (object == m_vexx.object) {
    if (faces)
      m_order.degrees = HeadingTo(from, motion.end);
    if (kind == kStraight) {
      const float rate = speed > 0 ? speed : length / time;
      m_order.flight = {motion.end, 0, false, way * (rate / length)};
    } else if (time > 0) {
      m_order.flight = {motion.end, time, true, {}};
    }
    return;
  }
  State& state = m_objects[object].state;
  if (faces)
    state.degrees[1] = HeadingTo(state.position, motion.end);
  if (kind == kStraight) {
    const float rate = speed > 0 ? speed : length / time;
    state.speed = way * (rate / length);
    std::erase_if(m_objects[object].motions, [](const Motion& old) { return !old.isTurn; });
    SetPlace(object);
    return Work(object);
  }
  motion.duration = time;
  motion.gravity = kUsualGravity * m_level.objects[object].type->gravity;
  if (motion.duration <= 0 || motion.gravity <= 0)
    return;
  motion.start = state.position;
  state.speed = {};
  auto& motions = m_objects[object].motions;
  std::erase_if(motions, [](const Motion& old) { return !old.isTurn; });
  motions.push_back(motion);
  Work(object);
}

void LevelLinks::StartMotion(std::size_t self, const LinkEvent& event, std::size_t source, std::size_t target) {
  const LinkParameters& parameters = event.parameters;
  const auto find = [&](int who) { return SelectObject(who, self, source, target); };
  const std::size_t object = find(parameters.Integer("m") + 1);
  const int kind = parameters.Integer("k");
  if (object == kNone || m_objects[object].state.isRemoved || kind < 0 || kind > 3)
    return;
  Motion motion;
  motion.isTurn = event.kind == EventKind::Turn;
  motion.kind = static_cast<Motion::Kind>(kind);
  motion.target = find(parameters.Integer("d"));
  motion.duration = ReadFloat(parameters, "t");
  motion.speed = motion.isTurn ? 0 : ReadFloat(parameters, "s");
  motion.offset = {ReadFloat(parameters, "x"), ReadFloat(parameters, "y"), ReadFloat(parameters, "z")};
  motion.isLocal = parameters.Integer("ok") != 0;
  motion.isStopped = !motion.isTurn && (parameters.Bits("f") & 1) != 0 && m_level.objects[object].isSpare; // SetMovementTowards
  if (const std::string& name = parameters.Text("hp"); !motion.isTurn && !name.empty() && motion.target != kNone) {
    const auto& points = m_level.objects[motion.target].type->hotPoints;
    const auto found = std::find_if(points.begin(), points.end(), [&](const auto& point) { return SameName(point.name, name); });
    motion.hotPoint = found == points.end() ? -1 : static_cast<int>(found - points.begin());
  }
  constexpr std::uint32_t kAroundY = 1;
  if (motion.isTurn && motion.kind != Motion::Kind::Follow && (parameters.Bits("f") & kAroundY) == 0)
    return; // it would turn around no axis

  State& state = m_objects[object].state;
  motion.start = motion.isTurn ? state.degrees : state.position;
  motion.end = FindEnd(motion);
  motion.heading = HeadingTo(state.position, motion.end);
  if (motion.duration <= 0 && motion.speed == 0) { // at once
    // A motion that ends in this very frame must not take it back: Darby walks for 5 seconds, and is placed elsewhere after 5 seconds.
    constexpr float kFrame = 0.04f;
    std::erase_if(m_objects[object].motions, [&](const Motion& old) {
      return old.isTurn == motion.isTurn && old.duration > 0 && old.duration - old.time <= kFrame;
    });
    if (motion.isTurn)
      state.degrees[1] = motion.heading;
    else
      state.position = motion.end;
    return SetPlace(object);
  }
  if (motion.kind == Motion::Kind::SpeedUp) {
    if (motion.isTurn || motion.duration <= 0 || !m_level.objects[object].isSpare) // TODO: those that only have a speed
      return;
    constexpr float kUsual = 5;
    const float now = Length(state.speed), speed = motion.speed != 0 ? motion.speed : now > 0 ? now : kUsual;
    motion.wanted = {0, motion.end[1] < state.position[1] ? -speed : speed, 0};
    motion.untilWanted = motion.duration / 2;
  } else if (!motion.isTurn) {
    state.speed = {};
  }
  auto& motions = m_objects[object].motions;
  std::erase_if(motions, [&](const Motion& old) { return old.isTurn == motion.isTurn; });
  motions.push_back(motion);
  Work(object);
}

// CMoveInfo::PositionToMoveTo
Vector LevelLinks::FindEnd(const Motion& motion) const {
  if (motion.target == kNone)
    return motion.offset;
  const Matrix& place = motion.target == m_vexx.object ? m_vexx.place : m_objects[motion.target].state.place;
  const Vector base = motion.kind == Motion::Kind::Start && motion.target != m_vexx.object ? m_level.objects[motion.target].position : PositionOf(motion.target);
  Vector end = base;
  for (std::size_t i = 0; i < 3; ++i) {
    if (motion.isLocal)
      end = end + ColumnOf(place, i) * motion.offset[i];
    else
      end[i] += motion.offset[i];
  }
  if (motion.hotPoint >= 0) {
    if (const auto moving = m_output->FindHotPoint(motion.target, motion.hotPoint))
      return *moving;
    const Matrix point = PlaceHotPoint(*m_level.objects[motion.target].type, static_cast<std::size_t>(motion.hotPoint), place);
    for (std::size_t i = 0; i < 3; ++i)
      end[i] += point[i][3] - base[i];
  }
  return end;
}

// CMoveBehaviour::Update and CTurnBehaviour::Update
bool LevelLinks::AdvanceMotion(std::size_t object, Motion& motion, float seconds) {
  constexpr float kAlmost = 0.001f;
  State& state = m_objects[object].state;
  motion.time += seconds;
  const float left = motion.duration - motion.time;
  bool isOver = motion.duration > 0 && left <= kAlmost;
  const bool follows = motion.kind == Motion::Kind::Follow;
  const bool speedsUp = motion.kind == Motion::Kind::SpeedUp;
  if ((follows || speedsUp) && motion.target != kNone && !m_objects[motion.target].state.isRemoved)
    motion.end = FindEnd(motion);

  if (motion.isTurn) {
    const float heading = follows ? HeadingTo(state.position, motion.end) : motion.heading; // only Follow looks where both are now
    const float from = follows ? state.degrees[1] : motion.start[1];
    const float part = isOver ? 1 : follows ? seconds / (seconds + left) : motion.time / motion.duration;
    state.degrees[1] = from + std::remainder(heading - from, 360.0f) * part;
    SetPlace(object);
    return !isOver;
  }
  const Vector way = motion.end - state.position, before = state.position;
  if (speedsUp) { // Fly moves it. First it goes up or down, then with a curve to the end.
    if (isOver) {
      state.speed = {};
      state.position = motion.end;
    } else if (motion.untilWanted > 0) {
      motion.untilWanted -= seconds;
      state.speed = motion.untilWanted >= kAlmost ? state.speed + (motion.wanted - state.speed) * std::min(seconds / motion.untilWanted, 1.0f) : motion.wanted;
    } else {
      state.speed = state.speed + (way * (1 / left) - state.speed) * std::min(seconds / left, 1.0f);
    }
  } else if (motion.speed != 0) {
    const float length = Length(way);
    isOver = isOver || length <= motion.speed * seconds;
    state.position = isOver ? motion.end : state.position + way * (motion.speed * seconds / length);
  } else if (isOver) {
    state.position = motion.end;
  } else {
    state.position = follows ? state.position + way * (seconds / (seconds + left))
                             : motion.start + (motion.end - motion.start) * (motion.time / motion.duration);
    state.position[1] += motion.gravity / 2 * motion.time * left;
  }
  if (motion.isStopped && !speedsUp && m_level.objects[object].type->hitRadius > 0)
    return HitOnTheWay(object, before) && !isOver;
  SetPlace(object);
  return !isOver;
}

std::size_t LevelLinks::SmallestRegionAt(const Vector& point) const {
  std::size_t best = kNone;
  float smallest = 0;
  for (std::size_t i = 0; i < m_regions.size(); ++i) {
    const Region& region = m_regions[i];
    if (region.isPart || !Contains(region, point, 0))
      continue;
    const float radius = Length(m_objects[region.object].state.scale) * 0.5f;
    if (best == kNone || radius < smallest) {
      best = i;
      smallest = radius;
    }
  }
  return best;
}

bool LevelLinks::IsInRegion(std::size_t region, const Vector& point) const {
  return region < m_regions.size() && Contains(m_regions[region], point, 0);
}

void LevelLinks::RunCommand(std::size_t self, const LinkEvent& event, std::size_t target, std::uint32_t other) {
  const int kind = event.parameters.Integer("m");
  if (kind == 0) {
    const std::size_t source = FindSource(self, event, target, other);
    if (source != kNone && m_objects[source].finger != kNone)
      m_output->Command(target, m_objects[m_objects[source].finger].state.position);
  } else if (kind == 1) {
    m_output->Command(target, {static_cast<float>(event.parameters.Number("x")), static_cast<float>(event.parameters.Number("y")),
                               static_cast<float>(event.parameters.Number("z"))});
  }
}

} // namespace vexxed
