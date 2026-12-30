#include "level_changes.hpp"

#include "tree_archive.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace vexxed {
namespace {

using nlohmann::json;
namespace fs = std::filesystem;

constexpr int kMostLevels = 32; // the same as in the files of the game

bool IsPlain(std::string_view text) {
  return std::all_of(text.begin(), text.end(), [](char c) { return c >= ' ' && c < 127; });
}

std::string ToHex(const std::vector<std::uint8_t>& bytes) {
  constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  for (const std::uint8_t byte : bytes) {
    out += kDigits[byte >> 4];
    out += kDigits[byte & 15];
  }
  return out;
}

std::vector<std::uint8_t> FromHex(const std::string& text) {
  std::vector<std::uint8_t> out;
  for (std::size_t i = 0; i + 1 < text.size(); i += 2)
    out.push_back(static_cast<std::uint8_t>(std::stoi(text.substr(i, 2), nullptr, 16)));
  return out;
}

std::string ReadBytes(const json& from) {
  if (from.is_string())
    return from.get<std::string>();
  const auto bytes = FromHex(from.at("hex").get<std::string>());
  return {bytes.begin(), bytes.end()};
}

TextNode ReadPart(const json& from, int level) {
  if (level > kMostLevels)
    throw std::runtime_error("too many levels");
  TextNode out;
  out.name = ReadBytes(from.at("name"));
  out.head = from.at("head").get<std::uint8_t>();
  out.depth = from.at("depth").get<std::uint8_t>();
  if (from.contains("count"))
    out.count = from["count"].get<std::uint16_t>();
  if (from.contains("text"))
    out.text = ReadBytes(from["text"]);
  if (from.contains("parts")) {
    for (const json& part : from["parts"])
      out.parts.push_back(ReadPart(part, level + 1));
  } else if (from.contains("numbers")) {
    out.SetNumbers(from["numbers"].get<std::vector<double>>());
  } else if (from.contains("words")) {
    out.SetText(from["words"].get<std::string>());
  } else {
    out.bytes = FromHex(from.at("hex").get<std::string>());
  }
  return out;
}

void Compare(const TextNode& before, const TextNode& now, std::vector<std::size_t>& path, json& out) {
  if (before == now)
    return;
  const auto sameHead = [&] {
    return before.head == now.head && before.depth == now.depth && before.count == now.count && before.name == now.name && before.text == now.text;
  };
  if (!before.IsGroup() || !sameHead() || before.parts.size() != now.parts.size()) {
    out.push_back({{"at", path}, {"part", WriteNode(now)}});
    return;
  }
  for (std::size_t i = 0; i < now.parts.size(); ++i) {
    path.push_back(i);
    Compare(before.parts[i], now.parts[i], path, out);
    path.pop_back();
  }
}

// Whether one of them is in the other, or is the same
bool Overlap(const LevelChanges::Part& a, const LevelChanges::Part& b) {
  const std::size_t both = std::min(a.at.size(), b.at.size());
  return std::equal(a.at.begin(), a.at.begin() + static_cast<std::ptrdiff_t>(both), b.at.begin());
}

bool Clash(const LevelChanges::Entry& a, const LevelChanges::Entry& b) {
  if (a.isRemoved || b.isRemoved)
    return a.isRemoved != b.isRemoved;
  return std::any_of(a.parts.begin(), a.parts.end(), [&](const auto& one) {
    return std::any_of(b.parts.begin(), b.parts.end(), [&](const auto& other) { return Overlap(one, other) && !(one.at == other.at && one.node == other.node); });
  });
}

double IdOf(const TextNode& node) {
  const TextNode* const id = node.Find("id");
  return id ? id->Number() : 0;
}

void Rename(TextNode& node, const std::map<double, double>& ids) {
  for (const char* const name : {"targetid", "pathid"})
    VisitNamed(node, name, [&](TextNode& part) {
      if (const auto found = ids.find(part.Number()); found != ids.end())
        part.SetNumbers({found->second});
    });
}

// Gives new objects another ID if somebody has theirs, also where links lead to them. `used`: gets the new ones
void MakeIdsNew(LevelChanges& changes, std::set<double>& used) {
  std::map<double, double> ids;
  for (const TextNode& node : changes.added)
    if (const double id = IdOf(node); id != 0 && !used.insert(id).second)
      ids[id] = 0;
  if (ids.empty())
    return;
  for (auto& [old, id] : ids)
    used.insert(id = *used.rbegin() + 1);
  for (TextNode& node : changes.added) {
    if (const auto found = ids.find(IdOf(node)); found != ids.end())
      node.Find("id")->SetNumbers({found->second});
    Rename(node, ids);
  }
  for (LevelChanges::Entry& entry : changes.entries)
    for (LevelChanges::Part& part : entry.parts) {
      TextNode whole = TextNode::Group("", {std::move(part.node)}, 0); // the part itself can be such an ID
      Rename(whole, ids);
      part.node = std::move(whole.parts[0]);
    }
}

std::string ReadWhole(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

struct Changer { // of a level's list
  std::size_t mod;
  std::optional<LevelChanges> changes; // nothing: it has the whole list
};

// All lists that the mods change, by their names
std::map<std::string, std::vector<Changer>> FindChangers(const std::vector<ModInfo>& mods) {
  std::map<std::string, std::vector<Changer>> out;
  for (std::size_t i = 0; i < mods.size(); ++i) {
    std::error_code problem;
    if (!mods[i].enabled)
      continue;
    for (fs::recursive_directory_iterator at(mods[i].root / "data" / "levels", problem), end; !problem && at != end; at.increment(problem)) {
      std::string name = CleanFileName(PathToText(at->path().lexically_relative(mods[i].root)));
      const bool isWhole = name.ends_with(".ati");
      if (!isWhole && !name.ends_with(kChangesEnding))
        continue;
      auto changes = isWhole ? std::nullopt : LevelChanges::Read(ReadWhole(at->path()));
      if (!isWhole)
        name.resize(name.size() - kChangesEnding.size());
      if (isWhole || changes)
        out[name].push_back({i, std::move(changes)});
    }
  }
  return out;
}

} // namespace

json WriteBytes(const std::string& text) {
  if (IsPlain(text))
    return text;
  return json{{"hex", ToHex({text.begin(), text.end()})}};
}

json WriteNode(const TextNode& node) {
  json out{{"name", WriteBytes(node.name)}, {"head", node.head}, {"depth", node.depth}};
  if (node.count)
    out["count"] = *node.count;
  if (node.Kind() == TextNode::kNamedGroup)
    out["text"] = WriteBytes(node.text);
  if (node.IsGroup()) {
    out["parts"] = json::array();
    for (const TextNode& part : node.parts)
      out["parts"].push_back(WriteNode(part));
    return out;
  }
  // Only what comes back exactly is written in the form that people can read.
  const auto numbers = node.Numbers();
  TextNode again = node;
  again.SetNumbers(numbers);
  if (node.IsNumber() && again == node && std::all_of(numbers.begin(), numbers.end(), [](double n) { return std::isfinite(n); })) {
    out["numbers"] = numbers;
    return out;
  }
  const std::string text = node.Text();
  again.SetText(text);
  if (node.IsText() && again == node && IsPlain(text))
    out["words"] = text;
  else
    out["hex"] = ToHex(node.bytes);
  return out;
}

TextNode ReadNode(const json& from) { return ReadPart(from, 0); }

json CompareNodes(const TextNode& before, const TextNode& now) {
  json out = json::array();
  std::vector<std::size_t> path;
  Compare(before, now, path, out);
  return out;
}

std::optional<LevelChanges> LevelChanges::Read(const std::string& text) {
  try {
    const json from = json::parse(text);
    LevelChanges out;
    out.original = from.at("original").get<std::uint32_t>();
    for (const char* const kind : {"changed", "removed"})
      for (const json& one : from.at(kind)) {
        Entry entry{one.at("entry").get<std::size_t>(), ReadBytes(one.at("name")), {}, std::string_view(kind) == "removed"};
        if (!entry.isRemoved)
          for (const json& change : one.at("changes"))
            entry.parts.push_back({change.at("at").get<std::vector<std::size_t>>(), ReadNode(change.at("part"))});
        out.entries.push_back(std::move(entry));
      }
    for (const json& one : from.at("added"))
      out.added.push_back(ReadNode(one));
    return out;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::optional<std::vector<std::uint8_t>> ApplyLevelChanges(const std::vector<std::uint8_t>& list, const std::vector<LevelChanges>& mods) {
  std::string ignored;
  auto document = TextDocument::Read(list, ignored);
  const std::uint32_t sum = Crc32(list.data(), list.size());
  if (!document || std::any_of(mods.begin(), mods.end(), [&](const LevelChanges& changes) { return changes.original != sum; }))
    return std::nullopt;
  std::set<double> used{0};
  for (const TextNode& part : document->parts)
    used.insert(IdOf(part));
  std::map<std::size_t, LevelChanges::Entry> all;
  std::vector<TextNode> added;
  for (LevelChanges changes : mods) {
    MakeIdsNew(changes, used);
    std::move(changes.added.begin(), changes.added.end(), std::back_inserter(added));
    for (LevelChanges::Entry& entry : changes.entries) {
      if (entry.number >= document->parts.size())
        return std::nullopt;
      LevelChanges::Entry& now = all[entry.number];
      if (entry.isRemoved || now.isRemoved) {
        now = std::move(entry);
        continue;
      }
      std::erase_if(now.parts, [&](const auto& old) { return std::any_of(entry.parts.begin(), entry.parts.end(), [&](const auto& part) { return Overlap(old, part); }); });
      std::move(entry.parts.begin(), entry.parts.end(), std::back_inserter(now.parts));
    }
  }
  for (auto& [number, entry] : all)
    for (LevelChanges::Part& part : entry.parts) {
      TextNode* at = &document->parts[number];
      for (const std::size_t i : part.at) {
        if (i >= at->parts.size())
          return std::nullopt;
        at = &at->parts[i];
      }
      *at = std::move(part.node);
    }
  std::vector<TextNode> parts;
  for (std::size_t i = 0; i < document->parts.size(); ++i)
    if (const auto found = all.find(i); found == all.end() || !found->second.isRemoved)
      parts.push_back(std::move(document->parts[i]));
  std::move(added.begin(), added.end(), std::back_inserter(parts));
  document->parts = std::move(parts);
  return document->Write();
}

std::vector<LevelClash> FindLevelClashes(const std::vector<ModInfo>& mods) {
  std::vector<LevelClash> out;
  for (const auto& [level, changers] : FindChangers(mods))
    for (std::size_t b = 1; b < changers.size(); ++b)
      for (std::size_t a = 0; a < b; ++a) {
        if (changers[a].mod == changers[b].mod)
          continue;
        if (!changers[a].changes || !changers[b].changes) {
          out.push_back({changers[a].mod, changers[b].mod, level, ""});
          continue;
        }
        for (const LevelChanges::Entry& one : changers[a].changes->entries)
          for (const LevelChanges::Entry& other : changers[b].changes->entries)
            if (one.number == other.number && Clash(one, other))
              out.push_back({changers[a].mod, changers[b].mod, level, one.name.empty() ? "?" : one.name});
      }
  return out;
}

} // namespace vexxed
