#include "saved_games.hpp"

#include "files/tree_archive.hpp"

#include <algorithm>
#include <bit>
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

constexpr int kFirstOwnHeart = 101; // from here on, they are of mods that put more hearts into the levels of the game. No list has them.
constexpr char kGameValues[] = "data\\history\\game.hst";
constexpr int kLives = 1, kHealth = 2;

bool IsOwnHeart(const SavedGames::Values::key_type& key) { return key.second >= kFirstOwnHeart && key.first == kHearts; }

std::string WorldFile(const std::string& name) { return "worlds/" + name; }

struct ParsedSave {
  SavedGames::Values values;
  double playedTime = 0;
};

// Nothing if the file is damaged.
std::optional<ParsedSave> Parse(const std::string& text) {
  std::istringstream in(text);
  std::string line, file;
  if (!std::getline(in, line) || line != kTitle)
    return std::nullopt;
  ParsedSave out;
  while (std::getline(in, line)) {
    if (line == "end")
      return out;
    std::istringstream words(line);
    if (!(words >> file))
      return std::nullopt;
    if (file == "played-time") {
      double seconds = 0;
      if (!(words >> seconds) || seconds < 0)
        return std::nullopt;
      out.playedTime = seconds;
      continue;
    }
    int item = 0, value = 0;
    if (!(words >> item >> value))
      return std::nullopt;
    out.values[{file, item}] = value;
  }
  return std::nullopt; // it was cut off
}

} // namespace

SavedGames::SavedGames(std::map<std::string, SavedValueList> lists, std::filesystem::path folder, Console console, bool ps2Prototype)
    : m_lists(std::move(lists)), m_folder(std::move(folder)), m_console(console), m_ps2Prototype(console == Console::PlayStation2 && ps2Prototype) {}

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
  const auto place = m_folder / (name + ".txt"), fresh = m_folder / (name + ".new");
  std::filesystem::create_directories(place.parent_path(), error);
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
  for (const auto& [key, value] : values)
    if (!isOptions && IsOwnHeart(key) && value != 0)
      out << key.first << ' ' << key.second << ' ' << value << '\n';
  if (!isOptions && m_playedTime > 0)
    out << "played-time " << m_playedTime << '\n';
  out << "end\n"; // so that a file that was cut off is noticed
  return WriteFile(name, out.str()) ? kWorked : kFailed;
}

int SavedGames::CountHearts(int game) const {
  const auto text = ReadFile("game" + std::to_string(game));
  if (!text)
    return -1;
  const auto parsed = Parse(*text);
  return !parsed ? 0 : static_cast<int>(std::count_if(parsed->values.begin(), parsed->values.end(), [](const auto& entry) {
    return entry.first.first == kHearts && entry.first.second >= 1 && entry.first.second <= kHeartItems && entry.second != 0;
  }));
}

std::uint32_t SavedGames::Load(const std::string& name, Values& values) const {
  const auto text = ReadFile(name);
  if (!text)
    return kNoFile;
  const auto parsed = Parse(*text);
  if (!parsed)
    return kDamaged;
  const bool isOptions = name == "options";
  if (!isOptions) {
    m_playedTime = parsed->playedTime;
    for (auto& [key, value] : values)
      if (key.first.ends_with(".atr") || IsOwnHeart(key)) // LevelLinks::InstanceValue: what Vexx took in the game before
        value = 0;
    for (const auto& [key, value] : parsed->values)
      if (IsOwnHeart(key))
        values[key] = value;
  }
  // What is not in the file is as in a new game. Numbers that this version does not save are left out.
  for (const auto& [listName, list] : m_lists) {
    if (isOptions != (listName == kOptions))
      continue;
    for (const auto& [item, value] : list) {
      if (isOptions ? item == kLanguageItem : !value.isSaved)
        continue;
      const auto found = parsed->values.find({listName, item});
      values[{listName, item}] = found == parsed->values.end() ? value.first : found->second;
    }
  }
  return kWorked;
}

SavedGames::Values SavedGames::EnterWorld(const std::string& name, const Values& now) {
  Values campaign = LeaveWorld(now); // if he comes from another world
  m_campaign = {std::move(campaign), m_playedTime};
  m_world = name;
  m_playedTime = 0;
  Values values = FirstValues();
  Load(WorldFile(name), values);
  for (const int item : {kLives, kHealth}) { // he begins each visit with all of them
    const auto list = m_lists.find(kGameValues);
    if (list != m_lists.end() && list->second.contains(item))
      values[{kGameValues, item}] = list->second.at(item).first;
  }
  for (const auto& [key, value] : now)
    if (key.first == kOptions || key.first == kCard)
      values[key] = value;
    else
      values.try_emplace(key, 0); // who still has the values of the campaign must hear that these are gone
  return values;
}

SavedGames::Values SavedGames::LeaveWorld(const Values& now) {
  if (m_world.empty())
    return now;
  m_world.clear();
  m_playedTime = m_campaign.second;
  Values values = std::move(m_campaign.first);
  m_campaign = {};
  for (const auto& [key, value] : now)
    if (key.first == kOptions)
      values[key] = value;
    else
      values.try_emplace(key, 0); // who still has the values of the world must hear that these are gone
  return values;
}

bool SavedGames::SaveWorld(const Values& values) { return !m_world.empty() && Save(WorldFile(m_world), values) == kWorked; }

int SavedGames::CountWorldHearts(const std::string& name, const std::set<int>& hearts) const {
  const auto text = ReadFile(WorldFile(name));
  const auto parsed = text ? Parse(*text) : std::nullopt;
  return !parsed ? 0 : static_cast<int>(std::count_if(hearts.begin(), hearts.end(), [&](int heart) {
    const auto found = parsed->values.find({kHearts, heart});
    return found != parsed->values.end() && found->second != 0;
  }));
}

void SavedGames::EraseWorld(const std::string& name) {
  m_memory.erase(WorldFile(name));
  std::error_code ignored;
  if (!m_folder.empty())
    std::filesystem::remove(m_folder / (WorldFile(name) + ".txt"), ignored);
}

// Imports a big-endian GameCube CMascotSavedGame binary payload (optional 64-byte .gci header skipped if magic "GJXP" is present).
bool SavedGames::ImportOriginalSave(const std::vector<std::uint8_t>& data, Values& values) const {
  std::size_t offset = 0;
  if (data.size() >= 64 && data[0] == 'G' && data[1] == 'J' && data[2] == 'X')
    offset = 64;
  constexpr std::size_t kHeader = 16; // version (4), checksum (4), playedTime f32 (4), count u32 (4)
  if (data.size() < offset + kHeader)
    return false;
  const auto read32 = [&](std::size_t at) -> std::uint32_t {
    return (static_cast<std::uint32_t>(data[at]) << 24) | (static_cast<std::uint32_t>(data[at + 1]) << 16) |
           (static_cast<std::uint32_t>(data[at + 2]) << 8) | static_cast<std::uint32_t>(data[at + 3]);
  };
  const float played = std::bit_cast<float>(read32(offset + 8));
  const std::uint32_t count = read32(offset + 12);
  if (!(played >= 0) || !std::isfinite(played) || count > 65536)
    return false;
  std::size_t cursor = offset + kHeader;
  std::vector<std::pair<std::string, int>> ordered;
  for (const auto& [listName, list] : m_lists)
    if (listName != kOptions)
      for (const auto& [item, info] : list)
        if (info.isSaved)
          ordered.emplace_back(listName, item);
  if (data.size() < cursor + static_cast<std::size_t>(count) * 4)
    return false;
  m_playedTime = played;
  for (std::size_t i = 0; i < std::min<std::size_t>(count, ordered.size()); ++i, cursor += 4)
    values[ordered[i]] = static_cast<std::int32_t>(read32(cursor));
  return true;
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
  if (!m_world.empty() && name != "options") // the four games belong to the campaign
    result = action == kSave ? (SaveWorld(values) ? kWorked : kFailed) : action == kLoad || action == kFind || action == kDelete ? kNoFile : kWorked;
  else if (action == kSave)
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

  if ((action == kSave || action == kLoad) && result == kWorked && m_world.empty() && name.starts_with("game"))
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
  // The November boot sequence waits for bit zero when there are no saved options.
  if (m_ps2Prototype && name == "options" && result == kNoFile)
    result = 1;
  if (m_console == Console::Xbox)
    result = result == kWorked ? kWorked | kXboxWorked : kXboxError;
  return Answer{1u << action, result};
}

} // namespace vexxed
