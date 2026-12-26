// Builds made-up creatures and a floor for them, for the tests.
#pragma once

#include "creatures/creatures.hpp"
#include "link_builder.hpp"
#include "player/vexx.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

using namespace vexxed;
using namespace vexxed::vector_math;
using Kind = Creature::Event::Kind;
using Mode = CreatureMode;

inline SolidWorld Floor(float half, bool withWall = false) {
  CollisionMesh mesh;
  const auto add = [&](const Vector& a, const Vector& b, const Vector& c, const Vector& d) {
    const auto first = static_cast<std::uint32_t>(mesh.corners.size());
    mesh.corners.insert(mesh.corners.end(), {a, b, c, d});
    const Vector normal = Direction(Cross(b - a, c - a), {});
    mesh.faces.push_back({{first, first + 1, first + 2}, normal, 0});
    mesh.faces.push_back({{first, first + 2, first + 3}, normal, 0});
  };
  add({-half, 0, half}, {half, 0, half}, {half, 0, -half}, {-half, 0, -half});
  if (withWall)
    add({-half, -1, -4}, {half, -1, -4}, {half, 9, -4}, {-half, 9, -4});
  CollisionMesh::Node node{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, static_cast<std::uint32_t>(mesh.faces.size())};
  for (std::uint32_t i = 0; i < mesh.faces.size(); ++i)
    mesh.faceLists.push_back(i);
  mesh.nodes = {node};
  SolidWorld world;
  world.Place(world.AddMesh(std::move(mesh)), kNoChange);
  return world;
}

inline TextPart ModeOf(const std::string& name, bool once) {
  return Group("mode", {Group("anim", {Words("anim_file", "Data\\" + name + ".anm"), Value("play", once ? 1 : 0)})}, name);
}
inline TextPart Actor(const std::string& code, Parts variables, Parts modes) {
  return Group("actor", {Words("actor_code", code), Group("actor_variables", std::move(variables)), Group("modes", std::move(modes)),
                         Group("cols", {Group("coll", {{"pos", "", {0, 0, 0}, {}}, {"size", "", {1, 1, 1}, {}}}, "Body")})});
}
struct Play {
  Creatures all{7};
  SolidWorld world;
  Prey prey;
  std::vector<Creatures::Event> events;

  explicit Play(SolidWorld floor) : world(std::move(floor)) { prey.position = {0, Vexx::kSole, -200}; }
  void Run(float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * 60 + 0.5f); ++i)
      for (const auto& event : all.Update(1.0f / 60, world, &prey, [](std::size_t) { return true; }))
        events.push_back(event);
  }
  std::ptrdiff_t Count(Kind kind) const { return std::count_if(events.begin(), events.end(), [&](const auto& event) { return event.kind == kind; }); }
  bool Had(Mode mode) const {
    return std::any_of(events.begin(), events.end(), [&](const auto& event) { return event.kind == Kind::ModeChange && event.to == mode; });
  }
};
