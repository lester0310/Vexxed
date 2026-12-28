#include "draw_budget.hpp"

#include <cstdio>

namespace vexxed {
namespace {

// Aurora has 5 MiB for commands and 8 MiB for lists (gfx/resources.hpp). The rest is for effects, water, letters and menus.
constexpr std::size_t kMostCommands = 4 * 1024 * 1024, kMostLists = 7 * 1024 * 1024;

std::size_t g_commands = 0, g_lists = 0;
unsigned g_frame = 0;

bool Take(std::size_t& used, std::size_t most, std::size_t bytes) {
  if (bytes <= most - used) {
    used += bytes;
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
  g_commands = g_lists = 0;
  ++g_frame;
}

unsigned DrawnFrame() { return g_frame; }

bool TakeCommands(std::size_t bytes) { return Take(g_commands, kMostCommands, bytes); }

bool TakeLists(std::size_t bytes) { return Take(g_lists, kMostLists, bytes); }

} // namespace vexxed
