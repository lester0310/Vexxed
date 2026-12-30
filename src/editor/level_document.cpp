#include "level_document.hpp"

#include "files/links.hpp"
#include "files/tree_archive.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace vexxed::editor {
namespace {

constexpr std::size_t kMostSteps = 500;

bool Contains(const std::vector<Key>& keys, Key key) { return std::find(keys.begin(), keys.end(), key) != keys.end(); }

// All parts with this name, in this node and in those below it
template <class Node, class Visit>
void VisitNamed(Node& node, std::string_view name, const Visit& visit) {
  for (auto& part : node.parts) {
    if (SameName(part.name, name))
      visit(part);
    VisitNamed(part, name, visit);
  }
}

std::vector<long long> PathsOf(const TextNode& object) {
  std::vector<long long> out;
  VisitNamed(object, "pathid", [&](const TextNode& part) { out.push_back(static_cast<long long>(part.Number())); });
  return out;
}

void SetId(TextNode& node, long long id) {
  if (TextNode* const own = node.Find("id"))
    own->SetNumbers({static_cast<double>(id)});
  else
    node.parts.insert(node.parts.begin(), TextNode::Whole("ID", id, static_cast<std::uint8_t>(node.depth + 1)));
}

const TextNode* PositionOfPoint(const TextNode& point) {
  const TextNode* const position = SameName(point.name, "node") ? point.Find("pos") : nullptr;
  return position && position->Numbers().size() == 3 ? position : nullptr;
}

} // namespace

bool IsObject(const TextNode& node) { return SameName(node.name, "actor") || SameName(node.name, "fragment"); }
bool IsPath(const TextNode& node) { return SameName(node.name, "path"); }
bool IsOfEditor(const TextNode& node) { return CleanFileName(node.name).starts_with("editor_"); }

long long IdOf(const TextNode& node) {
  const TextNode* const id = node.Find("id");
  return id ? static_cast<long long>(id->Number()) : 0;
}

std::string NameOf(const TextNode& node) {
  const TextNode* const name = node.Find("name");
  return name ? name->Text() : node.text;
}

std::string TypeOf(const TextNode& object) {
  const std::string clean = CleanFileName(object.text);
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

Vector VectorOf(const TextNode& node, const char* name, const Vector& other) {
  const TextNode* const part = node.Find(name);
  const auto numbers = part ? part->Numbers() : std::vector<double>{};
  if (numbers.size() != 3)
    return other;
  return {static_cast<float>(numbers[0]), static_cast<float>(numbers[1]), static_cast<float>(numbers[2])};
}

void SetVector(TextNode& node, const char* name, const Vector& value) {
  const std::vector<double> numbers(value.begin(), value.end());
  if (TextNode* const part = node.Find(name))
    part->SetNumbers(numbers);
  else
    node.parts.push_back(TextNode::Floats(name, numbers, static_cast<std::uint8_t>(node.depth + 1)));
}

std::vector<Vector> PointsOf(const TextNode& path) {
  std::vector<Vector> out;
  if (const TextNode* const points = path.Find("nodes")) {
    for (const TextNode& point : points->parts) {
      if (PositionOfPoint(point))
        out.push_back(VectorOf(point, "pos"));
    }
  }
  return out;
}

void MovePoint(TextNode& path, std::size_t point, const Vector& to) {
  if (TextNode* const points = path.Find("nodes")) {
    for (TextNode& one : points->parts) {
      if (PositionOfPoint(one) && point-- == 0)
        return SetVector(one, "pos", to);
    }
  }
}

bool IsAbsolutePath(const TextNode& path) {
  const TextNode* const part = path.Find("startatclosestnode");
  return part && part->Number() != 0;
}

std::optional<LevelDocument> LevelDocument::Read(const std::vector<std::uint8_t>& file, std::string& error) {
  auto text = TextDocument::Read(file, error);
  if (!text)
    return std::nullopt;
  LevelDocument out;
  out.m_kind = std::move(text->kind);
  out.m_sum = Crc32(file.data(), file.size());
  for (TextNode& part : text->parts)
    out.m_entries.push_back({out.m_next++, std::make_shared<const TextNode>(std::move(part))});
  out.m_originals = out.m_entries;
  return out;
}

std::vector<std::uint8_t> LevelDocument::Write() const {
  TextDocument out{m_kind, {}};
  for (const Entry& entry : m_entries)
    if (!IsOfEditor(*entry.node))
      out.parts.push_back(*entry.node);
  return out.Write();
}

NodePtr LevelDocument::Find(Key key) const {
  const auto found = std::find_if(m_entries.begin(), m_entries.end(), [&](const Entry& entry) { return entry.key == key; });
  return found == m_entries.end() ? nullptr : found->node;
}

std::optional<Key> LevelDocument::FindId(long long id) const {
  for (const Entry& entry : m_entries) {
    if ((IsObject(*entry.node) || IsPath(*entry.node)) && IdOf(*entry.node) == id)
      return entry.key;
  }
  return std::nullopt;
}

long long LevelDocument::NewId() const {
  long long most = 0;
  for (const Entries* const entries : {&m_entries, &m_originals}) // also not that of one that is gone: links can still lead to it
    for (const Entry& entry : *entries)
      most = std::max(most, IdOf(*entry.node));
  return most + 1;
}

void LevelDocument::Commit(Entries entries, const std::string& label, unsigned gesture) {
  if (entries == m_entries)
    return;
  const bool goesOn = gesture != 0 && !m_undo.empty() && m_undo.back().gesture == gesture && m_redo.empty();
  if (!goesOn) {
    m_undo.push_back({m_entries, label, gesture});
    if (m_undo.size() > kMostSteps)
      m_undo.erase(m_undo.begin());
  }
  m_undo.back().label = label;
  m_redo.clear();
  m_entries = std::move(entries);
  ++m_revision;
}

void LevelDocument::Change(const std::vector<Key>& keys, const std::function<void(TextNode&)>& change, const std::string& label,
                           unsigned gesture) {
  Entries changed;
  for (const Entry& entry : m_entries) {
    if (!Contains(keys, entry.key))
      continue;
    auto node = std::make_shared<TextNode>(*entry.node);
    change(*node);
    changed.push_back({entry.key, std::move(node)});
  }
  Replace(changed, label, gesture);
}

void LevelDocument::Replace(const Entries& changed, const std::string& label, unsigned gesture) {
  std::map<Key, NodePtr> nodes;
  for (const Entry& entry : changed)
    nodes[entry.key] = entry.node;
  Entries entries = m_entries;
  for (Entry& entry : entries) {
    const auto found = nodes.find(entry.key);
    if (found != nodes.end() && *found->second != *entry.node)
      entry.node = found->second;
  }
  Commit(std::move(entries), label, gesture);
}

Key LevelDocument::Add(TextNode node, const std::string& label, unsigned gesture) {
  SetId(node, NewId());
  Entries entries = m_entries;
  const Key key = m_next++;
  entries.push_back({key, std::make_shared<const TextNode>(std::move(node))});
  Commit(std::move(entries), label, gesture);
  return key;
}

void LevelDocument::Remove(const std::vector<Key>& keys, const std::string& label, unsigned gesture) {
  Entries entries = m_entries;
  std::erase_if(entries, [&](const Entry& entry) { return Contains(keys, entry.key); });
  Commit(std::move(entries), !label.empty() ? label : keys.size() == 1 ? "Delete" : "Delete " + std::to_string(keys.size()), gesture);
}

std::vector<Key> LevelDocument::Duplicate(const std::vector<Key>& keys) {
  std::vector<Key> from = keys;
  for (const Key key : keys) {
    const NodePtr node = Find(key);
    if (!node || !IsObject(*node))
      continue;
    for (const long long id : PathsOf(*node)) {
      const auto path = FindId(id);
      if (path && IsPath(*Find(*path)) && IsAbsolutePath(*Find(*path)) && !Contains(from, *path))
        from.push_back(*path);
    }
  }
  std::map<double, double> ids;
  double next = static_cast<double>(NewId());
  for (const Key key : from) {
    if (const NodePtr node = Find(key))
      ids[static_cast<double>(IdOf(*node))] = next++;
  }
  Entries entries = m_entries;
  std::vector<Key> out;
  for (std::size_t i = 0; i < from.size(); ++i) {
    const NodePtr node = Find(from[i]);
    if (!node)
      continue;
    TextNode copy = *node;
    SetId(copy, static_cast<long long>(ids[static_cast<double>(IdOf(*node))]));
    for (const char* const name : {"targetid", "pathid"}) {
      VisitNamed(copy, name, [&](TextNode& part) {
        if (const auto found = ids.find(part.Number()); found != ids.end())
          part.SetNumbers({found->second});
      });
    }
    entries.push_back({m_next, std::make_shared<const TextNode>(std::move(copy))});
    if (i < keys.size())
      out.push_back(m_next);
    ++m_next;
  }
  Commit(std::move(entries), "Duplicate", 0);
  return out;
}

void LevelDocument::Restore(Entries entries) {
  for (Entry& entry : entries) {
    if (entry.key >= m_originals.size())
      entry.key = m_next++;
  }
  m_entries = std::move(entries);
  m_undo.clear();
  m_redo.clear();
  ++m_revision;
}

std::vector<Key> LevelDocument::WithPaths(const std::vector<Key>& keys) const {
  std::map<long long, std::pair<bool, bool>> used; // by one of them, by another one
  for (const Entry& entry : m_entries) {
    if (!IsObject(*entry.node))
      continue;
    for (const long long id : PathsOf(*entry.node))
      (Contains(keys, entry.key) ? used[id].first : used[id].second) = true;
  }
  std::vector<Key> out = keys;
  for (const Entry& entry : m_entries) {
    if (!IsPath(*entry.node) || !IsAbsolutePath(*entry.node) || Contains(keys, entry.key))
      continue;
    const auto found = used.find(IdOf(*entry.node));
    if (found != used.end() && found->second.first && !found->second.second)
      out.push_back(entry.key);
  }
  return out;
}

std::vector<Key> LevelDocument::LinkedTo(const std::vector<Key>& keys) const {
  std::set<double> ids;
  for (const Key key : keys) {
    if (const NodePtr node = Find(key))
      ids.insert(static_cast<double>(IdOf(*node)));
  }
  ids.erase(0);
  std::vector<Key> out;
  for (const Entry& entry : m_entries) {
    if (Contains(keys, entry.key))
      continue;
    bool leads = false;
    for (const char* const name : {"targetid", "pathid"})
      VisitNamed(*entry.node, name, [&](const TextNode& part) { leads = leads || ids.contains(part.Number()); });
    if (leads)
      out.push_back(entry.key);
  }
  return out;
}

void LevelDocument::Undo() {
  if (m_undo.empty())
    return;
  Step step = std::move(m_undo.back());
  m_undo.pop_back();
  std::swap(step.entries, m_entries);
  step.gesture = 0;
  m_redo.push_back(std::move(step));
  ++m_revision;
}

void LevelDocument::Redo() {
  if (m_redo.empty())
    return;
  Step step = std::move(m_redo.back());
  m_redo.pop_back();
  std::swap(step.entries, m_entries);
  m_undo.push_back(std::move(step));
  ++m_revision;
}

TextNode NewObject(const std::string& type, const std::string& name, const Vector& position) {
  TextNode node;
  node.head = 0x40 | TextNode::kNamedGroup;
  node.name = "ACTOR";
  node.text = "Y:\\" + type;
  node.parts = {TextNode::Whole("ID", 0, 1), TextNode::Words("NAME", name, 1), TextNode::Floats("POS", {position[0], position[1], position[2]}, 1),
                TextNode::Floats("ROT", {0, 0, 0}, 1), TextNode::Floats("SCALE", {1, 1, 1}, 1)};
  node.parts.push_back(TextNode::Group("ACTOR_VARIABLES", {}, 1));
  return node;
}

} // namespace vexxed::editor
