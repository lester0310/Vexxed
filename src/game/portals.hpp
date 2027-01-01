// The rifts that lead from one level to another: objects whose code is "Portal", such as those behind the doors of the hub. Vexx goes
// through one when his middle passes its surface from the front.
//
//   PO_L  the level behind it          PO_N  the name of the object there at which he comes out
//   PO_T  it opens when he is this near; less than 0: always, while it is on
//   PO_F  1: he can only look into it. Links bring him away there, as behind the doors of the first level
//
// In the original, both levels are there at the same time: the rift shows the other side, and he goes through without a break.
// Here the other level is loaded when the rift opens, and stands still until he is there. See src/video/rift.hpp, Portal.cpp of Vexx
// Decompiled, and docs/notes/hub.md.
#pragma once

#include "collision/solid_world.hpp"
#include "files/level.hpp"
#include "files/model.hpp"
#include "game/level_effects.hpp"
#include "game/level_links.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class Portals {
public:
  struct Settings { // CPortal::ParseProperty
    bool status = false, mirror = false, snapshot = false;
    float xFov = 60, yFov = 60;
    int xResolution = 256, yResolution = 256;
    float automaticDistance = -1;
    std::uint32_t automaticFlags = 0;
  };
  struct Way {
    std::string level, entrance;
    bool isSameLevel = false;
    std::size_t targetObject = LinkedLevel::kNone;
  };
  struct Event {
    enum class Kind { Opened, Closed };
    Kind kind;
    std::size_t portal; // object index in LinkedLevel
    std::size_t target = LinkedLevel::kNone;
  };
  struct Crossing {
    std::size_t actor;
    std::size_t portal;
    Matrix through;
    float rotationY = 0;
  };

  explicit Portals(const LinkedLevel& level);
  // Without this, each opening is a rectangle. `read`: the model with this file name, or nothing
  void TakeShapes(const LinkedLevel& level, const std::function<std::optional<Model>(const std::string&)>& read);

  // Once a frame, with where Vexx is. Returns where he goes if he has gone through one that is on and can be seen.
  std::optional<Way> Update(const LevelLinks& links, const Vector& position);
  // Automatic portal state transitions (hysteresis x1.1, height limits, Opened/Closed causes).
  // `isAlive`: a rift does not open for a dead player, and an open one closes (UpdateAutomaticPortal asks IsDead).
  std::vector<Event> UpdateAutomatic(const LevelLinks& links, const Vector& position, bool isAlive = true);
  void SetAutomaticEnabled(bool enabled) { m_automaticEnabled = enabled; }
  bool IsAutomaticEnabled() const { return m_automaticEnabled; }
  std::optional<Settings> SettingsOf(std::size_t object) const;

  // Monitoring arbitrary actors crossing a portal (AddActorToMonitor / RemoveActorToMonitor / UpdateNearbyActors / HandleFingeredActor).
  void HandleFingeredActor(std::size_t portalObject, std::size_t targetObject, const LinkedLevel& level);
  void AddActorToMonitor(std::size_t portalObject, std::size_t actor, float distance, const Vector& position);
  void RemoveActorToMonitor(std::size_t portalObject, std::size_t actor);
  std::vector<Crossing> UpdateNearbyActors(const LevelLinks& links, const std::function<Vector(std::size_t)>& positionOf);

  // Cross-portal rendering (CPortal::ActorIsCloseToCrossing & CPortalManager crossActors).
  bool IsCloseToCrossing(std::size_t portalObject, const Vector& position, const std::optional<Vector>& camera = std::nullopt) const;
  void AddCrossPortalActor(std::size_t actor);
  void RemoveCrossPortalActor(std::size_t actor);
  void ClearCrossPortalActors() { m_crossActors.clear(); }
  const std::vector<std::size_t>& CrossPortalActors() const { return m_crossActors; }

  // The rift that is open and near enough to see through it, or nothing. The nearest one if there are several
  struct Opening {
    std::size_t object;
    Way way;
    std::vector<Vector> corners; // of its surface, one after the other around it; at least 3
    Vector front;                // the direction to the side from which one looks into it
    Matrix place;                  // from it to the level
  };
  std::optional<Opening> FindOpening(const LevelLinks& links, const Vector& position) const;
  // From this level to the other one, where the object `name` is the other side of the opening
  static std::optional<Matrix> Through(const Opening& opening, const LinkedLevel& other);

  // Where he comes out of the object with this name: in front of it, on the ground. Nothing if it is no portal.
  static std::optional<Level::Start> FindExit(const LinkedLevel& level, const std::string& name, const SolidWorld& solids);

private:
  struct Monitored {
    std::size_t actor;
    float distance = 0;
    bool isInFront = false;
  };
  struct Portal {
    std::size_t object;
    Way way;
    Settings settings;
    Matrix toPortal; // from the level to it: x to the side, y up, z to the front
    Vector middle, half; // of its surface
    float lowY = -1e6f, highY = 1e6f; // CPortal::Setup height limits
    std::vector<Vector> corners;
    std::size_t axis = 2; // its own one that leads to the front; 1: it lies flat, like a well
    float distance;      // PO_T: from here on it is open
    bool letsPass;       // PO_F
    bool isOpen = false; // for x1.1 closing hysteresis and Opened/Closed events
    std::optional<Matrix> through;
    float rotationY = 0;
    std::vector<Monitored> monitored;
  };
  Portal* FindPortal(std::size_t object);
  const Portal* FindPortal(std::size_t object) const;
  bool IsNear(const Portal& portal, const LevelLinks::State& state, const Vector& position, float factor) const;
  bool IsInFront(const Portal& portal, const Vector& point, float distance) const;

  std::vector<Portal> m_portals;
  std::vector<std::size_t> m_crossActors;
  std::optional<Vector> m_before; // where he was in the last frame
  bool m_automaticEnabled = true;
};

} // namespace vexxed
