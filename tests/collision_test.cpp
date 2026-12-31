// Tests of the collision reader and of the hit test, with shapes made here.
#include "collision/solid_model.hpp"
#include "collision/solid_world.hpp"
#include "files/collision.hpp"
#include "files/level.hpp"
#include "part_builder.hpp"
#ifdef VEXXED_GAME_CODE
#include "files/vector.hpp"
#include "game_code/hit_test.hpp"
#endif

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace vexxed;
using Vector = CollisionMesh::Vector;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }
static bool Near(const Vector& a, const Vector& b) { return Near(a[0], b[0]) && Near(a[1], b[1]) && Near(a[2], b[2]); }

static void Little(Bytes& out, std::uint32_t value, int bytes) {
  for (int i = 0; i < bytes; ++i)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}
static Bytes Face(std::initializer_list<std::uint32_t> corners, std::uint32_t flags = 0) {
  Bytes out;
  Little(out, flags, 4);
  for (const auto corner : corners)
    Little(out, corner, 2);
  for (const auto corner : corners)
    Little(out, corner >> 16, 1);
  return out;
}

// A floor from 0 to 10 at height 0, and a wall at x = 10 that faces the floor.
struct Shape {
  Bytes corners = Data(0.f, 0.f, 0.f, 10.f, 0.f, 0.f, 10.f, 0.f, 10.f, 0.f, 0.f, 10.f, 10.f, 10.f, 0.f, 10.f, 10.f, 10.f);
  std::uint32_t faceCount = 4;
  std::vector<Bytes> faces = {Face({0, 2, 1}, 7), Face({0, 3, 2}, 0x100007), Face({1, 2, 5}), Face({1, 5, 4})};
  std::vector<std::uint32_t> list = {0, 1, 2, 3, 2, 3};
  // The top node has the parts 0 (small x, y, z) and 1 (large x); everything touches one of those or 2 more
  std::vector<std::vector<std::uint32_t>> nodes = {{0x20030000, 1, 2}, {2, 0}, {4, 0}};
  float size = 20;
  std::string materials;

  Bytes Build() const {
    Bytes face = Data(faceCount), lists = Data(static_cast<std::uint32_t>(list.size())), tree = Data(static_cast<std::uint32_t>(nodes.size()));
    for (const Bytes& one : faces)
      face.insert(face.end(), one.begin(), one.end());
    for (const auto number : list)
      Little(lists, number, 2);
    for (const auto& node : nodes) {
      Little(tree, node[0], 4);
      for (std::size_t i = 1; i < node.size(); ++i)
        Little(tree, node[i], node[0] >> 28 == 0 ? 4 : 2);
    }
    Builder file;
    const auto top = file.Add(0xFFFFFFFF, "FILE");
    const auto collision = file.Add(top, "COLL");
    if (!materials.empty())
      file.Add(collision, "MTRL", Text(materials));
    const auto group = file.Add(collision, "STAT");
    file.Add(group, "Vect", corners);
    file.Add(group, "SBou", Data(0.f, size, 0.f, size, 0.f, size));
    file.Add(group, "Face", face);
    file.Add(group, "FaLi", lists);
    file.Add(group, "OcNo", tree);
    return file.Finish();
  }
};

static void TestReader() {
  std::string error;
  const Bytes good = Shape().Build();
  CHECK(CollisionMesh::HasCollision(good) && !CollisionMesh::HasCollision({}));
  const auto mesh = CollisionMesh::Parse(good, error);
  CHECK(mesh && mesh->corners.size() == 6 && mesh->faces.size() == 4 && mesh->nodes.size() == 3);
  if (mesh) {
    CHECK(Near(mesh->faces[0].normal, {0, 1, 0}) && Near(mesh->faces[2].normal, {-1, 0, 0}));
    CHECK(mesh->faces[1].Kinds() == CollisionMesh::Face::kSlippery && mesh->faces[1].Material() == 7);
    CHECK(Near(mesh->nodes[2].low, {10, 0, 0}) && Near(mesh->nodes[2].high, {20, 10, 10}) && mesh->nodes[2].faces == 4);
  }
  Shape empty; // some models have this
  empty.faceCount = 0;
  empty.faces.clear();
  empty.list.clear();
  empty.nodes = {{0, 0}};
  empty.size = -2e30f;
  const auto nothing = CollisionMesh::Parse(empty.Build(), error);
  CHECK(nothing && nothing->faces.empty() && !FindHit(*nothing, {3, 5, 3}, {0, -10, 0}, 1));
  const auto isBad = [&](auto change) {
    Shape shape;
    change(shape);
    return !CollisionMesh::Parse(shape.Build(), error) && !error.empty();
  };
  CHECK(isBad([](Shape& s) { s.faceCount = 5; }));
  CHECK(isBad([](Shape& s) { s.faces[0] = Face({0, 1, 6}); }));
  CHECK(isBad([](Shape& s) { s.faces[0] = Face({0, 1, 0x10002}); }));
  CHECK(isBad([](Shape& s) { s.list[5] = 4; }));
  CHECK(isBad([](Shape& s) { s.nodes[2] = {7, 0}; }));            // more triangles than there are
  CHECK(isBad([](Shape& s) { s.nodes[2] = {4, 0x01000000}; }));   // the same, in the upper bits
  CHECK(isBad([](Shape& s) { s.nodes[0] = {0x20030000, 0, 1}; })); // contains itself
  CHECK(isBad([](Shape& s) { s.nodes[0] = {0x20030000, 1, 1}; }));
  CHECK(isBad([](Shape& s) { s.nodes[0] = {0x20030000, 1, 3}; }));
  CHECK(isBad([](Shape& s) { s.nodes[0] = {0x30030000, 1, 2}; })); // says 3 children, has 2
  CHECK(isBad([](Shape& s) { s.nodes.clear(); }));
  CHECK(isBad([](Shape& s) { s.size = -1; }));
  CHECK(isBad([](Shape& s) { s.corners = Data(NAN, 0.f, 0.f); }));
  for (std::size_t size = 0; size < good.size(); ++size)
    CHECK(!CollisionMesh::Parse(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)), error));
}

static CollisionMesh Triangle(std::uint32_t flags);

static void TestFriction() {
  std::string error;
  const auto parse = [&](const std::string& materials) {
    Shape shape;
    shape.faces = {Face({0, 2, 1}, 1), Face({0, 3, 2}, 2), Face({1, 2, 5}, 4), Face({1, 5, 4})};
    shape.materials = materials;
    return CollisionMesh::Parse(shape.Build(), error);
  };
  const std::string ice = "*MATERIAL = \"Ice } *Friction = 5\"\r\n\t{\r\n\t\t*Types = 0\r\n\t\t*Friction = 0.2\r\n\t\t*Glow = 0.0\r\n\t}\r\n";
  const std::string plain = "*Material=\"#2\"{*FRICTION=-1.0 *Flags=8}";
  auto mesh = parse("\r\n" + ice + plain + "*MATERIAL = \"3\" { }\r\n" + std::string(1, '\0'));
  CHECK(mesh && mesh->materials.size() == 3);
  if (!mesh)
    return;
  CHECK(mesh->materials[0].friction == 0.2f && mesh->materials[1].friction == -1 && mesh->materials[2].friction == -1);
  // The marks of a material have other numbers than those of a face, and both count.
  using MeshFace = CollisionMesh::Face;
  CHECK(mesh->Kinds(mesh->faces[0]) == 0 && mesh->Kinds(mesh->faces[1]) == MeshFace::kSlippery && mesh->Kinds(mesh->faces[2]) == 0);
  mesh->faces[1].flags |= MeshFace::kNoWallGrab << 16;
  CHECK(mesh->Kinds(mesh->faces[1]) == (MeshFace::kSlippery | MeshFace::kNoWallGrab));
  const auto marks = parse("*MATERIAL = \"1\" { *Flags = 7 }");
  const auto stone = parse("*MATERIAL = \"1\" { *Types = 65664 }");
  const auto lava = parse("*MATERIAL = \"1\" { *Damagees = 8 *Damage = 100000.0 *Dk = 6 }");
  CHECK(lava && lava->materials[0].Hurts(8) && !lava->materials[0].Hurts(32) && lava->materials[0].damage == 100000 && lava->materials[0].damageKind == 6);
  const auto belt = parse("*MATERIAL = \"1\" { *BounceKind = 1 *Bouncees = 8 *BounceRelativeTo = 1 *BounceX = -11.0 *BounceX2 = 3 }");
  CHECK(belt && belt->materials[0].carries == (Vector{-11, 0, 0}) && lava && lava->materials[0].carries == Vector{});
  CHECK(stone && !stone->materials[0].Hurts(8) && stone->materials[0].types == 65664 && marks && marks->materials[0].types == 0);
  CHECK(marks && marks->Kinds(marks->faces[0]) == (MeshFace::kClimbable | MeshFace::kLedge | MeshFace::kMonkeyBar));
  CHECK(mesh->Friction(mesh->faces[0], 0.5f) == 0.2f);
  CHECK(mesh->Friction(mesh->faces[1], 0.5f) == 0.5f); // the material leaves it to the object
  CHECK(mesh->Friction(mesh->faces[2], 0.5f) == 0.5f); // there is no such material
  CHECK(mesh->Friction(mesh->faces[3], 0.5f) == 0.5f); // no material
  const auto none = parse("");
  CHECK(none && none->materials.empty() && none->Friction(none->faces[0], 0.5f) == 0.5f);
  const auto zero = parse("*MATERIAL = \"1\" { *Friction = 0 }");
  CHECK(zero && zero->Friction(zero->faces[0], 0.5f) == 0); // not the same as none given

  // Damaged texts, also cut off at any place inside of a material
  for (const char* bad : {"MATERIAL", "*Path = \"1\" { }", "*MATERIAL = \"1\" *Friction = 1.0", "*MATERIAL = \"1\" { *Friction = }",
                          "*MATERIAL = \"1\" { *Friction = ice }", "*MATERIAL = \"1\" { *Friction = 1.0x }", "*MATERIAL = \"1\" { *Friction = nan }",
                          "*MATERIAL = \"1\" { *Friction = 1e99 }", "*MATERIAL = \"1\" { *Friction 1.0 }", "*MATERIAL = \"1\" { } }", "*MATERIAL = \"1\" { *Flags = -1 }", "*MATERIAL = \"1\" { *Flags = x }", "*MATERIAL = \"1\" { *Types = -1 }"})
    CHECK(!parse(bad) && !error.empty());
  for (std::size_t size = 1; size < plain.size(); ++size)
    CHECK(!parse(plain.substr(0, size)));

  // In a level: the same mesh in the ground, and in an object with a friction of its own
  SolidWorld world;
  const std::size_t number = world.AddMesh(std::move(*mesh));
  world.Place(number, kNoChange);
  world.Place(number, PlaceObject({100, 0, 0}, {0, 0, 0}, {1, 1, 1}), 0.5f);
  const auto friction = [&](float x, float z) {
    const auto hit = world.FindHit({x, 5, z}, {0, -10, 0}, 1);
    return hit ? hit->friction : -1;
  };
  CHECK(friction(7, 3) == 0.2f && friction(107, 3) == 0.2f);
  CHECK(friction(3, 7) == 1 && friction(103, 7) == 0.5f);

  // The same with what it is made of
  auto made = Triangle(1);
  made.materials = {{-1, 0, 128}, {}};
  auto plainOne = Triangle(2);
  plainOne.materials = made.materials;
  for (const auto& [shape, object, expected] : {std::tuple{made, 4u, 128u}, {plainOne, 4u, 4u}, {plainOne, 0u, 0u}}) {
    SolidWorld one;
    one.Place(one.AddMesh(shape), kNoChange, 1, object);
    const auto hit = one.FindHit({8, 5, 3}, {0, -10, 0}, 0.5f);
    CHECK(hit && hit->types == expected);
  }
}

static CollisionMesh Triangle(std::uint32_t flags) {
  CollisionMesh mesh;
  mesh.corners = {{0, 0, 0}, {10, 0, 10}, {10, 0, 0}};
  mesh.faces = {{{0, 1, 2}, {0, 1, 0}, flags}};
  mesh.faceLists = {0};
  mesh.nodes = {{{0, 0, 0}, {10, 10, 10}, {}, 0, 1}};
  return mesh;
}

static void TestShapes() {
  using Shape = CollisionMesh::Shape;
  const Shape ball{Shape::Kind::Ball, {10, 0, 0}, {2, 2, 2}}, box{Shape::Kind::Box, {0, 5, 0}, {1, 2, 3}};
  auto hit = FindHit(ball, {4, 0, 0}, {10, 0, 0}, 1);
  CHECK(hit && Near(hit->fraction, 0.3f) && Near(hit->normal, {-1, 0, 0}) && Near(hit->point, {8, 0, 0}));
  CHECK(!FindHit(ball, {4, 3.1f, 0}, {10, 0, 0}, 1));                          // past it
  hit = FindHit(ball, {8.5f, 0, 0}, {1, 0, 0}, 1);                             // already inside: it stops who goes on, and lets go who leaves
  CHECK(hit && hit->fraction == 0 && !FindHit(ball, {8.5f, 0, 0}, {-1, 0, 0}, 1));
  for (std::size_t axis = 0; axis < 3; ++axis)
    for (const float way : {-1.0f, 1.0f}) {
      Vector start = box.middle, movement{}, normal{};
      start[axis] += way * (box.half[axis] + 5);
      movement[axis] = way * -8;
      normal[axis] = way;
      hit = FindHit(box, start, movement, 1);
      CHECK(hit && Near(hit->fraction, 0.5f) && Near(hit->normal, normal));
      CHECK(!FindHit(box, start, {-movement[0], -movement[1], -movement[2]}, 1));
    }
  // Its edges are round for a ball, but have the direction of the side.
  hit = FindHit(box, {1.6f, 10, 0}, {0, -5, 0}, 1);
  CHECK(hit && Near(hit->fraction, 0.44f) && Near(hit->normal, {0, 1, 0}) && Near(hit->point, {1, 7, 0}));
  CHECK(!FindHit(box, {2.1f, 10, 0}, {0, -5, 0}, 1));
  CHECK(FindHit(box, {0, 10, 3.6f}, {0, -5, 0}, 1) && !FindHit(box, {0, 10, -3.6f}, {0, -5, 0}, 1)); // the mistake of the original
  CHECK(Near(DistanceTo(ball, {10, 5, 0}), 3) && Near(DistanceTo(ball, {10, 1, 0}), -1));
  CHECK(Near(DistanceTo(box, {4, 11, 0}), 5) && Near(DistanceTo(box, {0.5f, 5, 0}), -0.5f));

  // As objects of a level: turned and scaled, one that is only felt, and one that moves with a bone
  SolidWorld world;
  CollisionMesh mesh;
  mesh.shapes = {box};
  const auto first = world.Place(world.AddMesh(mesh), PlaceObject({100, 0, 0}, {0, 90, 0}, {2, 2, 2}), 0.5f, 4);
  hit = world.FindHit({100, 30, 5}, {0, -20, 0}, 1); // the long side of the box goes along x now
  CHECK(first && !hit);
  hit = world.FindHit({105, 30, 0}, {0, -20, 0}, 1);
  CHECK(hit && Near(hit->fraction, 0.75f) && hit->friction == 0.5f && hit->types == 4 && world.Overlaps(*first, {105, 14.5f, 0}, 1));
  CHECK(!world.FindHit({105, 30, 0}, {0, -20, 0}, 1, *first));
  mesh.shapes = {ball};
  mesh.shapes[0].isSolid = false;
  const auto felt = world.Place(world.AddMesh(mesh), kNoChange);
  CHECK(felt && !world.FindHit({4, 0, 0}, {10, 0, 0}, 1) && world.TouchObject(*felt, {4, 0, 0}, {10, 0, 0}, 1));
  mesh.shapes[0] = ball;
  mesh.shapes[0].bone = 1;
  const auto posed = world.Place(world.AddMesh(mesh), kNoChange);
  CHECK(posed && world.HasBones(*posed) && !world.HasBones(*felt) && !world.FindHit({4, 0, 0}, {10, 0, 0}, 1));
  world.Pose(*posed, {kNoChange, PlaceObject({0, 50, 0}, {0, 180, 0}, {1, 1, 1})});
  hit = world.FindHit({-4, 50, 0}, {-10, 0, 0}, 1);
  CHECK(hit && Near(hit->fraction, 0.3f) && Near(hit->normal, {1, 0, 0}));
}

#ifdef VEXXED_GAME_CODE
// The shapes against the original code, with random movements near them
static void TestShapesAgainstTheGame() {
  std::mt19937 random(1);
  const auto draw = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); };
  int hits = 0, different = 0;
  for (int i = 0; i < 400000; ++i) {
    const bool isBox = i % 2 == 0;
    CollisionMesh::Shape shape{isBox ? CollisionMesh::Shape::Kind::Box : CollisionMesh::Shape::Kind::Ball, {}, {draw(0.2f, 3), draw(0.2f, 3), draw(0.2f, 3)}};
    const Vector start = {draw(-5, 5), draw(-5, 5), draw(-5, 5)};
    Vector movement = {draw(-3, 3), draw(-3, 3), draw(-3, 3)};
    if (i % 5 == 0) // straight along one axis, like a fall
      movement[static_cast<std::size_t>(i % 3)] = movement[static_cast<std::size_t>((i + 1) % 3)] = 0;
    const float radius = draw(0.05f, 1);
    const auto port = FindHit(shape, start, movement, radius);
    const auto game = isBox ? FindGameBoxHit(shape.half, start, movement, radius) : FindGameBallHit(shape.half[0], start, movement, radius);
    hits += game.has_value();
    different += port.has_value() != game.has_value() || (port && (std::fabs(port->fraction - game->fraction) > 0.001f || (isBox && port->normal != game->normal)));
  }
  std::printf("Shapes: %d hits, %d different from the original\n", hits, different);
  CHECK(hits > 20000 && different <= 20); // rounding, where a ball just touches
}
#endif

static void TestHits() {
  std::string error;
  auto parsed = CollisionMesh::Parse(Shape().Build(), error);
  if (!parsed)
    return;
  const CollisionMesh& mesh = *parsed;
  // Onto the floor: the ball stops when its lower end touches.
  auto hit = FindHit(mesh, {3, 5, 3}, {0, -10, 0}, 1);
  CHECK(hit && Near(hit->fraction, 0.4f) && Near(hit->point, {3, 0, 3}) && Near(hit->normal, {0, 1, 0}));
  CHECK(!FindHit(mesh, {3, 5, 3}, {0, -3.9f, 0}, 1)); // too short
  CHECK(!FindHit(mesh, {3, -5, 3}, {0, 10, 0}, 1));   // from below, surfaces are open
  CHECK(hit && hit->edge == Vector{});                // inside of the triangle
  CHECK(!FindHit(mesh, {3, 0.5f, 3}, {0, 1, 0}, 1));  // away from it
  hit = FindHit(mesh, {3, 0.5f, 3}, {0, -1, 0}, 1);   // already too close
  CHECK(hit && hit->fraction == 0);
  // The wall comes first, although the floor is hit too.
  hit = FindHit(mesh, {5, 3, 5}, {20, -4, 0}, 1);
  CHECK(hit && Near(hit->fraction, 0.2f) && Near(hit->normal, {-1, 0, 0}));

  // Beside a triangle: its edge, its corner, and neither if the file says so
  hit = FindHit(Triangle(0), {5, 5, -0.6f}, {0, -10, 0}, 1);
  CHECK(hit && Near(hit->fraction, 0.42f) && Near(hit->point, {5, 0, 0}) && Near(hit->normal, {0, 0.8f, -0.6f}));
  CHECK(hit && std::fabs(hit->edge[0]) == 1 && hit->edge[1] == 0 && hit->edge[2] == 0);
  hit = FindHit(Triangle(0), {10.6f, 5, -0.3f}, {0, -10, 0}, 1);
  CHECK(hit && Near(hit->point, {10, 0, 0}) && hit->fraction > 0.42f && hit->fraction < 0.45f && hit->edge == Vector{});
  CHECK(!FindHit(Triangle(0), {5, 5, -1.1f}, {0, -10, 0}, 1));
  CHECK(!FindHit(Triangle(0x10000000), {5, 5, -0.6f}, {0, -10, 0}, 1)); // the edge from corner 2 to 0
  CHECK(!FindHit(Triangle(0x7E000000), {10.6f, 5, -0.3f}, {0, -10, 0}, 1));

  // Placed in a level: twice as large, a quarter turn, and moved
  SolidWorld world;
  const std::size_t number = world.AddMesh(mesh);
  world.Place(number, PlaceObject({100, 50, 0}, {0, 90, 0}, {2, 2, 2}));
  world.Place(number, PlaceObject({0, 0, 0}, {0, 0, 0}, {0, 1, 1})); // flat: cannot be used
  CHECK(world.Objects().size() == 1);
  const Vector start = {106, 60, -6};
  hit = world.FindHit(start, {0, -20, 0}, 1);
  CHECK(hit && Near(hit->fraction, 0.45f) && Near(hit->point, {106, 50, -6}) && Near(hit->normal, {0, 1, 0}));
  CHECK(!world.FindHit({94, 60, -6}, {0, -20, 0}, 1));

  // Along the floor, and into the corner between floor and wall
  SolidWorld room;
  room.Place(room.AddMesh(mesh), kNoChange);
  CHECK(Near(room.Slide({3, 5, 3}, {0, 1, 0}, 1), {3, 6, 3}));
  CHECK(Near(room.Slide({3, 2, 3}, {4, -4, 0}, 1), {7, 1, 3}));
  const Vector corner = room.Slide({5, 2, 3}, {20, -20, 2}, 1);
  CHECK(Near(corner[0], 9) && Near(corner[1], 1) && corner[2] > 4);
  // Many small steps never get through.
  Vector ball = {5, 3, 5};
  for (int i = 0; i < 1000; ++i)
    ball = room.Slide(ball, {0.03f, -0.05f, i % 2 ? 0.01f : -0.01f}, 0.3f);
  CHECK(ball[0] < 9.75f && ball[1] > 0.25f && ball[0] > 9.6f && ball[1] < 0.35f);

  // A wall that leans back: up along it, or only to the side
  SolidWorld leaning;
  leaning.Place(leaning.AddMesh(mesh), PlaceObject({0, 0, 0}, {0, 0, -20}, {1, 1, 1}));
  const Vector before = {9, 2, 5}, way = {6, 0, 1};
  const auto wall = leaning.FindHit(before, way, 0.3f);
  CHECK(wall && wall->normal[1] > 0.1f && wall->normal[1] < 0.7f);
  const Vector high = leaning.Slide(before, way, 0.3f), level = leaning.Slide(before, way, 0.3f, false);
  CHECK(high[1] > 2.3f && Near(level[1], 2) && level[2] > 5.9f);

  const Model model = MakeVisible(mesh);
  CHECK(model.strips.size() == 1 && model.vertices.size() == 1 && model.vertices[0].positions.size() == 4 * 3 * 12);
  CHECK(model.vertices[0].colors.size() == 4 * 4 && model.strips[0].commands[2] == 12 && model.high[1] == 10);
  CHECK(MakeVisible({}).strips.empty());
}

// The game forgets that a corner needs a test when it goes on to the next edge. So it matters which corner is the first.
// The expected results are those of the game's own code, built for this computer.
// Links hide objects, make them solid again and move them.
// The direction of a surface of an object that is wider than high is only turned, as in the original (GetUnscaledWorldDirection):
// its slope looks as steep to the game as it was made.
static void TestDirectionsOfStretchedObjects() {
  CollisionMesh mesh;
  mesh.corners = {{0, 0, 5}, {10, 10, 5}, {10, 10, -5}, {0, 0, -5}};
  const Vector normal = {-0.70710678f, 0.70710678f, 0};
  mesh.faces.push_back({{0, 1, 2}, normal, 0});
  mesh.faces.push_back({{0, 2, 3}, normal, 0});
  mesh.faceLists = {0, 1};
  mesh.nodes = {CollisionMesh::Node{{-1000, -1000, -1000}, {1000, 1000, 1000}, {}, 0, 2}};
  SolidWorld world;
  const std::size_t number = world.AddMesh(mesh);
  world.Place(number, PlaceObject({0, 0, 0}, {0, 0, 0}, {2, 1, 1}));
  auto hit = world.FindHit({10, 20, 0}, {0, -30, 0}, 0.5f);
  CHECK(hit && Near(hit->normal, normal) && Near(hit->surface, normal));
  world.Move(0, PlaceObject({0, 0, 0}, {0, 90, 0}, {1, 3, 1}));
  hit = world.FindHit({0, 40, -5}, {0, -60, 0}, 0.5f);
  CHECK(hit && Near(hit->normal[1], normal[1]) && Near(std::fabs(hit->normal[2]), normal[1]));
}

static void TestChanges() {
  SolidWorld world;
  const auto mesh = world.AddMesh(Triangle(0));
  const Matrix home = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
  Matrix up = home, flat = home;
  up[1][3] = 5;
  flat[1][1] = 0;
  const auto number = world.Place(mesh, home);
  CHECK(number == std::optional<std::size_t>(0) && !world.Place(mesh, flat));
  const Vector start = {5, 8, 2}, down = {0, -20, 0};
  const auto height = [&]() -> float {
    const auto hit = world.FindHit(start, down, 0.5f);
    return hit ? 8 - 20 * hit->fraction : -100;
  };
  const float low = height();
  CHECK(low > -1 && low < 1);
  world.SetSolid(0, false);
  CHECK(height() == -100 && world.TouchObject(0, start, down, 0.5f).has_value() && !world.TouchObject(0, start, {0, -1, 0}, 0.5f));
  // At rest, a ball reaches the triangle from both sides and beyond its edges, but only as far as its radius.
  CHECK(world.Overlaps(0, {5, 0, 2}, 1) && world.Overlaps(0, {5, 0.5f, 2}, 1) && world.Overlaps(0, {5, -0.5f, 2}, 1));
  CHECK(!world.Overlaps(0, {5, 1.5f, 2}, 1) && !world.Overlaps(0, {5, -1.5f, 2}, 1) && !world.Overlaps(0, {5, 0, 200}, 1));
  world.SetSolid(0, true);
  world.Move(0, up);
  CHECK(Near(height(), low + 5));
  world.Move(0, flat);
  CHECK(height() == -100);
}

static void TestCornerOrder() {
  const Vector corners[3] = {{0, 0, 0}, {0, 0, 4}, {4, 0, 0}};
  for (std::size_t first = 0; first < 3; ++first) {
    CollisionMesh mesh;
    for (std::size_t i = 0; i < 3; ++i)
      mesh.corners.push_back(corners[(first + i) % 3]);
    mesh.faces = {{{0, 1, 2}, {0, 1, 0}, 0}};
    mesh.faceLists = {0};
    mesh.nodes = {{{-9, -9, -9}, {9, 9, 9}, {}, 0, 1}};
    const auto hit = FindHit(mesh, {-0.75f, 0.5f, 4.5f}, {0, -0.5f, -2.25f}, 1);
    CHECK(hit.has_value() == (first == 1));
    CHECK(!hit || std::fabs(hit->fraction - 0.0238237f) < 0.0001f);
  }
}

#ifdef VEXXED_GAME_CODE
// The game's own code and the port's version agree, also with switched-off edges and corners.
static void TestGameCode() {
  using namespace vector_math;
  std::mt19937 random(1);
  const auto number = [&](float most) { return (static_cast<float>(random() % 20001) / 10000 - 1) * most; };
  const auto vector = [&](float most) { return Vector{number(most), number(most), number(most)}; };
  CollisionMesh mesh;
  CollisionMesh::Node root{{-10, -10, -10}, {10, 10, 10}, {}, 0, 0};
  for (std::uint32_t i = 0; i < 24; ++i) {
    const Vector a = vector(6), b = a + vector(4), c = a + vector(4);
    mesh.corners.insert(mesh.corners.end(), {a, b, c});
    mesh.faces.push_back({{i * 3, i * 3 + 1, i * 3 + 2}, Direction(Cross(b - a, c - a), {0, 1, 0}),
                          i % 3 == 0 ? static_cast<std::uint32_t>(random() % 64) << 25 : 0});
    mesh.faceLists.push_back(i);
  }
  for (std::uint32_t i = 0; i < 8; ++i)
    root.children.push_back(i + 1);
  mesh.nodes.push_back(root);
  for (int i = 0; i < 8; ++i) {
    const Vector low{i & 1 ? 0.f : -10.f, i & 2 ? 0.f : -10.f, i & 4 ? 0.f : -10.f};
    mesh.nodes.push_back({low, low + Vector{10, 10, 10}, {}, 0, 24});
  }
  const GameHitTest game(mesh);
  int hits = 0, different = 0, differentEdges = 0;
  for (int i = 0; i < 50000; ++i) {
    const Vector start = vector(8), movement = vector(i % 5 == 0 ? 0.05f : 8);
    const float radius = 0.05f + std::fabs(number(1));
    const auto a = FindHit(mesh, start, movement, radius);
    const auto b = game.FindHit(mesh, start, movement, radius);
    hits += a.has_value();
    different += a.has_value() != b.has_value() || (a && !(std::fabs(a->fraction - b->fraction) < 0.0001f));
    differentEdges += a && b && a->edge != b->edge;
  }
  CHECK(hits > 5000);
  CHECK(different == 0);
  CHECK(differentEdges <= hits / 1000); // two edges that are touched at nearly the same moment
}
#endif

static void TestBounceAndSignedDistance() {
  // BouncedMovement mirrors remaining movement across the hit normal.
  Hit hit{};
  hit.fraction = 0.5f;
  hit.normal = {0, 1, 0};
  CHECK(Near(BouncedMovement(hit, {4, -2, 0}), {2, 1, 0}));
  hit.fraction = 0.25f;
  hit.normal = {-1, 0, 0};
  CHECK(Near(BouncedMovement(hit, {8, 0, 4}), {-6, 0, 3}));

  // SignedDistanceToCylinder: upright cylinder of diameter 4 (radius 2) and height 6 (half 3).
  const Vector cyl{4, 6, 4};
  CHECK(Near(SignedDistanceToCylinder({0, 0, 0}, cyl), -2));        // center: 2 from side, 3 from cap
  CHECK(Near(SignedDistanceToCylinder({0, 2.5f, 0}, cyl), -0.5f));  // 0.5 below top cap
  CHECK(Near(SignedDistanceToCylinder({3, 0, 0}, cyl), 1));         // 1 outside side
  CHECK(Near(SignedDistanceToCylinder({0, 4, 0}, cyl), 1));         // 1 above cap (min(1, 2))
  CHECK(Near(SignedDistanceToCylinder({5, 7, 0}, cyl), 5));         // 3 outside side, 4 above cap -> 5
  CHECK(Near(SignedDistanceToCylinder({3, 0, 0}, {4, 6, 8}), 0));   // non-circular returns 0

  // SignedDistanceToBoundary on octree mesh (triangle on y=0 with +y normal).
  const CollisionMesh tri = Triangle(0);
  CHECK(Near(SignedDistanceToBoundary(tri, {6, 2, 3}), 2));         // inside projection, above
  CHECK(Near(SignedDistanceToBoundary(tri, {6, -2, 3}), -2));       // inside projection, below
  CHECK(Near(SignedDistanceToBoundary(tri, {5, 3, -4}), 5));        // outside edge z=0: hypot(3, 4) = 5
  CHECK(Near(SignedDistanceToBoundary(tri, {-3, 4, 0}), 5));        // outside vertex (0,0,0): hypot(3, 4) = 5

  // SolidWorld::SignedDistanceToBoundary for scaled/rotated shape and mesh objects.
  SolidWorld world;
  CollisionMesh boxMesh;
  boxMesh.shapes = {{CollisionMesh::Shape::Kind::Box, {0, 0, 0}, {1, 2, 3}}};
  const auto boxObj = world.Place(world.AddMesh(boxMesh), PlaceObject({10, 0, 0}, {0, 0, 0}, {2, 2, 2}));
  const auto triObj = world.Place(world.AddMesh(tri), PlaceObject({0, 5, 0}, {0, 0, 0}, {1, 1, 1}));
  CHECK(boxObj && triObj);
  CHECK(Near(world.SignedDistanceToBoundary(*boxObj, {15, 0, 0}), 3));  // box half-x is 1*2 = 2, at x=15 -> 3
  CHECK(Near(world.SignedDistanceToBoundary(*boxObj, {11, 0, 0}), -1)); // inside by 1
  CHECK(Near(world.SignedDistanceToBoundary(*triObj, {6, 8, 3}), 3));
  CHECK(Near(world.SignedDistanceToBoundary(*triObj, {6, 2, 3}), -3));
}

int main() {
#ifdef VEXXED_GAME_CODE
  TestGameCode();
#endif
  TestBounceAndSignedDistance();
  TestDirectionsOfStretchedObjects();
  TestReader();
  TestFriction();
  TestHits();
  TestShapes();
#ifdef VEXXED_GAME_CODE
  TestShapesAgainstTheGame();
#endif
  TestChanges();
  TestCornerOrder();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
