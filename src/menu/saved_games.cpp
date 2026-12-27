#include "saved_games.hpp"

#include "files/tree_archive.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>

namespace vexxed {
namespace {

constexpr char kCard[] = "data\\history\\memoryunit.hst", kOptions[] = "data\\history\\options.hst";
constexpr char kHearts[] = "data\\history\\hearts.hst";
constexpr char kTitle[] = "Vexxed saved game 1";
constexpr int kGames = 4;
// Numbers of memoryunit.hst
constexpr int kFirstSlot = 2, kCurrentSlot = 10, kSavedGames = 11, kBlocksNeeded = 13; // 16 belongs to the menus alone
constexpr int kHeartItems = 81, kFirstHeartCount = 20;
constexpr int kLanguageItem = 6; // of the options: the original does not load it

// Nothing if the file is damaged.
std::optional<SavedGames::Values> Parse(const std::string& text) {
  std::istringstream in(text);
  std::string line, file;
  if (!std::getline(in, line) || line != kTitle)
    return std::nullopt;
  SavedGames::Values values;
  while (std::getline(in, line)) {
    if (line == "end")
      return values;
    std::istringstream words(line);
    int item = 0, value = 0;
    if (!(words >> file >> item >> value))
      return std::nullopt;
    values[{file, item}] = value;
  }
  return std::nullopt; // it was cut off
}

} // namespace

SavedGames::SavedGames(std::map<std::string, SavedValueList> lists, std::filesystem::path folder, Console console)
    : m_lists(std::move(lists)), m_folder(std::move(folder)), m_console(console) {}

SavedGames::Values SavedGames::FirstValues() const {
  Values values;
  for (const auto& [file, list] : m_lists)
    for (const auto& [item, value] : list)
      if (value.first != 0)
        values[{file, item}] = value.first;
  return values;
}

SavedGames::Values SavedGames::PassingValues() const {
  Values values;
  for (const auto& [file, list] : m_lists)
    for (const auto& [item, value] : list)
      if (item != 0 && !value.isSaved && !value.isLasting) // 0 means the whole file
        values[{file, item}] = value.first;
  return values;
}

// Only these names, so that a link can never reach another file.
bool SavedGames::IsSaved(const std::string& name) const {
  return name == "options" || (name.size() == 5 && name.starts_with("game") && name[4] >= '0' && name[4] < '0' + kGames);
}

std::optional<std::string> SavedGames::ReadFile(const std::string& name) const {
  if (m_folder.empty()) {
    const auto found = m_memory.find(name);
    return found == m_memory.end() ? std::nullopt : std::optional(found->second);
  }
  std::ifstream file(m_folder / (name + ".txt"), std::ios::binary);
  if (!file)
    return std::nullopt;
  return std::string{std::istreambuf_iterator<char>(file), {}};
}

// Into a new file first, so that the old one stays if this fails.
bool SavedGames::WriteFile(const std::string& name, const std::string& text) {
  if (m_folder.empty()) {
    m_memory[name] = text;
    return true;
  }
  std::error_code error;
  std::filesystem::create_directories(m_folder, error);
  const auto place = m_folder / (name + ".txt"), fresh = m_folder / (name + ".new");
  {
    std::ofstream file(fresh, std::ios::binary);
    if (!(file << text) || !file.flush())
      return false;
  }
  std::filesystem::rename(fresh, place, error);
  return !error;
}

std::uint32_t SavedGames::Save(const std::string& name, const Values& values) {
  std::ostringstream out;
  out << kTitle << '\n';
  const bool isOptions = name == "options";
  for (const auto& [file, list] : m_lists) {
    if (isOptions != (file == kOptions))
      continue;
    for (const auto& [item, value] : list) {
      if (!isOptions && !value.isSaved)
        continue;
      const auto found = values.find({file, item});
      if (const int now = found == values.end() ? 0 : found->second; now != value.first)
        out << file << ' ' << item << ' ' << now << '\n';
    }
  }
  out << "end\n"; // so that a file that was cut off is noticed
  return WriteFile(name, out.str()) ? kWorked : kFailed;
}

int SavedGames::CountHearts(int game) const {
  const auto text = ReadFile("game" + std::to_string(game));
  if (!text)
    return -1;
  const auto values = Parse(*text);
  return !values ? 0 : static_cast<int>(std::count_if(values->begin(), values->end(), [](const auto& entry) {
    return entry.first.first == kHearts && entry.first.second >= 1 && entry.first.second <= kHeartItems && entry.second != 0;
  }));
}

std::uint32_t SavedGames::Load(const std::string& name, Values& values) const {
  const auto text = ReadFile(name);
  if (!text)
    return kNoFile;
  const auto loaded = Parse(*text);
  if (!loaded)
    return kDamaged;
  const bool isOptions = name == "options";
  if (!isOptions)
    for (auto& [key, value] : values)
      if (key.first.ends_with(".atr")) // LevelLinks::InstanceValue: what Vexx took in the game before
        value = 0;
  // What is not in the file is as in a new game. Numbers that this version does not save are left out.
  for (const auto& [listName, list] : m_lists) {
    if (isOptions != (listName == kOptions))
      continue;
    for (const auto& [item, value] : list) {
      if (isOptions ? item == kLanguageItem : !value.isSaved)
        continue;
      const auto found = loaded->find({listName, item});
      values[{listName, item}] = found == loaded->end() ? value.first : found->second;
    }
  }
  return kWorked;
}

std::optional<SavedGames::Answer> SavedGames::Handle(const LinkParameters& event, Values& values) {
  enum Action { kSave, kLoad, kDelete, kCheckSpace, kFormat, kFind };
  const int action = event.Integer("a");
  if (action < kSave || action > kFind)
    return std::nullopt;
  std::string name = CleanFileName(event.Text("fnam"));
  if (const std::size_t end = name.find("new"); end != std::string::npos) // "game0new"
    name.resize(end);
  std::uint32_t result = kWorked;
  if (action == kSave)
    result = IsSaved(name) ? Save(name, values) : kFailed;
  else if (action == kLoad)
    result = IsSaved(name) ? Load(name, values) : kNoFile;
  else if (action == kFind)
    result = IsSaved(name) && ReadFile(name) ? kWorked : kNoFile;
  else if (action == kDelete && IsSaved(name)) {
    m_memory.erase(name);
    if (!m_folder.empty()) {
      std::error_code error;
      std::filesystem::remove(m_folder / (name + ".txt"), error);
      result = error ? kFailed : kWorked;
    }
  }
  // kFormat: a folder needs none, and nothing should be lost.

  if ((action == kSave || action == kLoad) && result == kWorked && name.starts_with("game"))
    values[{kCard, kCurrentSlot}] = name[4] - '0';
  int games = 0;
  for (int i = 0; i < kGames; ++i) {
    const bool exists = ReadFile("game" + std::to_string(i)).has_value();
    values[{kCard, kFirstSlot + i}] = exists;
    values[{kCard, kFirstHeartCount + i}] = CountHearts(i);
    games += exists;
  }
  values[{kCard, kSavedGames}] = games;
  values[{kCard, kBlocksNeeded}] = 0;
  if (m_console == Console::Xbox && result != kWorked)
    result = kXboxError;
  return Answer{1u << action, result};
}

} // namespace vexxed
