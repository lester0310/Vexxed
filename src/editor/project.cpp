#include "project.hpp"

#include "own_models.hpp"
#include "world.hpp"
#include "world_objects.hpp"

#include "files/level_changes.hpp"
#include "files/mods.hpp"
#include "files/tree_archive.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace vexxed::editor {
namespace {

using nlohmann::json;
namespace fs = std::filesystem;

constexpr int kFormat = 1;
constexpr char kMade[] = "vexxed-editor.json"; // lists what an export has written

bool PathInFolder(const fs::path& folder, const std::string& name, fs::path& out) {
  out = folder;
  std::size_t start = 0;
  const std::string clean = CleanFileName(name);
  while (start <= clean.size()) {
    const std::size_t end = std::min(clean.find('\\', start), clean.size());
    const std::string part = clean.substr(start, end - start);
    if (part.empty() || part == "." || part == ".." || part.find_first_of("/:") != std::string::npos)
      return false;
    out /= TextToPath(part);
    start = end + 1;
  }
  return true;
}

std::vector<std::uint8_t> ToBytes(const std::string& text) { return {text.begin(), text.end()}; }

} // namespace

json ChangesOf(const LevelDocument& document) {
  json changed = json::array(), removed = json::array(), added = json::array();
  const auto about = [](const Entry& entry) {
    return json{{"entry", entry.key}, {"id", IdOf(*entry.node)}, {"name", WriteBytes(NameOf(*entry.node))}};
  };
  for (const Entry& entry : document.Originals()) {
    const NodePtr now = document.Find(entry.key);
    if (!now) {
      removed.push_back(about(entry));
    } else if (now != entry.node && *now != *entry.node) {
      json one = about(entry);
      one["changes"] = CompareNodes(*entry.node, *now);
      changed.push_back(std::move(one));
    }
  }
  for (const Entry& entry : document.All()) {
    if (entry.key >= document.Originals().size())
      added.push_back(WriteNode(*entry.node));
  }
  return {{"original", document.OriginalSum()}, {"changed", std::move(changed)}, {"removed", std::move(removed)}, {"added", std::move(added)}};
}

bool ApplyChanges(const json& changes, LevelDocument& document, std::string& error) {
  try {
    if (changes.at("original").get<std::uint32_t>() != document.OriginalSum()) {
      error = "it was made with another version of the game";
      return false;
    }
    Entries entries = document.Originals();
    for (const json& one : changes.at("changed")) {
      Entry& entry = entries.at(one.at("entry").get<std::size_t>());
      auto node = std::make_shared<TextNode>(*entry.node);
      for (const json& change : one.at("changes")) {
        TextNode* at = node.get();
        for (const std::size_t i : change.at("at").get<std::vector<std::size_t>>())
          at = &at->parts.at(i);
        TextNode part = ReadNode(change.at("part"));
        *at = std::move(part);
      }
      entry.node = std::move(node);
    }
    for (const json& one : changes.at("removed"))
      std::erase_if(entries, [key = one.at("entry").get<Key>()](const Entry& entry) { return entry.key == key; });
    for (const json& one : changes.at("added"))
      entries.push_back({static_cast<Key>(-1), std::make_shared<const TextNode>(ReadNode(one))});
    document.Restore(std::move(entries));
    return true;
  } catch (const std::exception&) {
    error = "it is damaged";
    return false;
  }
}

bool Project::IsChanged() const {
  return std::any_of(levels.begin(), levels.end(), [](const auto& level) { return level.second.document.IsChanged(); });
}

std::string Project::Write() const {
  json out{{"format", kFormat}, {"name", name}, {"author", author}, {"description", description}, {"open", openLevel}, {"levels", json::object()}};
  for (const auto& [level, edited] : levels) {
    if (edited.document.IsChanged())
      out["levels"][level] = ChangesOf(edited.document);
  }
  return out.dump(1, ' ', false, json::error_handler_t::replace) + "\n";
}

std::optional<Project> Project::Read(const std::string& text, const OpenLevel& open, std::string& error) {
  try {
    const json from = json::parse(text);
    if (from.at("format").get<int>() != kFormat) {
      error = "This project was made with a newer editor.";
      return std::nullopt;
    }
    Project out;
    out.name = from.at("name").get<std::string>();
    out.author = from.value("author", "");
    out.description = from.value("description", "");
    out.openLevel = from.at("open").get<std::string>();
    for (const auto& [level, changes] : from.at("levels").items()) {
      std::string problem;
      auto edited = open(level, problem);
      if (!edited || !ApplyChanges(changes, edited->document, problem)) {
        error = "The changes to " + level + " cannot be used: " + problem;
        return std::nullopt;
      }
      out.levels.emplace(level, std::move(*edited));
    }
    return out;
  } catch (const std::exception&) {
    error = "This file is not a project of the editor, or it is damaged.";
    return std::nullopt;
  }
}

bool WriteWholeFile(const fs::path& file, const std::vector<std::uint8_t>& contents, std::string& error) {
  std::error_code problem;
  fs::create_directories(file.parent_path(), problem);
  fs::path other = file;
  other += ".new";
  {
    std::ofstream out(other, std::ios::binary);
    out.write(reinterpret_cast<const char*>(contents.data()), static_cast<std::streamsize>(contents.size()));
    out.close();
    problem = out ? std::error_code() : std::make_error_code(std::errc::io_error);
  }
  if (!problem)
    fs::rename(other, file, problem);
  if (!problem)
    return true;
  std::error_code ignored;
  fs::remove(other, ignored);
  error = "Cannot write " + PathToText(file) + ".";
  return false;
}

std::optional<std::string> ReadWholeFile(const fs::path& file, std::string& error) {
  std::ifstream in(file, std::ios::binary);
  std::string text{std::istreambuf_iterator<char>(in), {}};
  if (in.is_open() && !in.bad())
    return text;
  error = "Cannot read " + PathToText(file) + ".";
  return std::nullopt;
}

bool ExportMod(const Project& project, const fs::path& folder, const BuildLevel& build, std::string& error) {
  std::error_code problem;
  std::string ignored;
  std::vector<std::string> before;
  std::string about; // what an earlier export wrote into mod.txt
  if (fs::exists(folder, problem) && !fs::is_empty(folder, problem)) {
    const auto made = ReadWholeFile(folder / kMade, ignored);
    const json list = made ? json::parse(*made, nullptr, false) : json();
    if (!list.is_object() || !list.contains("files") || !list["files"].is_array()) {
      error = "The folder " + PathToText(folder) + " holds something that the editor has not made. Choose a new or empty folder.";
      return false;
    }
    about = list.value("about", "");
    for (const json& file : list["files"]) {
      if (file.is_string())
        before.push_back(file.get<std::string>());
    }
  }
  json files = json::array();
  for (const auto& [name, level] : project.levels) {
    if (!level.document.IsChanged())
      continue;
    LevelDocument whole = level.document;
    auto built = build ? build(name, whole, error) : std::map<std::string, std::vector<std::uint8_t>>();
    if (!built) {
      error = "The files of " + name + " cannot be made: " + error;
      return false;
    }
    auto& own = *built;
    if (!IsWorldName(name)) {
      std::vector<Key> notes;
      for (const Entry& entry : whole.All())
        if (IsOfEditor(*entry.node))
          notes.push_back(entry.key);
      whole.Remove(notes);
      NumberHearts(whole, name);
      own.emplace(level.list + std::string(kChangesEnding), ToBytes(ChangesOf(whole).dump(1, ' ') + "\n"));
    }
    for (const auto& [target, contents] : own) {
      fs::path file;
      if (!PathInFolder(folder, target, file)) {
        error = "The name of this file cannot be used: " + target;
        return false;
      }
      if (!WriteWholeFile(file, contents, error))
        return false;
      files.push_back(target);
    }
  }
  // A level that is as it was again must not stay in the mod.
  for (const std::string& old : before) {
    fs::path file;
    if (std::find(files.begin(), files.end(), old) == files.end() && (old.ends_with(".ati") || old.ends_with(kChangesEnding) || old.starts_with("data\\levels\\custom\\") || old.starts_with(kOwnTypes)) && PathInFolder(folder, old, file))
      fs::remove(file, problem);
  }
  const auto line = [](const char* key, std::string value) {
    std::replace_if(value.begin(), value.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
    return value.empty() ? std::string() : key + (" " + value) + "\n";
  };
  const std::string now = line("name", project.name) + line("author", project.author) + line("description", project.description.empty() ? "Made with the Vexxed Level Editor" : project.description);
  // What people have written into it themselves stays.
  const auto known = ReadWholeFile(folder / "mod.txt", ignored);
  if ((!known || *known == about) && !WriteWholeFile(folder / "mod.txt", ToBytes(now), error))
    return false;
  return WriteWholeFile(folder / kMade, ToBytes(json{{"files", files}, {"about", !known || *known == about ? now : about}}.dump(1, ' ', false, json::error_handler_t::replace) + "\n"), error);
}

std::string FolderName(const std::string& name) {
  std::string out;
  for (const char c : name) {
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
      out += c;
    else if (c >= 'A' && c <= 'Z')
      out += static_cast<char>(c + 32);
    else if (!out.empty() && out.back() != '-')
      out += '-';
  }
  while (!out.empty() && out.back() == '-')
    out.pop_back();
  return out.empty() ? "level" : out;
}

} // namespace vexxed::editor
