// The models of the player's own in the open level, and the groups of objects that can be used in any level.
#include "session.hpp"

#include "placing.hpp"

#include "files/mods.hpp"

#include <algorithm>
#include <system_error>
#include <utility>

namespace vexxed::editor {

namespace fs = std::filesystem;

std::shared_ptr<const MapFile> Session::OpenOwnModel(const OwnModel& model, const fs::path& beside, std::string& error) {
  return model.file.empty() ? MakeBlock(model.block, model.color) : MapFile::Open(FindMapFile(model.file, beside), error);
}

std::shared_ptr<const MapFile> Session::MapOfOwn(const OwnModel& model, std::string& error) const { return OpenOwnModel(model, m_projectFile.parent_path(), error); }

bool Session::ShowOwn(const OwnModel& model, const fs::path& folder, const fs::path& beside, std::string& error) {
  const auto map = OpenOwnModel(model, beside, error);
  const auto files = map ? BuildOwn(model, model.type, *map, {1, 1, 1}, error) : std::nullopt;
  if (!files)
    return false;
  for (const auto& [name, contents] : *files) {
    std::string path = name;
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!WriteWholeFile(folder / TextToPath(path), contents, error))
      return false;
  }
  return true;
}

void Session::FollowOwn() {
  for (const auto& [key, model] : OwnModelsOf(*Document())) {
    const auto known = m_shownOwn.find(model.type);
    if (known != m_shownOwn.end() && known->second == model)
      continue;
    std::string error;
    if (!ShowOwn(model, m_folder / kModelFolder, m_projectFile.parent_path(), error))
      Say("The model " + model.name + " cannot be used: " + error, true);
    m_shownOwn.insert_or_assign(model.type, model);
    m_stage->Forget(model.type);
  }
}

std::string Session::AddOwn(OwnModel model) {
  LevelDocument* const document = Document();
  if (!document || !Scene())
    return {};
  model.type = NewOwnType(model.name);
  std::string error;
  const auto map = MapOfOwn(model, error);
  // Tried first, so that nothing is left behind if the game could not use it
  if (!map || !BuildOwn(model, model.type, *map, {1, 1, 1}, error)) {
    Say("This model cannot be used: " + error, true);
    return {};
  }
  AddOwnModel(*document, model, 0);
  Update();
  return model.type;
}

void Session::ReadOwnAgain(const std::string& type) {
  if (!Scene())
    return;
  m_shownOwn.erase(type);
  FollowOwn();
  m_stage->Follow(*Document());
}

constexpr char kGroupEnding[] = ".vexxgroup";

std::vector<std::string> Session::Groups() const {
  std::vector<std::string> out;
  std::error_code problem;
  for (fs::directory_iterator at(m_folder / kGroupFolder, problem), end; !problem && at != end; at.increment(problem))
    if (at->path().extension() == kGroupEnding)
      out.push_back(PathToText(at->path().stem()));
  std::sort(out.begin(), out.end());
  return out;
}

bool Session::SaveGroup(const std::string& name) {
  LevelDocument* const document = Document();
  if (!document || !Scene() || m_selected.empty())
    return false;
  // Its place is the foot of the last one that was selected, so that the group stands on the ground where it is put.
  const Stage::Thing* const last = m_stage->Find(m_selected.back());
  if (!last)
    return false;
  const auto group = TakeGroup(*document, m_selected, {last->place[0], last->IsMarker() ? last->place[1] : last->low[1], last->place[2]});
  if (group.empty()) {
    Say("There is nothing in this selection that a group can have.", true);
    return false;
  }
  const std::string text = WriteGroup(group);
  std::string error;
  if (!WriteWholeFile(m_folder / kGroupFolder / TextToPath(FolderName(name) + kGroupEnding), {text.begin(), text.end()}, error)) {
    Say("The group cannot be saved: " + error, true);
    return false;
  }
  Say("The group " + name + " is saved. It is in the tab Add, in every level.");
  return true;
}

void Session::RemoveGroup(const std::string& name) {
  std::error_code ignored;
  fs::remove(m_folder / kGroupFolder / TextToPath(name + kGroupEnding), ignored);
}

std::vector<Key> Session::PutGroup(const std::string& name, const Vector& place) {
  std::string error;
  const auto text = ReadWholeFile(m_folder / kGroupFolder / TextToPath(name + kGroupEnding), error);
  const auto group = text ? ReadGroup({text->begin(), text->end()}) : std::vector<TextNode>{};
  LevelDocument* const document = Document();
  if (group.empty() || !document) {
    Say("The group " + name + " cannot be read.", true);
    return {};
  }
  return vexxed::editor::PutGroup(*document, group, place, "Add the group " + name);
}

} // namespace vexxed::editor
