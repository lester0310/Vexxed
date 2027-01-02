// Tests of the small game with falling tiles. Needs no game files.
#include "game/tile_game.hpp"
#include "files/matrix.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <set>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

constexpr int kSide = 8; // tiles, each 2 long

struct Field {
  LinkedLevel level;
  SolidWorld solids;
  std::vector<double> away; // for each tile: until when
  double now = 0;
  int left = 0;
  int unpaid = 0;  // tiles that fell without a point for a shadow,
  int beside = 0;  // and how many of these had a shadow falling past their side
  Vexx vexx;
  VexxSettings settings;

  Field() {
    const auto add = [&](const std::string& code, const std::string& name, const Vector& position) {
      auto type = std::make_shared<LinkedLevel::Type>();
      type->code = code;
      LinkedLevel::Object object;
      object.type = type;
      object.name = name;
      object.position = position;
      level.objects.push_back(object);
    };
    CollisionMesh mesh;
    mesh.corners = {{-1, 0, -1}, {-1, 0, 1}, {1, 0, 1}, {1, 0, -1}};
    mesh.faces = {{{0, 1, 2}, {0, 1, 0}, 0}, {{0, 2, 3}, {0, 1, 0}, 0}};
    mesh.faceLists = {0, 1};
    mesh.nodes = {{{-1, -1, -1}, {1, 1, 1}, {}, 0, 2}};
    const std::size_t shape = solids.AddMesh(mesh);
    for (int x = 0; x < kSide; ++x)
      for (int z = 0; z < kSide; ++z) {
        const Vector position{x * 2.0f, 0, z * 2.0f};
        add("MiniGame: FallAwayPlatform", "Game2_Fallaways", position);
        Matrix place = kNoChange;
        for (std::size_t axis = 0; axis < 3; ++axis)
          place[axis][3] = position[axis];
        solids.Place(shape, place);
      }
    away.resize(kSide * kSide);
    add("MiniGame: FallAwayReferee", "Referee", {});
    add("Actor", "VexxPoint1", {0, 0, 0});
    add("Actor", "VexxPoint2", {6, 0, 0});
    add("Actor", "VexxPoint3", {0, 0, 6});
    vexx.position = {6, Vexx::kSole, 6};
    vexx.onGround = true;
  }

  void Leave(const TileGame& game, std::size_t tile) {
    ++left;
    int points = 0;
    bool falls = false;
    for (const auto& shadow : game.Shadows()) {
      const Vector way = vector_math::operator-(shadow.body.position, level.objects[tile].position);
      points += shadow.points;
      falls = falls || (!shadow.body.onGround && std::fabs(way[0]) < 1.6f && std::fabs(way[1]) < 0.3f && std::fabs(way[2]) < 1.6f);
    }
    if (points == m_points) {
      ++unpaid;
      beside += falls ? 1 : 0;
    }
    m_points = points;
    away[tile] = now + 4;
    solids.SetSolid(tile, false);
  }
  void Update(TileGame& game, float seconds) {
    for (float time = 0; time < seconds; time += Vexx::kStep) {
      now += Vexx::kStep;
      for (std::size_t i = 0; i < away.size(); ++i)
        if (away[i] <= now)
          solids.SetSolid(i, true);
      game.Update(settings, {solids, [&](std::size_t i) { return away[i] <= now; }, [&](std::size_t i) { Leave(game, i); }}, vexx, Vexx::kStep);
    }
  }

private:
  int m_points = 0; // of all shadows, when the last tile fell
};

// `nudge`: where they start differs by this. Their ways then differ too, as they do with other compilers.
static void TestShadows(float nudge) {
  Field field;
  for (auto& object : field.level.objects)
    if (object.name.starts_with("VexxPoint"))
      object.position[0] += nudge;
  CHECK(!TileGame::Find(LinkedLevel{}, 0));
  CHECK(TileGame::Find(field.level, 1)->Shadows().size() == 2 && TileGame::Find(field.level, 2)->Shadows().size() == 1);
  auto game = TileGame::Find(field.level, 0);
  CHECK(game && game->Shadows().size() == 3 && game->HoldsVexx());
  field.Update(*game, 2);
  CHECK(field.left == 0 && !game->ShowsPoints()); // everybody waits
  game->Hear("RoundStart");
  CHECK(!game->HoldsVexx());
  field.Update(*game, 10);
  int points = 0;
  for (const auto& shadow : game->Shadows()) {
    CHECK(shadow.points > 3); // they go from tile to tile
    points += shadow.points;
  }
  // Who falls past the side of a tile takes it with him without a point, see TouchSides.
  CHECK(points + field.unpaid == field.left && field.beside == field.unpaid);
}

static void TestRound() {
  Field field;
  auto game = TileGame::Find(field.level, 0);
  game->Hear("RoundStart");
  CHECK(game->TakeReturningTiles().empty() && game->ShowsDisc());
  field.Update(*game, 31);
  CHECK(!game->TakeReturningTiles().empty() && game->TakeReturningTiles().empty() && !game->ShowsDisc()); // once
  const auto result = game->TakeResult();
  CHECK(result && result->isLast && !result->isBest && result->rounds == 0 && !game->TakeResult()); // Vexx has never moved
  CHECK(game->HoldsVexx());
  // CStateHold::Update: the one with the fewest points dies when he stands. Here that is Vexx, once, and no shadow.
  CHECK(game->TakeDeathOfVexx() && !game->TakeDeathOfVexx());
  CHECK(std::none_of(game->Shadows().begin(), game->Shadows().end(), [](const auto& shadow) { return shadow.body.IsDying(); }));
  game->Hear("nextround");
  CHECK(game->TakeNext() == TileGame::Next::Nothing);

  Field other; // in the last round he gets more points than the only shadow, which has nowhere to go
  std::fill(other.away.begin() + 1, other.away.end(), 1000.0);
  for (std::size_t i = 1; i < other.away.size(); ++i)
    other.solids.SetSolid(i, false);
  game = TileGame::Find(other.level, 2);
  game->Hear("RoundStart");
  for (int i = 0; i < 10; ++i) {
    other.vexx.position = {i % 2 == 0 ? 6.0f : 4.0f, Vexx::kSole, 6};
    other.Update(*game, 0.1f);
  }
  CHECK(game->Points().points == 9);
  other.Update(*game, 30);
  const auto last = game->TakeResult();
  CHECK(last && last->isBest && last->isLastRound && last->rounds == 3);
  CHECK(game->Shadows()[0].body.IsDying() && !game->TakeDeathOfVexx()); // the shadow has lost, and dies
  game->Hear("nextround");
  CHECK(game->TakeNext() == TileGame::Next::Heart && !game->HoldsVexx()); // he can take it
  // CStateEndRound::Setup and CMiniGameReferee::Update: who falls after the last round still comes back, or the heart could never be reached.
  CHECK(!game->TakeReturningTiles().empty()); // the level puts the tiles back
  std::fill(other.away.begin(), other.away.end(), 0.0);
  for (std::size_t i = 0; i < other.away.size(); ++i)
    other.solids.SetSolid(i, true);
  other.vexx.position = {6, -3, 6};
  other.vexx.onGround = false;
  other.Update(*game, 0.5f);
  CHECK(!game->TakeReturn()); // not at once
  other.Update(*game, 0.7f);
  const auto back = game->TakeReturn();
  CHECK(back && std::fabs((*back)[1] - 5) < 0.01f);
}

static void TestFalling() {
  Field field;
  auto game = TileGame::Find(field.level, 0);
  game->Hear("RoundStart");
  field.vexx.position = {6, -3, 6};
  field.vexx.onGround = false;
  field.Update(*game, 1);
  CHECK(game->HoldsVexx() && !game->TakeReturn());
  field.Update(*game, 2.1f);
  const auto place = game->TakeReturn();
  CHECK(place && std::fabs((*place)[1] - 5) < 0.01f);
}

// The third slash throws a shadow away, and one blow counts only once.
static void TestBlow() {
  Field field;
  auto game = TileGame::Find(field.level, 0);
  game->Hear("RoundStart");
  field.Update(*game, 0.5f);
  field.vexx.action = Vexx::Action::Slash3;
  const Vector at = game->Shadows()[0].body.position;
  vexxed::Blow blow;
  blow.from = blow.to = at;
  blow.radius = 0.5f;
  blow.kind = vexxed::AttackKind::Slash3;
  blow.number = 7;
  field.vexx.position = {at[0], at[1], at[2] + 1};
  game->Strike(blow);
  field.Update(*game, Vexx::kStep);
  CHECK(game->Shadows()[0].body.action == Vexx::Action::KnockedBack && game->Shadows()[1].body.action != Vexx::Action::KnockedBack);
  field.Update(*game, 0.2f);
  CHECK(game->Shadows()[0].body.position[1] > at[1] + 1);
  CHECK(!game->TakeKnock()); // the shadows of this game do not strike back
}

// Who falls past a tile takes it with him, once and without a point.
static void TestSide() {
  Field field;
  auto game = TileGame::Find(field.level, 0);
  game->Hear("RoundStart");
  field.vexx.position = {15.2f, 1.5f, 14}; // beside the edge of the field
  field.vexx.onGround = false;
  field.Update(*game, 0.05f);
  CHECK(field.left == 0);
  field.vexx.position[1] = 0.1f;
  field.Update(*game, 0.05f);
  CHECK(field.left == 1 && field.away[63] > 0 && game->Points().points == 0);
}

// What takes the place of a tile that somebody has left: it gives no point, and who touches its side goes through it.
static void TestRottenTile() {
  Field field;
  auto game = TileGame::Find(field.level, 0);
  game->Hear("RoundStart");
  std::size_t ground = 27, through = 0;
  Vector rotten{6, -0.5f, 6};
  const auto step = [&](std::size_t next, const Vector& position) {
    ground = next;
    field.vexx.position = position;
    game->Update(field.settings, {field.solids, [](std::size_t) { return true; }, [](std::size_t) {}, [&] { return std::vector<std::pair<std::size_t, Vector>>{{500, rotten}}; },
                                  [&](std::size_t object) { through = object; }, [&] { return ground; }}, field.vexx, Vexx::kStep);
  };
  step(27, {6, Vexx::kSole, 6});
  CHECK(game->Points().points == 0);
  step(28, {6, Vexx::kSole, 6.9f}); // he stands on the next one, although his middle is still above the first
  CHECK(game->Points().points == 1);
  step(500, {6, Vexx::kSole, 6}); // back on the first one, which rots now
  step(500, {6, Vexx::kSole, 6});
  CHECK(game->Points().points == 2 && through == 0);
  step(28, {6, Vexx::kSole, 6.9f});
  CHECK(game->Points().points == 2);
  rotten = {6, field.vexx.position[1], 8};
  step(28, field.vexx.position);
  CHECK(through == 500);
}

// A tile reserved for a returning player does not fall or score until that player lands on it,
// and living players separate on contact while fallen players do not collide.
static void TestReservedTileAndCollision() {
  Field field;
  auto game = TileGame::Find(field.level, 0);
  game->Hear("RoundStart");
  // Put Vexx right next to a living shadow: they should push apart.
  const Vector shadowPos = game->Shadows()[0].body.position;
  field.vexx.position = {shadowPos[0] + 0.05f, shadowPos[1], shadowPos[2]};
  field.vexx.onGround = true;
  field.Update(*game, Vexx::kStep);
  const auto push = game->TakePush();
  CHECK(push.has_value() && std::hypot((*push)[0], (*push)[2]) > 0.05f);

  // Drop Vexx so he becomes fallen/dead (outFor >= 0), then place him next to a shadow: no collision.
  field.vexx.position = {6, -3, 6};
  field.vexx.onGround = false;
  field.Update(*game, 0.2f);
  CHECK(game->HoldsVexx());
  (void)game->TakePush();
  field.vexx.position = game->Shadows()[0].body.position;
  field.Update(*game, Vexx::kStep);
  CHECK(!game->TakePush().has_value());

  // Wait until Vexx respawns above a reserved tile.
  field.vexx.position = {6, -3, 6};
  field.Update(*game, 3.0f);
  const auto returned = game->TakeReturn();
  CHECK(returned.has_value());

  // Verify a tile reserved for a returning shadow does not score when another player leaves it,
  // and does score again once that returning shadow lands on it.
  Field narrow;
  std::fill(narrow.away.begin(), narrow.away.end(), 1000.0);
  for (std::size_t i = 0; i < narrow.away.size(); ++i)
    narrow.solids.SetSolid(i, false);
  const std::size_t tileA = 3 * kSide + 3, tileB = 4 * kSide + 3; // {6,0,6} and {8,0,6}
  narrow.away[tileA] = narrow.away[tileB] = 0;
  narrow.solids.SetSolid(tileA, true);
  narrow.solids.SetSolid(tileB, true);
  auto single = TileGame::Find(narrow.level, 2); // 1 shadow at {0,0,0} which falls immediately
  single->Hear("RoundStart");
  bool respawned = false;
  for (int step = 0; step < 300 && !respawned; ++step) {
    narrow.Update(*single, Vexx::kStep);
    respawned = single->Shadows()[0].body.position[1] > 3.0f;
  }
  CHECK(respawned);
  // Shadow is airborne above tileB ({8,0,6}); Vexx steps from tileA -> tileB -> tileA.
  const int before = single->Points().points;
  narrow.vexx.position = {8, Vexx::kSole, 6};
  narrow.Update(*single, Vexx::kStep); // leaves tileA (+1)
  CHECK(single->Points().points == before + 1);
  narrow.vexx.position = {6, Vexx::kSole, 6};
  narrow.Update(*single, Vexx::kStep); // leaves reserved tileB (+0)
  CHECK(single->Points().points == before + 1);
  // Wait for shadow to land on tileB (clears reservation), then Vexx leaves tileB and scores.
  for (int step = 0; step < 120 && !single->Shadows()[0].body.onGround; ++step)
    narrow.Update(*single, Vexx::kStep);
  CHECK(single->Shadows()[0].body.onGround);
  const int afterLand = single->Points().points;
  narrow.vexx.position = {8, Vexx::kSole, 6};
  narrow.Update(*single, Vexx::kStep); // leaves tileA (+1)
  narrow.vexx.position = {6, Vexx::kSole, 6};
  narrow.Update(*single, Vexx::kStep); // leaves unreserved tileB (+1)
  CHECK(single->Points().points == afterLand + 2);
}

// What CWaitForRespawnAI does when a round is over.
static void TestHold() {
  Field field;
  auto game = TileGame::Find(field.level, 0);
  game->Hear("RoundStart");
  field.Update(*game, 29.5f);
  CHECK(!game->StopsVexx());
  field.vexx.position = {6, -3, 6}; // he has fallen out just before the end
  field.vexx.onGround = false;
  field.Update(*game, 0.4f);
  CHECK(!game->TakeReturn()); // in the round that takes 3 s
  field.Update(*game, 0.2f);
  CHECK(game->TakeReturn() && game->StopsVexx()); // CStateHold::Setup: at once
  CHECK(!game->TakeDeathOfVexx()); // he is in the air
  for (const auto& shadow : game->Shadows())
    CHECK(shadow.body.velocity[0] == 0 && shadow.body.velocity[2] == 0);
  field.vexx.position = {6, -3, 6}; // who falls later stays below: it was not the last round
  field.Update(*game, 2);
  CHECK(!game->TakeReturn());
  field.vexx.position = {6, Vexx::kSole, 6};
  field.vexx.onGround = true;
  field.Update(*game, 0.1f);
  CHECK(game->TakeDeathOfVexx() && game->HoldsVexx() && !game->TakeEndedPoint());

  Field other; // the only shadow loses: its point ends, and Vexx is free as soon as he stands
  std::fill(other.away.begin() + 1, other.away.end(), 1000.0);
  for (std::size_t i = 1; i < other.away.size(); ++i)
    other.solids.SetSolid(i, false);
  game = TileGame::Find(other.level, 2);
  game->Hear("RoundStart");
  for (int i = 0; i < 10; ++i) {
    other.vexx.position = {i % 2 == 0 ? 6.0f : 4.0f, Vexx::kSole, 6};
    other.Update(*game, 0.1f);
  }
  other.Update(*game, 30);
  CHECK(game->TakeEndedPoint() && !game->TakeEndedPoint() && !game->HoldsVexx() && !game->StopsVexx());
}

// Winning all three rounds in sequence (3 -> 2 -> 1 shadows, as in w5_minigame_tdrophar) awards the heart.
static void TestThreeRoundsToHeart() {
  for (int round = 0; round < 3; ++round) {
    Field field;
    std::fill(field.away.begin() + 1, field.away.end(), 1000.0);
    for (std::size_t i = 1; i < field.away.size(); ++i)
      field.solids.SetSolid(i, false);
    auto game = TileGame::Find(field.level, round);
    CHECK(game && game->Shadows().size() == static_cast<std::size_t>(3 - round));
    game->Hear("RoundStart");
    for (int step = 0; step < 12; ++step) {
      field.vexx.position = {step % 2 == 0 ? 6.0f : 4.0f, Vexx::kSole, 6};
      field.Update(*game, 0.1f);
    }
    field.Update(*game, 30);
    const auto result = game->TakeResult();
    CHECK(result && result->isBest && !result->isLast && result->rounds == round + 1);
    game->Hear("nextround");
    CHECK(game->TakeNext() == (round == 2 ? MiniGame::Next::Heart : MiniGame::Next::Round));
  }
}

int main() {
  TestReservedTileAndCollision();
  TestSide();
  TestRottenTile();
  TestBlow();
  for (const float nudge : {0.0f, 0.0001f, 0.0003f, 0.001f})
    TestShadows(nudge);
  TestRound();
  TestFalling();
  TestHold();
  TestThreeRoundsToHeart();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
