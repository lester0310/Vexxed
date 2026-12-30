#include "hub.hpp"

#include "files/custom_worlds.hpp"
#include "files/tree_archive.hpp"
#include "game/heart_choice.hpp"

#include <algorithm>
#include <iterator>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

constexpr char kGame[] = "data\\history\\game.hst";
enum Item { kWorld = 52, kGate = 57, kOpenGate = 76, kWarp = 85, kNewHeart = 56, kHeartSelected = 103, kHeartChosen = 106 };

// The nine worlds, by the names of their files (lbl_802A7910)
constexpr std::string_view kWorldLevels[] = {"ac1.atr", "dragonsreach.atr", "ac3.atr", "castle_interior.atr", "lower_island.atr",
                                             "daggercrag.atr", "world3_ext.atr", "world6.atr", "level3.atr"};

} // namespace

int Hub::WorldOf(const std::string& level) {
  const std::string_view file = std::string_view(level).substr(level.find_last_of('\\') + 1);
  const auto found = std::find(std::begin(kWorldLevels), std::end(kWorldLevels), file);
  return found == std::end(kWorldLevels) ? 0 : static_cast<int>(found - std::begin(kWorldLevels)) + 1;
}

void Hub::Ask(LevelLinks& links, Warp warp) { links.SetSaved(kGame, kWarp, static_cast<int>(warp)); }

Hub::Warp Hub::Asked(const LevelLinks& links) { return static_cast<Warp>(links.Saved(kGame, kWarp)); }

bool Hub::AskWithHeart(LevelLinks& links) {
  if (links.Saved(kGame, kNewHeart) == 0)
    return false;
  Ask(links, Warp::WithHeart);
  return true;
}

void Hub::Prepare(const std::string& level, LevelLinks::SavedValues& saved) {
  *this = {};
  m_level = level;
  m_isHub = Is(level);
  m_warp = std::exchange(saved[{kGame, kWarp}], 0);
  if (const int world = WorldOf(level)) // CJinxedLevel::Update: a world says which one it is. Its page of the diary needs this.
    saved[{kGame, kWorld}] = world;
  if (IsCustomWorld(level)) { // it has a saved game of its own, so the numbers of the first world are free there
    saved[{kGame, kWorld}] = 1;
    saved[{kGame, kNewHeart}] = 0; // no hub takes it from him
  }
  int &open = saved[{kGame, kOpenGate}], &chosen = saved[{kGame, kHeartChosen}];
  if (!m_isHub || chosen == 0 || open < 1 || open > hearts::kWorlds)
    return;
  // The original never forgets the hub, so this rift would still be there. Here its links open it again, as if he had just chosen.
  m_isOpen = true;
  saved[{kGame, kGate}] = std::exchange(open, 0);
  chosen = 0;
}

bool Hub::Update(LevelLinks& links, const std::function<void(const LevelLinks::SavedValues&)>& share) {
  if (!m_isHub) {
    if (const int world = links.Saved(kGame, kWorld); world >= 1 && world <= hearts::kWorlds) // the links of "admin"
      links.SetSaved(hearts::kWorldsSeenFile, world, 1);
    return links.Saved(kGame, kWarp) != 0;
  }
  constexpr int kReady = 3; // the links of the start are done
  if (++m_updates == kReady) {
    auto values = links.Saved();
    if (m_warp != 0)
      values[{kGame, kWarp}] = m_warp;
    else
      values[{kGame, kWorld}] = 10;
    if (m_isOpen)
      values[{kGame, kHeartSelected}] = 1;
    share(values);
  }
  if (m_updates >= kReady)
    links.SetSaved(kGame, kWarp, 0); // or the links would not hear it the next time
  return false;
}

std::string Hub::LevelAfterDeath(const std::string& level) {
  // The six levels that turn: all six can be reached from the hall below the pyramid.
  static constexpr std::string_view kBefore = "\\escher_", kAfter = ".atr";
  const std::string name = CleanFileName(level);
  const std::size_t at = name.rfind(kBefore), number = at + kBefore.size();
  const bool isOne = at != std::string::npos && name.size() == number + 1 + kAfter.size() && name.ends_with(kAfter) && name[number] >= '1' && name[number] <= '6';
  return isOne ? "data\\levels\\world5\\final\\level3\\pyramid_below\\pyramid_below.atr" : "";
}

} // namespace vexxed
