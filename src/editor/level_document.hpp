// The objects and paths of one level while they are edited: the .ati file of the level, with undo and redo. It knows nothing of windows or drawing.
//
// Each part of the file is an entry with a key, which stays the same as long as the level is open. Entries are never changed in place:
// a new one takes the place of the old one. So a step of the undo list only costs a list of pointers, and who shows the level can see
// from the pointers what has changed.
#pragma once

#include "files/text_document.hpp"
#include "files/vector.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed::editor {

using Key = std::uint32_t;
using NodePtr = std::shared_ptr<const TextNode>;

struct Entry {
  Key key;
  NodePtr node;
  bool operator==(const Entry&) const = default;
};
using Entries = std::vector<Entry>;

bool IsObject(const TextNode& node);
bool IsPath(const TextNode& node);
bool IsOfEditor(const TextNode& node); // the game never gets it, see world.hpp
long long IdOf(const TextNode& node); // 0 without one
std::string NameOf(const TextNode& node);
std::string TypeOf(const TextNode& object); // the file of its type, as in Level::Object::model
Vector VectorOf(const TextNode& node, const char* name, const Vector& other = {});
void SetVector(TextNode& node, const char* name, const Vector& value);

// The points of a path
std::vector<Vector> PointsOf(const TextNode& path);
void MovePoint(TextNode& path, std::size_t point, const Vector& to);
// Whether its points are places in the level. Else an object only takes the way from one to the next, from where it stands
bool IsAbsolutePath(const TextNode& path);

class LevelDocument {
public:
  // `file`: the original .ati
  static std::optional<LevelDocument> Read(const std::vector<std::uint8_t>& file, std::string& error);
  std::vector<std::uint8_t> Write() const;

  const Entries& All() const { return m_entries; }
  const Entries& Originals() const { return m_originals; }
  std::uint32_t OriginalSum() const { return m_sum; } // of the file, to recognise it
  NodePtr Find(Key key) const;                         // null if it is gone
  std::optional<Key> FindId(long long id) const;
  bool IsChanged() const { return m_entries != m_originals; }
  unsigned Revision() const { return m_revision; } // another one after each change

  // One step for the undo list. `gesture`: steps with the same number, but not 0, become one, such as all moves until the mouse button goes up.
  void Change(const std::vector<Key>& keys, const std::function<void(TextNode&)>& change, const std::string& label, unsigned gesture = 0);
  void Replace(const Entries& changed, const std::string& label, unsigned gesture = 0);
  Key Add(TextNode node, const std::string& label, unsigned gesture = 0); // gets a new ID
  void Remove(const std::vector<Key>& keys, const std::string& label = {}, unsigned gesture = 0);
  // Copies get IDs of their own, and links and paths inside of the group lead to the copies. Copies the paths that must move with them too.
  // Returns the keys of the copies in the same order, without those of such paths.
  std::vector<Key> Duplicate(const std::vector<Key>& keys);
  // Parts that come from somewhere else, with links among them. They get IDs of their own. Returns their keys in the same order.
  std::vector<Key> Insert(std::vector<TextNode> nodes, const std::string& label);
  void Restore(Entries entries); // of a project; without undo

  // `keys` and the absolute paths that only they follow. Without its path, a platform would jump back as soon as the level starts.
  std::vector<Key> WithPaths(const std::vector<Key>& keys) const;
  // Others with links that lead to one of these, or that follow one of them
  std::vector<Key> LinkedTo(const std::vector<Key>& keys) const;

  bool CanUndo() const { return !m_undo.empty(); }
  bool CanRedo() const { return !m_redo.empty(); }
  const std::string& UndoLabel() const { return m_undo.back().label; }
  const std::string& RedoLabel() const { return m_redo.back().label; }
  void Undo();
  void Redo();

private:
  struct Step {
    Entries entries; // before it, or after it in m_redo
    std::string label;
    unsigned gesture = 0;
  };
  void Commit(Entries entries, const std::string& label, unsigned gesture);
  long long NewId() const;

  std::string m_kind;
  std::uint32_t m_sum = 0;
  Entries m_entries, m_originals;
  std::vector<Step> m_undo, m_redo;
  Key m_next = 0;
  unsigned m_revision = 0;
};

// An object that is not in the level yet. `type`: its file, such as data\actors\...
TextNode NewObject(const std::string& type, const std::string& name, const Vector& position);

} // namespace vexxed::editor
