// Tests of the small game with rings. Needs no game files.
#include "game/ring_game.hpp"

#include <cmath>
#include <cstdio>
#include <memory>
#include <set>

using namespace vexxed;
using namespace vexxed::vector_math;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

// A round arena in the middle of a flat square
struct Arena {
  LinkedLevel level;
  SolidWorld solids;
  std::set<std::size_t> rings;
  std::size_t next = 100;
  int byVexx = 0, byShadows = 0, lost = 0;
  Vexx vexx;
  VexxSettings settings;

  explicit Arena(bool hasHole = false) {
    const auto add = [&](const std::string& code, const std::string& name, const Vector& position, const Vector& scale) {
      auto type = std::make_shared<LinkedLevel::Type>();
      type->code = code;
      if (code == "MiniGame: RingsReferee") {
        const auto number = [](const char* part, double value) { return TextPart{part, "", {value}, {}}; };
        type->referee = TextPart{"actor_variables", "", {}, {number("rtl", 50), number("rtl2", 20), number("sprd", 7), number("excluderadius", 6), number("minringcount", 5), number("waveringcount", 20)}};
      }
      LinkedLevel::Object object;
      object.type = type;
      object.name = name;
      object.position = position;
      object.scale = scale;
      level.objects.push_back(object);
    };
    CollisionMesh mesh;
    mesh.corners = {{-20, 0, -20}, {-20, 0, 20}, {20, 0, 20}, {20, 0, -20}};
    mesh.faces = {{{0, 1, 2}, {0, 1, 0}, 0}, {{0, 2, 3}, {0, 1, 0}, 0}};
    mesh.faceLists = {0, 1};
    mesh.nodes = {{{-20, -1, -20}, {20, 1, 20}, {}, 0, 2}};
    solids.Place(solids.AddMesh(mesh), kNoChange);
    add("MiniGame: RingsReferee", "RingsReferee", {0, 10, 0}, {1, 1, 1});
    add("CylinderRegion", "ArenaRegion", {0, 10, 0}, {18, 40, 18});
    if (hasHole)
      add("CylinderRegion", "ArenaHole", {0, 0, 0}, {6, 40, 6});
    add("Actor", "VexxPoint1", {-5, 1, 0}, {1, 1, 1});
    add("Actor", "VexxPoint2", {5, 1, 0}, {1, 1, 1});
    add("Actor", "VexxPoint3", {0, 1, 5}, {1, 1, 1});
    vexx.position = {0, Vexx::kSole, -15}; // nothing falls here
    vexx.onGround = true;
    vexx.action = Vexx::Action::Idle;
  }

  void Update(RingGame& game, float seconds) {
    const auto remove = [&](std::size_t ring, RingGame::RingEnd end) {
      CHECK(rings.erase(ring) == 1);
      ++(end == RingGame::RingEnd::TakenByVexx ? byVexx : end == RingGame::RingEnd::TakenByShadow ? byShadows : lost);
    };
    const auto appear = [&](const Vector&) { return *rings.insert(next++).first; };
    for (float time = 0; time < seconds; time += Vexx::kStep)
      game.Update(settings, {solids, appear, [&](std::size_t ring, const Vector&) { CHECK(rings.contains(ring)); }, remove}, vexx, Vexx::kStep);
  }
};

static void TestRings() {
  CHECK(!RingGame::Find(LinkedLevel{}, 0));
  Arena arena;
  CHECK(RingGame::Find(arena.level, 1)->Shadows().size() == 2 && RingGame::Find(arena.level, 2)->Shadows().size() == 1);
  auto game = RingGame::Find(arena.level, 0);
  CHECK(game && game->Shadows().size() == 3 && game->HoldsVexx());
  arena.Update(*game, 5);
  CHECK(!game->Rings().empty() && !game->ShowsPoints());
  for (const auto& ring : game->Rings())
    CHECK(std::hypot(ring.position[0], ring.position[2]) < 9 && ring.position[1] > 0 && (ring.position[1] > 1 || ring.rests)); // they lie there
  game->Hear("RoundStart");
  CHECK(!game->HoldsVexx());
  arena.Update(*game, 20);
  int points = 0;
  for (const auto& shadow : game->Shadows()) {
    CHECK(shadow.points > 3); // they collect them
    points += shadow.points;
  }
  CHECK(points == arena.byShadows && arena.byVexx == 0);
  CHECK(game->Rings().size() >= 5 && game->Rings().size() == arena.rings.size());
  arena.Update(*game, 11);
  const auto result = game->TakeResult();
  CHECK(result && result->isLast && result->rounds == 0); // Vexx has none
  CHECK(game->Rings().empty() && arena.rings.empty() && game->HoldsVexx());

  Arena other(true); // rings do not stay above a hole
  game = RingGame::Find(other.level, 0);
  other.Update(*game, 5);
  CHECK(!game->Rings().empty());
  for (const auto& ring : game->Rings())
    CHECK(std::hypot(ring.position[0], ring.position[2]) > 3);
}

static void TestTaking() {
  Arena arena;
  auto game = RingGame::Find(arena.level, 2);
  arena.Update(*game, 4);
  game->Hear("RoundStart");
  while (game->ShowsPoints()) {
    if (!game->Rings().empty())
      arena.vexx.position = game->Rings()[0].position;
    arena.Update(*game, Vexx::kStep);
  }
  CHECK(arena.byVexx > 30 && game->Points().points <= arena.byVexx); // a blow can cost him some
  const auto result = game->TakeResult();
  CHECK(result && result->isBest && result->isLastRound && result->rounds == 3);
  game->Hear("nextround");
  CHECK(game->TakeNext() == MiniGame::Next::Heart && !game->HoldsVexx());
}

static void TestBlows() {
  Arena arena;
  auto game = RingGame::Find(arena.level, 2);
  arena.Update(*game, 4);
  game->Hear("RoundStart");
  while (game->Points().points < 10 && !game->Rings().empty()) {
    arena.vexx.position = game->Rings()[0].position;
    arena.Update(*game, Vexx::kStep);
  }
  arena.vexx.position = {0, Vexx::kSole, -15};
  arena.Update(*game, 8);
  const int before = game->Shadows()[0].points;
  CHECK(before >= 2);
  // A pound takes half of his rings, and only once.
  Blow blow;
  blow.kind = AttackKind::Pound;
  blow.from = blow.to = game->Shadows()[0].body.position;
  blow.number = 7;
  game->Strike(blow);
  game->Strike(blow);
  const std::size_t rings = game->Rings().size();
  arena.Update(*game, Vexx::kStep);
  CHECK(game->Shadows()[0].points == before - before / 2);
  CHECK(game->Rings().size() >= rings + static_cast<std::size_t>(before / 2) - 1);
  // The uppercut throws him into the air.
  arena.vexx.action = Vexx::Action::Uppercut;
  blow.kind = AttackKind::Uppercut;
  blow.from = blow.to = game->Shadows()[0].body.position;
  blow.number = 8;
  game->Strike(blow);
  arena.Update(*game, 0.1f);
  CHECK(game->Shadows()[0].body.action == Vexx::Action::KnockedBack && game->Shadows()[0].body.velocity[1] > 10);
  arena.vexx.action = Vexx::Action::Idle;
  // It does not wait until it lies and stands up again.
  bool hasKicked = false;
  for (int i = 0; i < 240 && !hasKicked; ++i) {
    arena.Update(*game, Vexx::kStep);
    hasKicked = game->Shadows()[0].body.action == Vexx::Action::FlareKick;
  }
  CHECK(hasKicked);

  // A shadow beside him strikes him sooner or later.
  bool isStruck = false;
  for (int i = 0; i < 600 && !isStruck; ++i) {
    arena.vexx.position = game->Shadows()[0].body.position + Vector{0.4f, 0, 0};
    arena.Update(*game, Vexx::kStep);
    isStruck = game->TakeKnock().has_value();
  }
  CHECK(isStruck);
}

static void TestFalling() {
  Arena arena;
  auto game = RingGame::Find(arena.level, 0);
  game->Hear("RoundStart");
  arena.Update(*game, 0.1f);
  arena.vexx.position = {0, -3, 0};
  arena.Update(*game, 1);
  CHECK(game->HoldsVexx() && !game->TakeReturn());
  arena.Update(*game, 2.1f);
  const auto place = game->TakeReturn();
  CHECK(place && std::fabs((*place)[2] + 15) < 0.01f && (*place)[1] > 5); // above his start
}

static void TestCollision() {
  Arena arena;
  auto game = RingGame::Find(arena.level, 0);
  game->Hear("RoundStart");
  arena.Update(*game, 0.1f);
  // Living Vexx and living shadow separate when overlapping.
  const Vector shadowPos = game->Shadows()[0].body.position;
  arena.vexx.position = {shadowPos[0] + 0.05f, shadowPos[1], shadowPos[2]};
  arena.Update(*game, Vexx::kStep);
  const auto push = game->TakePush();
  CHECK(push.has_value() && std::hypot((*push)[0], (*push)[2]) > 0.05f);

  // Fallen/dead Vexx does not collide with living shadows.
  arena.vexx.position = {0, -3, 0};
  arena.Update(*game, 0.2f);
  CHECK(game->HoldsVexx());
  (void)game->TakePush();
  arena.vexx.position = game->Shadows()[0].body.position;
  arena.Update(*game, Vexx::kStep);
  CHECK(!game->TakePush().has_value());
}

// Winning all three rounds on the hard arena (with ArenaHole, as in w4_minigame_tosshard) awards the heart.
static void TestHardArenaThreeRounds() {
  for (int round = 0; round < 3; ++round) {
    Arena hard(true);
    auto game = RingGame::Find(hard.level, round);
    CHECK(game && game->Shadows().size() == static_cast<std::size_t>(3 - round));
    hard.Update(*game, 4);
    game->Hear("RoundStart");
    while (game->ShowsPoints()) {
      if (!game->Rings().empty())
        hard.vexx.position = game->Rings()[0].position;
      hard.Update(*game, Vexx::kStep);
    }
    const auto result = game->TakeResult();
    CHECK(result && result->isBest && !result->isLast && result->rounds == round + 1);
    game->Hear("nextround");
    CHECK(game->TakeNext() == (round == 2 ? MiniGame::Next::Heart : MiniGame::Next::Round));
  }
}

int main() {
  TestCollision();
  TestRings();
  TestTaking();
  TestBlows();
  TestFalling();
  TestHardArenaThreeRounds();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
