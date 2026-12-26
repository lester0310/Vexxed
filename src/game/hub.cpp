#include "hub.hpp"

#include "game/heart_choice.hpp"

#include <utility>

namespace vexxed {
namespace {

constexpr char kGame[] = "data\\history\\game.hst";
constexpr char kFrontEnd[] = "data\\history\\frontend.hst";
constexpr int kCanCancel = 17; // of the front end
enum Item { kWorld = 52, kGate = 57, kOpenGate = 76, kWarp = 85, kHeartSelected = 103, kHeartChosen = 106 };

} // namespace

void Hub::Ask(LevelLinks& links, Warp warp) { links.SetSaved(kGame, kWarp, static_cast<int>(warp)); }

void Hub::Prepare(const std::string& level, LevelLinks::SavedValues& saved) {
  *this = {};
  m_isHub = Is(level);
  m_warp = std::exchange(saved[{kGame, kWarp}], 0);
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
  // The menu for the hearts calculates this itself, but only if it hears of a new gate, and here it is opened after that. 0: he stands
  // before the rift that is open, and cannot cancel.
  links.SetSaved(kFrontEnd, kCanCancel, links.Saved(kGame, kGate) - links.Saved(kGame, kOpenGate));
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

} // namespace vexxed
