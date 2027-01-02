// What the hub ("gate_beta", between the worlds) and the game say to each other through saved values. The links of the hub do nearly
// everything themselves; what is here is only what the original gets by keeping several levels in memory. See docs/notes/hub.md.
#pragma once

#include "game/level_links.hpp"

#include <functional>
#include <string>

namespace vexxed {

class Hub {
public:
  static constexpr char kLevel[] = "data\\levels\\world4\\gate_beta\\gate_beta.atr";
  static bool Is(const std::string& level) { return level == kLevel; }

  static int WorldOf(const std::string& level); // 1 to 9 for the level of a world, else 0

  const std::string& Level() const { return m_level; } // the one that was prepared

  // Before a level is loaded with these values. The links of the hub must still hear some of them change, so they are kept back.
  void Prepare(const std::string& level, LevelLinks::SavedValues& saved);
  // Once a frame, after the links. Returns true if Vexx must go to the hub now. `share`: LevelReactions::ShareSaved
  bool Update(LevelLinks& links, const std::function<void(const LevelLinks::SavedValues&)>& share);

  // The links ask for the hub like this. Values of the item kWarp
  enum class Warp { None, WithHeart, Alone };
  static void Ask(LevelLinks& links, Warp warp);
  static Warp Asked(const LevelLinks& links);
  static bool AskWithHeart(LevelLinks& links); // only if he carries a new heart; returns whether he does

  // One of the six rooms of the cube below the pyramid. The hall with the cube waits as it was while Vexx is in one.
  static bool IsCubeRoom(const std::string& level);

  // Where Vexx wakes up when he dies in this level; empty: at its start. CPlayerObject::DeathAdvance
  static std::string LevelAfterDeath(const std::string& level);

private:
  std::string m_level;
  bool m_isHub = false;
  int m_updates = 0;
  int m_warp = 0;     // how he comes here; 0: through a rift, or he was here at the start
  bool m_isOpen = false; // a rift was open when he left
};

} // namespace vexxed
