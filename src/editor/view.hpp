// The picture of the level in the window: the camera, choosing and pulling with the mouse, and all lines and marks on top.
#pragma once

#include "handles.hpp"
#include "placing.hpp"
#include "previews.hpp"
#include "session.hpp"

#include "video/flying_camera.hpp"

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

struct ImDrawList;

namespace vexxed::editor {

// What is dragged from the catalog into the picture, as the name for ImGui
constexpr char kDraggedType[] = "VEXXED_TYPE";
// A group of objects in the catalog has this in front of its name, instead of a file.
constexpr char kGroupMark[] = "group:";

class View {
public:
  // Choices of the tool bar
  Tool tool = Tool::Move;
  float grid = 0, turnStep = 0; // 0: none
  bool hasHidden = true;        // shows what the game does not show at the start
  bool hasMarks = true;
  std::array<bool, kKinds> shows; // marks of these kinds
  Previews previews;            // in the lists. The window says each frame where they are
  float listsWidth = 0;         // 0: they are hidden

  // Painting the ground of a world. Then the left button paints and does not choose anything.
  enum class Reach { Triangle, Flat, Material };
  struct Brush {
    Surface surface = Surface::Climbable;
    Reach reach = Reach::Flat;
  };
  std::optional<Brush> brush;
  // Drawing a path: each click with the left button adds a point at its end. Nothing: no path is drawn
  std::optional<Key> drawnPath;
  // Placing many at once: the mouse pulls a line or a circle. Nothing: single ones
  struct Spreading {
    Spread spread = Spread::Row;
    int count = 5;
    std::string type;
  };
  std::optional<Spreading> spreading;
  bool snapsToBlocks = true; // sides of blocks and platforms come together when they are near
  bool showsMovement = false; // everything that follows a path does so here, too
  bool showsPaint = false; // also while nothing is painted
  float drawn = 0, mostDrawn = 0; // how much of what the game can draw in a frame the level needs: now, and at most since it was opened
  bool showsWalked = true; // where Vexx has been in the last test
  // Places that he cannot leave, as squares on the ground with this width. The window finds them
  std::vector<Vector> traps;
  float trapWidth = 1;
  bool hasGuide = false; // shows at the mouse how large Vexx is and how far he jumps

  View() { shows.fill(true); }

  // Handles the mouse and the keys and draws the marks, in the ImGui window that is open. `corner` and `size`: the place of the picture
  void Update(Session& session, const Spot& corner, const Spot& size, float scale);
  // Draws the level itself. Call it before ImGui is drawn. `window`: the size of all of the window
  void Draw(Session& session, const Spot& window);

  // From a touchpad: two fingers that move apart (more than 1) or together, since the last call
  void Pinch(float scale) { m_pinch *= scale; }
  // Whether the system turns the wheel around, so that the picture would follow the fingers. For the camera, forward is always nearer.
  void SetWheelTurned(bool isTurned) { m_isWheelTurned = isTurned; }

  void Reset(const Stage& stage, const std::optional<Level::Start>& start); // for a new level
  void Frame(Session& session);                                             // flies to what is selected
  void LookAt(const Vector& place, float away);
  void PutOnGround(Session& session);
  Vector FreeSpot(Session& session, const Vector& place, float apart = 1.5f) const; // on the ground beside others, so that new objects do not cover each other
  Vector NewSpot(Session& session) const; // the ground in the middle of the picture, or a place in front of the camera
  std::optional<Vector> InFront(Session& session) const; // the surface in the middle of the picture, if it is near
  // Adds an object where the middle of the picture shows a surface, or else in front of the camera
  void AddInFront(Session& session, const std::string& type);
  // On the ground below the camera, looking where it looks
  Level::Start WhereToPlay(Session& session) const;
  const FlyingCamera& Camera() const { return m_camera; }

private:
  enum class Doing { Nothing, Pressed, Looking, Pulling, Dragging };
  struct Target {
    std::optional<Key> key;
    std::optional<std::size_t> point;
  };

  static Spot MouseNow();
  void Fly(Session& session, bool isHovered);
  void Come(Session& session, float share); // nearer to what is in the middle, by this share of the way to it. Below 0: away
  void HandleMouse(Session& session, bool isHovered);
  void Pull(Session& session);
  void Drag(Session& session);
  void Begin(Session& session, Doing doing);
  Target FindTarget(Session& session, const Spot& mouse) const;
  std::optional<Vector> SurfaceAt(Session& session, const Spot& mouse, const std::vector<Key>& except) const;
  void Add(Session& session, const std::string& type, const Vector& surface);
  // Of the handles; nothing without a selection
  std::optional<Vector> Middle(Session& session) const;
  Axes HandleAxes(Session& session) const;

  // view_paint.cpp
  std::vector<std::size_t> FindBrushed(Session& session, const Spot& mouse) const; // the triangles that the brush reaches from here
  void Paint(Session& session, bool isHovered); // instead of HandleMouse
  void DrawBrush(Session& session, ImDrawList& list) const;
  void DrawGuide(Session& session, ImDrawList& list) const;

  // view_path.cpp
  void DrawPath(Session& session, bool isHovered); // instead of HandleMouse
  void DrawNextPoint(Session& session, ImDrawList& list) const;
  std::optional<Vector> NextPoint(Session& session) const; // where a click would put it
  void ShowMovement(Session& session);

  // view_spread.cpp
  void PullSpread(Session& session, bool isHovered); // instead of HandleMouse
  void DrawSpread(Session& session, ImDrawList& list) const;
  std::vector<Vector> SpreadPlaces(Session& session) const; // on the ground
  void PutSpread(Session& session, const std::vector<Vector>& places);
  void MeasureSides(Session& session); // before a selection is moved
  Vector SnapSides(const Vector& way, const std::array<bool, 3>& axes) const; // the way, changed a little

  static Vector FootOf(const Stage::Thing& thing); // from its place down to where it touches the ground

  // view_ways.cpp
  void DrawWalked(Session& session, ImDrawList& list) const;
  void DrawTraps(ImDrawList& list) const;

  void FindCovered(const Stage& stage, unsigned revision);
  void DrawMarks(Session& session, ImDrawList& list);
  void DrawShape(ImDrawList& list, const Stage::Thing& thing, unsigned color) const;
  void DrawWay(Session& session, ImDrawList& list, Key key, const Stage::Thing& thing) const;
  void DrawBox(ImDrawList& list, const Stage& stage, const Stage::Thing& thing, unsigned color) const;
  void DrawHandles(Session& session, ImDrawList& list) const;
  void DrawLine(ImDrawList& list, const Vector& a, const Vector& b, unsigned color, float width) const;
  void DrawCaption(ImDrawList& list, const Spot& at, const std::string& text) const;

  FlyingCamera m_camera;
  Lens m_lens;
  float m_pinch = 1;
  bool m_isWheelTurned = false;
  std::vector<std::size_t> m_brushed; // what a click would paint now
  float m_scale = 1; // points of the screen for one of the layout
  Doing m_doing = Doing::Nothing;
  double m_movesSince = 0; // the time when showsMovement was turned on; 0: it is off
  Spot m_from{}; // of the mouse, when the button went down
  bool m_hasPulled = false; // else it was only a click on the handles
  Target m_target, m_hovered;
  Handles::Part m_part = Handles::Part::None;
  unsigned m_gesture = 0;
  std::map<Key, bool> m_covered; // marks that something is in front of. Some are tested in each frame
  Key m_lastTested = 0;
  std::size_t m_untested = 0; // how many are left since the camera or the level has changed
  Matrix m_testedView{};
  unsigned m_testedRevision = 0;
  std::vector<Entry> m_before; // what is pulled, as it was
  Vector m_middle{};           // of the handles, then
  Vector m_foot{};             // from the place of the last selected one down to its foot, then
  Axes m_axes = kLevelAxes;
  std::optional<Box> m_moved; // the box around what is pulled, then. Nothing: it does not snap
  std::vector<Box> m_sides;   // of what it can snap to
  std::optional<Vector> m_spreadFrom, m_spreadTo;
};

} // namespace vexxed::editor
