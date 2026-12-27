// Optional cheat switches for the port, based on debug flags left in the original GameCube binary
// (see docs/notes/cheats-and-debug-modes.md). Always off at startup and never saved to disk.
#pragma once

namespace vexxed {

struct Cheats {
  bool godMode = false;            // m_bPlayerIsInvincible: ignores damage, falls, and kills
  bool flyMode = false;            // unlocks Fly mode (L+R or N toggle, or Fly Now below)
  bool flyNow = false;             // direct live state for Fly mode when in a level
  bool brainDeadCreatures = false; // m_AllCreaturesAreBrainDead: creatures stand idle
  bool infinitePower = false;      // keeps talon/claw power charged at maximum

  bool operator==(const Cheats&) const = default;
};

} // namespace vexxed
