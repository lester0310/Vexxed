// Stack of active and standby levels (CGame level stack, pending level loads, standby worlds, and CJinxedLevel lifecycle).
//
// Models CGame::PushLevelSoon, PushLevel, PopLevel, RemoveEmptyLevels, FindLevelByFileName, PrepareStandbyLevel,
// MoveLevelToStandby, MovePendingLevelsToStandby, RemoveDeadLevels, Update, RestartLevel, and CLevel / CJinxedLevel
// standby, reload, reset, and per-level time scaling. Without graphics.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

class LevelStack {
public:
  struct Entry {
    std::string file;
    std::string entrance;
    float timeScale = 1.0f;
    bool isUpdated = true;
    bool allowsOthersToUpdate = false;
    bool isStandby = false;
    bool isPendingReload = false;
    bool isDead = false;
    bool isPreparedForPlayer = false;
    std::vector<std::string> standbyChildren;
    std::uint64_t generation = 0; // incremented on Reset / Reload
  };

  struct Pending {
    std::string file;
    std::string entrance;
    bool allowsOthersToUpdate = false;
    bool toStandby = false;
    bool replaceTop = false;
  };

  void PushSoon(Pending request) { m_pending.push_back(std::move(request)); }
  std::size_t PendingCount() const { return m_pending.size(); }
  // Applies queued level pushes (restoring matching standby worlds when available). Returns files newly activated.
  std::vector<std::string> ApplyPending();

  void Push(Entry entry);
  void Pop();
  void RemoveEmpty();
  void RemoveDead();

  Entry* FindByFile(std::string_view file);
  const Entry* FindByFile(std::string_view file) const;
  Entry* Top() { return m_active.empty() ? nullptr : &m_active.back(); }
  const Entry* Top() const { return m_active.empty() ? nullptr : &m_active.back(); }
  const std::vector<Entry>& Active() const { return m_active; }
  const std::vector<Entry>& Standby() const { return m_standby; }

  // Standby world management (CGame::PrepareStandbyLevel / MoveLevelToStandby / MovePendingLevelsToStandby / CLevel::SetStandby)
  bool PrepareStandby(std::string_view file);
  bool MoveToStandby(std::string_view file);
  std::size_t MovePendingToStandby();
  bool RestoreFromStandby(std::string_view file);
  void AddStandbyChild(std::string_view parent, std::string child);

  // Per-level lifecycle (CLevel::Reset / Reload / Update, CJinxedLevel::PrepareForPlayerEntry / PrepareForLevelLoad, CGame::RestartLevel)
  bool PrepareForPlayerEntry(std::string_view file);
  bool PrepareForLevelLoad(std::string_view file, std::string_view targetFile);
  bool Reset(std::string_view file);
  bool Reload(std::string_view file);
  bool RestartLevel(std::string_view file, std::string_view entrance = {});
  void SetTimeScale(std::string_view file, float scale);

  // Returns indices into Active() that should update this frame (top down, stopping after the first level that forbids others).
  struct UpdateStep {
    std::size_t index;
    float scaledSeconds;
  };
  std::vector<UpdateStep> LevelsToUpdate(float seconds) const;

private:
  static bool SameFile(std::string_view a, std::string_view b);
  std::vector<Entry> m_active;
  std::vector<Entry> m_standby;
  std::vector<Pending> m_pending;
};

} // namespace vexxed
