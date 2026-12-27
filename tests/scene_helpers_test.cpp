// Tests small pure helpers in src/scene/game_values.hpp.
#include "scene/game_values.hpp"

#include <cstdio>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { \
    if (!(condition)) { \
      std::printf("Line %d: this is wrong: %s\n", __LINE__, #condition); \
      ++failures; \
    } \
  } while (false)

static void TestLookName() {
  CHECK(LookName("C:\\Dev\\Vexx\\Data\\Actors\\Jinx\\jinx.atr") == "data\\actors\\jinx\\jinx.atr");
  CHECK(LookName("actors/jinx/jinx.atr") == "data\\actors\\jinx\\jinx.atr");
  CHECK(LookName("data/levels/world1/ac1.atr") == "data\\levels\\world1\\ac1.atr");
}

static void TestStartsInNewGame() {
  CHECK(StartsInNewGame({}, LinkCause::Rule::All));

  LinkCondition equalsZero;
  equalsZero.kind = ConditionKind::History;
  equalsZero.parameters.values = {{"c", "", 0}, {"v1", "", 0}, {"v2", "", 0}}; // 0 == 0: true

  LinkCondition greaterThanZero;
  greaterThanZero.kind = ConditionKind::History;
  greaterThanZero.parameters.values = {{"c", "", 4}, {"v1", "", 1}, {"v2", "", 0}}; // 0 > 1: false

  CHECK(StartsInNewGame({equalsZero}, LinkCause::Rule::All));
  CHECK(!StartsInNewGame({greaterThanZero}, LinkCause::Rule::All));
  CHECK(!StartsInNewGame({equalsZero, greaterThanZero}, LinkCause::Rule::All));
  CHECK(StartsInNewGame({equalsZero, greaterThanZero}, LinkCause::Rule::Any));
  CHECK(!StartsInNewGame({equalsZero}, LinkCause::Rule::None));
  CHECK(StartsInNewGame({greaterThanZero}, LinkCause::Rule::None));
}

int main() {
  TestLookName();
  TestStartsInNewGame();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
