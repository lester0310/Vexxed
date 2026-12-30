#include "custom_worlds.hpp"

#include "mods.hpp"
#include "text_document.hpp"
#include "tree_archive.hpp"

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <utility>

namespace vexxed {
namespace {

namespace fs = std::filesystem;

constexpr std::string_view kEnding = ".atr";

void FindHearts(const TextDocument& list, std::set<int>& out) {
  int shards = 0;
  for (const TextNode& object : list.parts) {
    if (CleanFileName(object.text).ends_with("\\shards.atr"))
      ++shards;
    const TextNode* const settings = object.Find("actor_variables");
    const TextNode *const file = settings ? settings->Find("a_hif") : nullptr, *const item = settings ? settings->Find("a_hii") : nullptr;
    if (file && item && item->Number() > 0 && CleanFileName(file->Text()).ends_with("\\hearts.hst"))
      out.insert(static_cast<int>(item->Number()));
  }
  if (shards >= kShardsForHeart)
    out.insert(kShardHeart);
}

} // namespace

bool IsCustomWorld(std::string_view level) { return level.starts_with(kCustomLevels) && level.ends_with(kEnding); }

std::string CustomWorldKey(const std::string& level) {
  const std::size_t start = level.rfind('\\') + 1;
  return level.substr(start, level.size() - start - kEnding.size());
}

std::string WorldPictureName(const std::string& level) { return level.substr(0, level.rfind('\\') + 1) + "picture.png"; }

bool LeavesWorld(const std::string& from, const std::string& to) {
  const bool wasWorld = IsCustomWorld(from), isWorld = IsCustomWorld(to);
  return wasWorld != isWorld || (isWorld && CustomWorldKey(from) != CustomWorldKey(to));
}

CustomWorld ReadCustomWorld(GameFiles& files, const std::string& level) {
  CustomWorld out;
  out.level = level;
  std::string ignored;
  if (const auto data = files.Read(level, ignored))
    if (const auto text = TextDocument::Read(*data, ignored))
      for (const TextNode& part : text->parts)
        VisitNamed(part, kTitleVariable, [&](const TextNode& title) { out.title = title.Text(); });
  if (out.title.empty()) { // "my-world"
    out.title = CustomWorldKey(level);
    std::replace(out.title.begin(), out.title.end(), '-', ' ');
    if (!out.title.empty() && out.title[0] >= 'a' && out.title[0] <= 'z')
      out.title[0] = static_cast<char>(out.title[0] - 'a' + 'A');
  }
  if (const auto data = files.Read(level.substr(0, level.size() - kEnding.size()) + ".ati", ignored))
    if (const auto list = TextDocument::Read(*data, ignored))
      FindHearts(*list, out.hearts);
  for (auto folder = files.ModFolders().rbegin(); folder != files.ModFolders().rend(); ++folder) {
    std::error_code problem;
    if (const auto path = ResolveModPath(*folder, level); path && fs::is_regular_file(*path, problem)) {
      const ModInfo mod = ReadModInfo(*folder);
      out.author = mod.author;
      out.description = mod.description;
      break;
    }
  }
  return out;
}

std::vector<CustomWorld> FindCustomWorlds(GameFiles& files) {
  std::set<std::string> levels;
  for (const fs::path& mod : files.ModFolders()) {
    std::error_code problem;
    for (fs::directory_iterator at(mod / "data" / "levels" / "custom", problem), end; !problem && at != end; at.increment(problem)) {
      const std::string name = PathToText(at->path().filename());
      const std::string level = std::string(kCustomLevels) + name + "\\" + name + std::string(kEnding);
      std::error_code ignored;
      if (level == CleanFileName(level) && fs::is_regular_file(at->path() / TextToPath(name + std::string(kEnding)), ignored))
        levels.insert(level);
    }
  }
  std::vector<CustomWorld> out;
  for (const std::string& level : levels)
    out.push_back(ReadCustomWorld(files, level));
  std::stable_sort(out.begin(), out.end(), [](const CustomWorld& a, const CustomWorld& b) { return a.title < b.title; });
  return out;
}

} // namespace vexxed
