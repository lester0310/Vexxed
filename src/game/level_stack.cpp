#include "level_stack.hpp"

#include "files/links.hpp"

#include <algorithm>

namespace vexxed {

bool LevelStack::SameFile(std::string_view a, std::string_view b) {
  return SameFileName(a, b);
}

void LevelStack::Push(Entry entry) {
  entry.isStandby = false;
  m_active.push_back(std::move(entry));
}

void LevelStack::Pop() {
  if (!m_active.empty())
    m_active.pop_back();
}

void LevelStack::RemoveEmpty() {
  std::erase_if(m_active, [](const Entry& e) { return e.file.empty(); });
  std::erase_if(m_standby, [](const Entry& e) { return e.file.empty(); });
}

void LevelStack::RemoveDead() {
  std::erase_if(m_active, [](const Entry& e) { return e.isDead; });
  std::erase_if(m_standby, [](const Entry& e) { return e.isDead; });
}

LevelStack::Entry* LevelStack::FindByFile(std::string_view file) {
  for (auto it = m_active.rbegin(); it != m_active.rend(); ++it)
    if (SameFile(it->file, file))
      return &*it;
  for (Entry& e : m_standby)
    if (SameFile(e.file, file))
      return &e;
  return nullptr;
}

const LevelStack::Entry* LevelStack::FindByFile(std::string_view file) const {
  return const_cast<LevelStack*>(this)->FindByFile(file);
}

std::vector<std::string> LevelStack::ApplyPending() {
  std::vector<std::string> activated;
  const auto requests = std::exchange(m_pending, {});
  for (const Pending& req : requests) {
    if (req.file.empty())
      continue;
    if (req.toStandby) {
      if (!FindByFile(req.file)) {
        Entry entry;
        entry.file = req.file;
        entry.entrance = req.entrance;
        entry.isStandby = true;
        entry.isUpdated = false;
        m_standby.push_back(std::move(entry));
      }
      continue;
    }
    if (req.replaceTop && !m_active.empty())
      m_active.pop_back();
    if (RestoreFromStandby(req.file)) {
      if (Entry* top = Top()) {
        if (!req.entrance.empty())
          top->entrance = req.entrance;
        top->allowsOthersToUpdate = req.allowsOthersToUpdate;
      }
    } else {
      Entry entry;
      entry.file = req.file;
      entry.entrance = req.entrance;
      entry.allowsOthersToUpdate = req.allowsOthersToUpdate;
      m_active.push_back(std::move(entry));
    }
    activated.push_back(req.file);
  }
  return activated;
}

bool LevelStack::PrepareStandby(std::string_view file) {
  Entry* entry = FindByFile(file);
  if (!entry)
    return false;
  entry->isPendingReload = true;
  entry->isUpdated = false;
  return true;
}

bool LevelStack::MoveToStandby(std::string_view file) {
  const auto it = std::find_if(m_active.begin(), m_active.end(), [&](const Entry& e) { return SameFile(e.file, file); });
  if (it == m_active.end())
    return false;
  Entry moved = std::move(*it);
  m_active.erase(it);
  moved.isStandby = true;
  moved.isUpdated = false;
  m_standby.push_back(std::move(moved));
  return true;
}

std::size_t LevelStack::MovePendingToStandby() {
  std::size_t moved = 0;
  for (auto it = m_active.begin(); it != m_active.end();) {
    if (it->isPendingReload) {
      Entry e = std::move(*it);
      it = m_active.erase(it);
      e.isStandby = true;
      e.isUpdated = false;
      m_standby.push_back(std::move(e));
      ++moved;
    } else {
      ++it;
    }
  }
  return moved;
}

bool LevelStack::RestoreFromStandby(std::string_view file) {
  const auto it = std::find_if(m_standby.begin(), m_standby.end(), [&](const Entry& e) { return SameFile(e.file, file); });
  if (it == m_standby.end())
    return false;
  Entry restored = std::move(*it);
  m_standby.erase(it);
  restored.isStandby = false;
  restored.isUpdated = true;
  restored.isPendingReload = false;
  m_active.push_back(std::move(restored));
  return true;
}

void LevelStack::AddStandbyChild(std::string_view parent, std::string child) {
  if (Entry* entry = FindByFile(parent); entry && !child.empty()) {
    if (std::none_of(entry->standbyChildren.begin(), entry->standbyChildren.end(),
                     [&](const std::string& existing) { return SameFile(existing, child); }))
      entry->standbyChildren.push_back(std::move(child));
  }
}

bool LevelStack::PrepareForPlayerEntry(std::string_view file) {
  Entry* entry = FindByFile(file);
  if (!entry)
    return false;
  entry->isPreparedForPlayer = true;
  entry->isUpdated = true;
  entry->isPendingReload = false;
  return true;
}

bool LevelStack::PrepareForLevelLoad(std::string_view file, std::string_view targetFile) {
  Entry* entry = FindByFile(file);
  if (!entry)
    return false;
  AddStandbyChild(file, std::string(targetFile));
  return true;
}

bool LevelStack::Reset(std::string_view file) {
  Entry* entry = FindByFile(file);
  if (!entry)
    return false;
  ++entry->generation;
  entry->timeScale = 1.0f;
  entry->isPendingReload = false;
  return true;
}

bool LevelStack::Reload(std::string_view file) {
  Entry* entry = FindByFile(file);
  if (!entry)
    return false;
  ++entry->generation;
  entry->isPendingReload = false;
  entry->isStandby = false;
  entry->isUpdated = true;
  return true;
}

bool LevelStack::RestartLevel(std::string_view file, std::string_view entrance) {
  Entry* entry = FindByFile(file);
  if (!entry)
    return false;
  if (!entrance.empty())
    entry->entrance = std::string(entrance);
  return Reload(file);
}

void LevelStack::SetTimeScale(std::string_view file, float scale) {
  if (Entry* entry = FindByFile(file))
    entry->timeScale = std::max(scale, 0.0f);
}

std::vector<LevelStack::UpdateStep> LevelStack::LevelsToUpdate(float seconds) const {
  std::vector<UpdateStep> steps;
  for (std::size_t i = m_active.size(); i > 0; --i) {
    const Entry& e = m_active[i - 1];
    if (e.isUpdated && !e.isDead && !e.isStandby)
      steps.push_back({i - 1, seconds * e.timeScale});
    if (!e.allowsOthersToUpdate)
      break;
  }
  return steps;
}

} // namespace vexxed
