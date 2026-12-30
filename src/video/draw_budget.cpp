#include "draw_budget.hpp"

#include <algorithm>
#include <cstdio>

namespace vexxed {
namespace {

// Aurora has 5 MiB for commands and 8 MiB for lists (gfx/resources.hpp). The rest is for effects, water, letters and menus.
constexpr std::size_t kMostCommands = 4 * 1024 * 1024, kMostLists = 7 * 1024 * 1024;

struct Budget {
  std::size_t most, used = 0, wanted = 0; // wanted: with what was left out
};
Budget g_commands{kMostCommands}, g_lists{kMostLists};
unsigned g_frame = 0;

bool Take(Budget& budget, std::size_t bytes) {
  budget.wanted += bytes;
  if (bytes <= budget.most - budget.used) {
    budget.used += bytes;
    return true;
  }
  static bool isTold = false;
  if (!isTold)
    std::fprintf(stderr, "WARNING: there is too much to draw, so some models are missing. A mod probably has too many triangles.\n");
  isTold = true;
  return false;
}

} // namespace

void StartDrawBudget() {
  g_commands.used = g_commands.wanted = g_lists.used = g_lists.wanted = 0;
  ++g_frame;
}

unsigned DrawnFrame() { return g_frame; }

bool TakeCommands(std::size_t bytes) { return Take(g_commands, bytes); }

bool TakeLists(std::size_t bytes) { return Take(g_lists, bytes); }

float DrawnShare() {
  const auto share = [](const Budget& budget) { return static_cast<float>(budget.wanted) / static_cast<float>(budget.most); };
  return std::max(share(g_commands), share(g_lists));
}

} // namespace vexxed
