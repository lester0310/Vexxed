#include "view.hpp"

#include "world_objects.hpp"

#include "video/draw_budget.hpp"
#include "video/picture.hpp"

#include <aurora/imgui.h>
#include <dolphin/gx.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed::editor {

using namespace vector_math;

namespace {

constexpr float kNearest = 0.15f, kFarthest = 4000;
constexpr float kHover = 0.9f; // of what has no model, such as shards: measured at those of the game

} // namespace

Vector View::FootOf(const Stage::Thing& thing) {
  if (thing.kind == Kind::Pickup && thing.IsMarker())
    return {0, -kHover, 0};
  return {0, thing.IsMarker() ? 0 : thing.low[1] - thing.place[1], 0};
}

Spot View::MouseNow() {
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  return {mouse.x, mouse.y};
}

void View::Reset(const Stage& stage, const std::optional<Level::Start>& start) {
  mostDrawn = 0;
  const Vector middle = (stage.Low() + stage.High()) * 0.5f;
  const float size = Length(stage.High() - stage.Low());
  m_camera = {};
  m_camera.speed = std::clamp(size / 12, 6.0f, 25.0f);
  if (start) { // behind and above him. At 0 degrees he looks towards smaller z, but the camera towards larger z
    m_camera.degrees = start->degrees + 180;
    m_camera.tilt = -18;
    const float turn = m_camera.degrees * 3.14159265f / 180;
    m_camera.eye = {start->position[0] - std::sin(turn) * 9, start->position[1] + 4.5f, start->position[2] - std::cos(turn) * 9};
  } else {
    m_camera.tilt = -35;
    m_camera.eye = {middle[0], middle[1] + size * 0.4f, middle[2] - size * 0.6f};
  }
  m_doing = Doing::Nothing;
  m_target = m_hovered = {};
  m_covered.clear();
  m_brushed.clear();
  brush.reset();
  drawnPath.reset();
  spreading.reset();
  m_spreadFrom.reset();
  showsMovement = false;
  traps.clear();
  previews.Clear();
}

void View::Update(Session& session, const Spot& corner, const Spot& size, float scale) {
  m_lens.corner = corner;
  m_lens.size = {std::max(size[0], 1.0f), std::max(size[1], 1.0f)};
  m_scale = scale;
  ImGui::SetCursorScreenPos({corner[0], corner[1]});
  ImGui::InvisibleButton("Picture", {m_lens.size[0], m_lens.size[1]},
                         ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
  const bool isHovered = ImGui::IsItemHovered();
  if (!session.Scene())
    return;
  if (ImGui::BeginDragDropTarget()) {
    if (const ImGuiPayload* const dropped = ImGui::AcceptDragDropPayload(kDraggedType)) {
      const std::string type(static_cast<const char*>(dropped->Data), static_cast<std::size_t>(dropped->DataSize));
      if (const auto surface = SurfaceAt(session, MouseNow(), {}))
        Add(session, type, *surface);
      else
        AddInFront(session, type);
    }
    ImGui::EndDragDropTarget();
  }
  Fly(session, isHovered);
  m_lens.view = m_camera.View();
  if (brush && session.OpenWorld())
    Paint(session, isHovered);
  else if (drawnPath)
    DrawPath(session, isHovered);
  else if (spreading)
    PullSpread(session, isHovered);
  else
    HandleMouse(session, isHovered);
  if (session.Scene()) {
    session.Update(); // what the mouse has changed is drawn now, not one frame later
    ShowMovement(session);
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.PushClipRect({corner[0], corner[1]}, {corner[0] + size[0], corner[1] + size[1]}, true);
    DrawTraps(list);
    if (showsWalked)
      DrawWalked(session, list);
    DrawMarks(session, list);
    if (brush && session.OpenWorld())
      DrawBrush(session, list);
    else if (drawnPath)
      DrawNextPoint(session, list);
    else if (spreading)
      DrawSpread(session, list);
    else
      DrawHandles(session, list);
    if (hasGuide && isHovered && session.OpenWorld())
      DrawGuide(session, list);
    list.PopClipRect();
  }
}

void View::Come(Session& session, float share) {
  constexpr float kLeast = 1; // metres, so that it can also go through a wall
  const Spot middle = {m_lens.corner[0] + m_lens.size[0] / 2, m_lens.corner[1] + m_lens.size[1] / 2};
  const auto met = session.Scene()->PointAt(m_lens.Through(middle), false);
  const float most = m_camera.speed * 2, way = std::clamp(met ? met->distance : most, kLeast, most);
  const Vector forward = {-m_lens.view[2][0], -m_lens.view[2][1], -m_lens.view[2][2]};
  m_camera.eye = m_camera.eye + forward * (way * share);
}

void View::Fly(Session& session, bool isHovered) {
  const ImGuiIO& io = ImGui::GetIO();
  CameraControls controls;
  const bool isTurning = (m_doing == Doing::Looking && io.MouseDown[0]) || (ImGui::IsItemActive() && io.MouseDown[1]);
  if (isTurning) {
    // Like a hand on the picture with the left button, and like a head with the right one
    const float way = io.MouseDown[1] ? 1.0f : -1.0f;
    controls.degreesRight = way * io.MouseDelta.x / m_scale * 0.22f;
    controls.degreesUp = way * -io.MouseDelta.y / m_scale * 0.22f;
  }
  if (!io.WantTextInput && !io.KeyCtrl && !io.KeySuper && !io.KeyAlt && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
    const auto key = [](ImGuiKey one) { return ImGui::IsKeyDown(one) ? 1.0f : 0.0f; };
    controls.forward = key(ImGuiKey_W) - key(ImGuiKey_S);
    controls.right = key(ImGuiKey_D) - key(ImGuiKey_A);
    controls.up = key(ImGuiKey_E) - key(ImGuiKey_Q);
    controls.fast = io.KeyShift;
  }
  if (const float pinch = std::exchange(m_pinch, 1.0f); isHovered && pinch != 1 && pinch > 0)
    Come(session, 1 - 1 / pinch); // twice as large is half as far
  // Two fingers are never exactly straight, so only the larger of the two ways counts.
  const float wheel = m_isWheelTurned ? -io.MouseWheel : io.MouseWheel;
  if (isHovered && std::abs(io.MouseWheelH) > std::abs(io.MouseWheel)) {
    constexpr float kTurn = 2.5f; // degrees for one step of a wheel, or a tenth of it for each point on a touchpad
    controls.degreesRight -= io.MouseWheelH * kTurn;
  } else if (isHovered && wheel != 0) {
    if (io.MouseDown[1])
      controls.speedSteps = wheel;
    else
      Come(session, 1 - std::pow(0.9f, wheel));
  }
  if (ImGui::IsItemActive() && io.MouseDown[2]) {
    const float step = m_camera.speed * 0.004f / m_scale;
    const Vector right = {m_lens.view[0][0], m_lens.view[0][1], m_lens.view[0][2]}, up = {m_lens.view[1][0], m_lens.view[1][1], m_lens.view[1][2]};
    m_camera.eye = m_camera.eye - right * (io.MouseDelta.x * step) + up * (io.MouseDelta.y * step);
  }
  m_camera.Move(controls, std::min(io.DeltaTime, 0.1f));
}

View::Target View::FindTarget(Session& session, const Spot& mouse) const {
  const Stage& stage = *session.Scene();
  const Ray ray = m_lens.Through(mouse);
  const auto met = stage.PointAt(ray, hasHidden);
  Target out;
  if (met)
    out.key = met->key;
  if (met && met->key && !session.IsSelected(*met->key) && !session.Selected().empty()) {
    // A copy is where the original is, until it is pulled away. The selected one is meant then.
    constexpr float kSame = 0.01f;
    if (const auto next = stage.PointAt(ray, hasHidden, {*met->key}); next && next->key && session.IsSelected(*next->key) && next->distance - met->distance < kSame)
      out.key = next->key;
  }
  // Marks are small, so they win over what is behind them, but not over what is far in front.
  float nearest = met ? met->distance * 1.02f + 0.5f : kFarthest;
  const float reach = 9 * m_scale;
  const auto test = [&](const Vector& place, Key key, std::optional<std::size_t> point) {
    const auto spot = m_lens.Project(place);
    if (!spot || std::hypot((*spot)[0] - mouse[0], (*spot)[1] - mouse[1]) > reach || m_lens.DepthOf(place) > nearest)
      return;
    nearest = m_lens.DepthOf(place);
    out = {key, point};
  };
  for (const auto& [key, thing] : stage.Things()) {
    if (thing.kind == Kind::Path && (session.IsSelected(key) || (hasMarks && shows[static_cast<std::size_t>(Kind::Path)]))) {
      const auto points = PointsOf(*thing.node);
      for (std::size_t i = 0; i < points.size(); ++i)
        test(points[i], key, session.IsSelected(key) ? std::optional(i) : std::nullopt);
    } else if (thing.IsMarker() && hasMarks && shows[static_cast<std::size_t>(thing.kind)]) {
      test(thing.place, key, std::nullopt);
    }
  }
  return out;
}

std::optional<Vector> View::SurfaceAt(Session& session, const Spot& mouse, const std::vector<Key>& except) const {
  const Ray ray = m_lens.Through(mouse);
  const auto met = session.Scene()->PointAt(ray, false, except);
  return met ? std::optional(ray.At(met->distance)) : std::nullopt;
}

std::optional<Vector> View::Middle(Session& session) const {
  const Stage* const stage = session.Scene();
  const Stage::Thing* const thing = stage && !session.Selected().empty() ? stage->Find(session.Selected().back()) : nullptr;
  if (!thing)
    return std::nullopt;
  if (session.point && thing->kind == Kind::Path) {
    const auto points = PointsOf(*thing->node);
    return *session.point < points.size() ? std::optional(points[*session.point]) : std::nullopt;
  }
  return thing->place;
}

Axes View::HandleAxes(Session& session) const {
  const Stage::Thing* const thing = session.Selected().empty() ? nullptr : session.Scene()->Find(session.Selected().back());
  return tool == Tool::Scale && thing ? AxesOf(VectorOf(*thing->node, "rot")) : kLevelAxes;
}

void View::Begin(Session& session, Doing doing) {
  const LevelDocument& document = *session.Document();
  m_doing = doing;
  ++m_gesture;
  m_before.clear();
  // An object that follows a path with fixed places needs the path to come along, or it would jump back.
  for (const Key key : tool == Tool::Move || doing == Doing::Dragging ? document.WithPaths(session.Selected()) : session.Selected())
    m_before.push_back({key, document.Find(key)});
  m_middle = Middle(session).value_or(Vector{});
  m_axes = HandleAxes(session);
  const Stage::Thing* const last = session.Scene()->Find(session.Selected().back());
  m_foot = last && last->kind != Kind::Path ? FootOf(*last) : Vector{};
  MeasureSides(session);
}

static void MoveNode(TextNode& node, const Vector& way) {
  if (!IsPath(node))
    return SetVector(node, "POS", VectorOf(node, "pos") + way);
  const auto points = PointsOf(node);
  for (std::size_t i = 0; i < points.size(); ++i)
    MovePoint(node, i, points[i] + way);
}

void View::Drag(Session& session) {
  std::vector<Key> except;
  for (const Entry& entry : m_before)
    except.push_back(entry.key);
  const auto surface = SurfaceAt(session, MouseNow(), except);
  if (!surface)
    return;
  Vector way = *surface - m_foot - m_middle;
  way[0] = Snap(m_middle[0] + way[0], grid) - m_middle[0];
  way[2] = Snap(m_middle[2] + way[2], grid) - m_middle[2];
  way = SnapSides(way, {true, false, true});
  Entries changed;
  for (const Entry& entry : m_before) {
    auto node = std::make_shared<TextNode>(*entry.node);
    if (session.point && IsPath(*node))
      MovePoint(*node, *session.point, m_middle + way);
    else
      MoveNode(*node, way);
    changed.push_back({entry.key, std::move(node)});
  }
  session.Document()->Replace(changed, "Move", m_gesture);
}

void View::Pull(Session& session) {
  Lens lens = m_lens;
  Vector by = Handles::Pull(lens, tool, m_part, m_middle, m_from, MouseNow(), m_axes);
  const auto axis = static_cast<std::size_t>(m_part) - static_cast<std::size_t>(Handles::Part::X); // too large for All
  if (tool == Tool::Move) {
    for (std::size_t i = 0; i < 3; ++i)
      if (by[i] != 0)
        by[i] = Snap(m_middle[i] + by[i], grid) - m_middle[i];
    by = SnapSides(by, {by[0] != 0, by[1] != 0, by[2] != 0});
  } else if (tool == Tool::Turn && axis < 3) {
    by[axis] = Snap(by[axis], turnStep);
  }
  Vector turn{};
  if (tool == Tool::Turn)
    turn = by;
  const Matrix around = PlaceObject({}, turn, {1, 1, 1});
  const auto turned = [&](const Vector& place) { return m_middle + Rotate(around, place - m_middle); };
  Entries changed;
  for (const Entry& entry : m_before) {
    auto node = std::make_shared<TextNode>(*entry.node);
    if (tool == Tool::Move) {
      if (session.point && IsPath(*node))
        MovePoint(*node, *session.point, m_middle + by);
      else
        MoveNode(*node, by);
    } else if (IsPath(*node)) {
      const auto points = PointsOf(*node);
      for (std::size_t i = 0; tool == Tool::Turn && i < points.size(); ++i)
        MovePoint(*node, i, turned(points[i]));
    } else if (tool == Tool::Turn && axis < 3) {
      SetVector(*node, "ROT", TurnDegrees(VectorOf(*node, "rot"), axis, by[axis]));
      if (m_before.size() > 1)
        SetVector(*node, "POS", turned(VectorOf(*node, "pos")));
    } else if (tool == Tool::Scale) {
      Vector scale = VectorOf(*node, "scale", {1, 1, 1});
      for (std::size_t i = 0; i < 3; ++i)
        scale[i] *= by[i];
      SetVector(*node, "SCALE", scale);
    }
    changed.push_back({entry.key, std::move(node)});
  }
  static constexpr const char* kLabels[] = {"Move", "Turn", "Scale"};
  session.Document()->Replace(changed, kLabels[static_cast<int>(tool)], m_gesture);
}

void View::HandleMouse(Session& session, bool isHovered) {
  const ImGuiIO& io = ImGui::GetIO();
  const Spot mouse = MouseNow();
  const auto middle = Middle(session);
  if (m_doing == Doing::Nothing) {
    m_part = isHovered && middle ? Handles::Find(m_lens, tool, *middle, mouse, HandleAxes(session)) : Handles::Part::None;
    m_hovered = isHovered && m_part == Handles::Part::None && !ImGui::IsAnyMouseDown() ? FindTarget(session, mouse) : Target{};
  }
  if (m_doing == Doing::Dragging || (m_doing == Doing::Nothing && m_hovered.key && session.IsSelected(*m_hovered.key)))
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
  if (isHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    m_from = mouse;
    if (m_part != Handles::Part::None) {
      Begin(session, Doing::Pulling);
      m_hasPulled = false;
    } else {
      m_target = FindTarget(session, mouse);
      m_doing = Doing::Pressed;
    }
  }
  if (m_doing == Doing::Nothing)
    return;
  const float way = std::hypot(mouse[0] - m_from[0], mouse[1] - m_from[1]);
  if (m_doing == Doing::Pressed && io.MouseDown[0] && way > 4 * m_scale) {
    // Only what is selected already comes along, so that nobody moves an object who wants to look around.
    if (m_target.key && session.IsSelected(*m_target.key)) {
      session.point = m_target.point;
      Begin(session, Doing::Dragging);
    } else {
      m_doing = Doing::Looking;
    }
  }
  if (io.MouseDown[0]) {
    if (m_doing == Doing::Pulling) {
      m_hasPulled = m_hasPulled || way > 2 * m_scale;
      if (m_hasPulled)
        Pull(session);
    }
    if (m_doing == Doing::Dragging)
      Drag(session);
    return;
  }
  if (m_doing == Doing::Pulling && !m_hasPulled) { // the handles can cover what is meant, such as a point of a path
    m_target = FindTarget(session, mouse);
    m_doing = Doing::Pressed;
  }
  if (m_doing == Doing::Pressed) { // only a click
    if (m_target.key && io.KeyShift) {
      session.Toggle(*m_target.key);
    } else if (m_target.key) {
      session.Select({*m_target.key});
      session.point = m_target.point;
    } else if (!io.KeyShift) {
      session.Select({});
    }
  }
  m_doing = Doing::Nothing;
}

void View::Frame(Session& session) {
  const Stage* const stage = session.Scene();
  if (!stage || session.Selected().empty())
    return;
  Vector low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};
  for (const Key key : session.Selected()) {
    if (const Stage::Thing* const thing = stage->Find(key))
      for (std::size_t i = 0; i < 3; ++i) {
        low[i] = std::min(low[i], thing->low[i]);
        high[i] = std::max(high[i], thing->high[i]);
      }
  }
  const Vector middle = (low + high) * 0.5f;
  const float distance = std::clamp(Length(high - low) * 1.3f, 4.0f, 400.0f);
  // From the side where the camera is already, or else from the first one where nothing is in the way
  std::optional<FlyingCamera> usual;
  for (const float tilt : {m_camera.tilt, -20.0f, -50.0f, 0.0f}) {
    for (const float turn : {0.0f, 45.0f, -45.0f, 90.0f, -90.0f, 135.0f, -135.0f, 180.0f}) {
      FlyingCamera camera = m_camera;
      camera.tilt = tilt;
      camera.degrees += turn;
      const Matrix view = camera.View();
      const Vector back = {view[2][0], view[2][1], view[2][2]};
      camera.eye = middle + back * distance;
      if (!usual)
        usual = camera;
      if (const auto met = stage->PointAt({camera.eye, back * -1}, false, session.Selected()); !met || met->distance > distance * 0.95f) {
        m_camera = camera;
        return;
      }
    }
  }
  m_camera = *usual;
}

void View::PutOnGround(Session& session) {
  LevelDocument* const document = session.Document();
  const Stage* const stage = session.Scene();
  if (!document || !stage || session.Selected().empty())
    return;
  const auto all = document->WithPaths(session.Selected());
  Entries changed;
  for (const Key key : session.Selected()) {
    const Stage::Thing* const thing = stage->Find(key);
    if (!thing || thing->kind == Kind::Path)
      continue;
    const Vector foot = thing->place + FootOf(*thing);
    // From a little above its foot, so that it stays on its floor. If there is nothing below, from far above.
    std::optional<float> height;
    for (const float above : {1.0f, 1000.0f}) {
      const Ray down{{foot[0], foot[1] + above, foot[2]}, {0, -1, 0}};
      if (const auto met = stage->PointAt(down, false, all); met && !height)
        height = down.At(met->distance)[1];
    }
    if (!height)
      continue;
    for (const Key one : document->WithPaths({key})) {
      auto node = std::make_shared<TextNode>(*document->Find(one));
      MoveNode(*node, {0, *height - foot[1], 0});
      changed.push_back({one, std::move(node)});
    }
  }
  if (changed.empty())
    session.Say("There is no ground below or above.", true);
  else
    document->Replace(changed, "Put on the ground");
}

void View::Add(Session& session, const std::string& type, const Vector& surface) {
  LevelDocument& document = *session.Document();
  if (type.starts_with(kGroupMark)) {
    const auto keys = session.PutGroup(type.substr(sizeof kGroupMark - 1), surface);
    session.Update();
    if (!keys.empty())
      session.Select(keys);
    return;
  }
  if (const auto vexx = type == kVexx && session.OpenWorld() ? FindType(document, kVexx) : std::nullopt) { // there is only one of him
    document.Change({*vexx}, [&](TextNode& node) { SetVector(node, "POS", surface + Vector{0, kVexxMiddle, 0}); }, "Move the start");
    session.Select({*vexx});
    return;
  }
  const std::string label = LabelIn(document, type);
  const Vector size = UsualScale(document, type);
  const auto make = [&](const Vector& place) {
    TextNode out = session.OpenWorld() ? NewWorldObject(type, label, place) : NewObject(type, label, place);
    SetVector(out, "SCALE", size);
    return out;
  };
  const Key key = document.Add(make(surface), "Add " + label);
  session.Update(); // loads its model, which tells how high it stands
  if (const Stage::Thing* const thing = session.Scene()->Find(key)) {
    const Vector place = {Snap(surface[0], grid), surface[1] - FootOf(*thing)[1], Snap(surface[2], grid)};
    // The same step for the undo list
    document.Undo();
    const Key again = document.Add(make(place), "Add " + label);
    session.Update();
    session.Select({again});
  }
}

std::optional<Vector> View::InFront(Session& session) const {
  constexpr float kMost = 60;
  const auto surface = SurfaceAt(session, {m_lens.corner[0] + m_lens.size[0] / 2, m_lens.corner[1] + m_lens.size[1] / 2}, {});
  return surface && Length(*surface - m_camera.eye) < kMost ? surface : std::nullopt;
}

Vector View::FreeSpot(Session& session, const Vector& place, float apart) const {
  constexpr float kReach = 3; // meters
  const auto isFree = [&](const Vector& spot) {
    const auto& things = session.Scene()->Things();
    return std::none_of(things.begin(), things.end(), [&](const auto& thing) {
      const Vector way = thing.second.place - spot;
      return thing.second.kind != Kind::Path && std::fabs(way[1]) < kReach && std::hypot(way[0], way[2]) < apart * 0.6f;
    });
  };
  // In squares around it, each larger than the one before
  for (int ring = 0; ring < 8; ++ring)
    for (int x = -ring; x <= ring; ++x)
      for (int z = -ring; z <= ring; ++z) {
        if (std::max(std::abs(x), std::abs(z)) != ring)
          continue;
        const Vector from = place + Vector{static_cast<float>(x) * apart, 1, static_cast<float>(z) * apart};
        const auto below = session.Scene()->PointAt({from, {0, -1, 0}}, false);
        const Vector spot = {from[0], below && below->distance < kReach ? from[1] - below->distance : place[1], from[2]};
        if (isFree(spot))
          return spot;
      }
  return place;
}

void View::AddInFront(Session& session, const std::string& type) {
  if (!session.Scene())
    return;
  Add(session, type, FreeSpot(session, NewSpot(session)));
}

Vector View::NewSpot(Session& session) const {
  constexpr float kUsual = 10;
  return InFront(session).value_or(m_lens.Through({m_lens.corner[0] + m_lens.size[0] / 2, m_lens.corner[1] + m_lens.size[1] / 2}).At(kUsual));
}

Level::Start View::WhereToPlay(Session& session) const {
  const Ray down{m_camera.eye, {0, -1, 0}};
  const auto met = session.Scene()->PointAt(down, false);
  const auto front = session.Scene()->PointAt(m_lens.Through({m_lens.corner[0] + m_lens.size[0] / 2, m_lens.corner[1] + m_lens.size[1] / 2}), false);
  Vector place = m_camera.eye;
  if (met)
    place = down.At(met->distance);
  else if (front)
    place = m_lens.Through({m_lens.corner[0] + m_lens.size[0] / 2, m_lens.corner[1] + m_lens.size[1] / 2}).At(front->distance);
  place[1] += 0.1f;
  return {place, std::remainder(m_camera.degrees + 180, 360.0f)};
}

void View::Draw(Session& session, const Spot& window) {
  constexpr Vector kSky{0.20f, 0.27f, 0.36f};
  DrawColor(kSky, 1);
  Stage* const stage = session.Scene();
  if (!stage)
    return;
  const auto seconds = static_cast<float>(ImGui::GetTime());
  constexpr float kFront = 0.02f; // the part of the depth that belongs to the small pictures
  SetUpPicture(m_lens, window, kNearest, kFarthest, kFront, 1);
  stage->showsPaint = brush.has_value() || showsPaint;
  stage->Draw(m_lens.view, seconds, hasHidden);
  drawn = DrawnShare();
  mostDrawn = std::max(mostDrawn, drawn);
  if (listsWidth > 0) { // the background of the lists, which have none, so that the small pictures can be seen
    const float width = kScreenWidth / window[0], height = kScreenHeight / window[1];
    vexxed::DrawBox({25 / 255.0f, 33 / 255.0f, 45 / 255.0f}, 1, {0, m_lens.corner[1] * height, listsWidth * width, (m_lens.corner[1] + m_lens.size[1]) * height});
  }
  previews.Draw(*stage, window, seconds, kFront);
  SetUpFlatDrawing();
}

} // namespace vexxed::editor
