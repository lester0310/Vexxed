#pragma once

#include "files/game_files.hpp"
#include "files/links.hpp"
#include "game/level_links.hpp"

#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>

namespace vexxed {

constexpr int kTick = 5703; // the sound of a countdown: DefaultTimerSound in ResourceNames.cpp
constexpr char kSaveMenu[] = "data/levels/frontend/memorycard/ingamesave/ingamesave.atr";
constexpr char kGameValues[] = "data\\history\\game.hst";
enum GameValue {
  kLives = 1,
  kHealth = 2,
  kShards = 7,
  kJars = 8,
  kHearts = 9,
  kWorld = 52,
  kTimeOfDay = 67, // 1000 is a whole day. Vexx takes it along from level to level
  kSumoRound = 53,
  kSumoRoundsWon = 54,
  kSumoRoundsLost = 55,
  kPower = 96,
  kMostPower = 97,
  kClawsBurn = 98,
  kNewPower = 115,
};

struct PlacedSolid {
  std::size_t object, number; // in LinkedLevel and in SolidWorld
  bool isGhost;
};

inline float AnyNumber(float low, float high) {
  return low + (high - low) * static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
}

// The names are those of the developers' computers, or begin after "data".
inline std::string LookName(const std::string& model) {
  const std::string clean = CleanFileName(model);
  const std::size_t root = clean.find("data\\");
  return root != std::string::npos ? clean.substr(root) : "data\\" + clean;
}

// Whether the conditions of a link hold in a new game, where all values of the saved game are 0.
inline bool StartsInNewGame(const std::vector<LinkCondition>& conditions, LinkCause::Rule rule) {
  using Rule = LinkCause::Rule;
  std::size_t hold = 0;
  for (const auto& condition : conditions) {
    const auto& values = condition.parameters;
    const bool usesCounters = (values.Bits("f") & 3) != 0;
    if (condition.kind == ConditionKind::History && !usesCounters &&
        TestInteger(values.Integer("c"), 0, values.Integer("v1"), values.Integer("v2")))
      ++hold;
  }
  return conditions.empty() || (rule == Rule::All ? hold == conditions.size() : rule == Rule::Any ? hold > 0 : hold == 0);
}

} // namespace vexxed
