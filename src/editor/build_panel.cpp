// Building: blocks and models of the player's own, many objects at once, and groups that can be used again.
#include "window.hpp"

#include "placing.hpp"

#include "explorer/style.hpp"
#include "files/mods.hpp"
#include "files/tree_archive.hpp"

#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <utility>

namespace vexxed::editor {

using explorer::Scale;

namespace {

void Hint(const char* text) {
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s", text);
}

void Label(const char* text) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(text);
  ImGui::SameLine(92 * Scale());
  ImGui::SetNextItemWidth(-1);
}

} // namespace

void Window::BuildButtons() {
  const float gap = ImGui::GetStyle().ItemSpacing.x, width = (ImGui::GetContentRegionAvail().x - 3 * gap) / 4;
  for (std::size_t i = 0; i < kBlocks; ++i) {
    const auto block = static_cast<Block>(i);
    if (ImGui::Button(InfoOf(block).name, {width, 0})) {
      OwnModel model;
      model.name = InfoOf(block).name;
      model.block = block;
      if (const std::string type = m_session.AddOwn(model); !type.empty()) {
        m_type = type;
        m_view.AddInFront(m_session, type);
      }
    }
    Hint((std::string(InfoOf(block).help) + ".\nIts scale is its size in meters. Each click makes a block with a look of its own;\nduplicate one, or drag it from the list, for more that look the same.").c_str());
    if (i + 1 < kBlocks)
      ImGui::SameLine();
  }
  if (ImGui::Button("Model of your own...", {-1, 0}))
    Pick(Job::OwnModel);
  Hint("A .glb file of your own that stands in this level as an object");
}

void Window::SpreadFields() {
  auto& spreading = m_view.spreading;
  const auto choose = [&](const char* name, const char* help, std::optional<Spread> spread) {
    if (ImGui::RadioButton(name, spread ? spreading && spreading->spread == *spread : !spreading)) {
      if (!spread)
        spreading.reset();
      else
        spreading = View::Spreading{*spread, m_spreadCount, m_type};
    }
    Hint(help);
  };
  choose("One", "The button adds one, or drag it into the level", std::nullopt);
  for (std::size_t i = 0; i < kSpreads; ++i) {
    const auto spread = static_cast<Spread>(i);
    ImGui::SameLine();
    choose(InfoOf(spread).name, InfoOf(spread).help, spread);
  }
  if (!spreading)
    return;
  spreading->type = m_type;
  Label("How many");
  if (ImGui::SliderInt("##count", &m_spreadCount, 2, 60, "%d", ImGuiSliderFlags_AlwaysClamp))
    spreading->count = m_spreadCount;
  ImGui::PushTextWrapPos();
  if (m_type.empty() || m_type.starts_with(kGroupMark))
    ImGui::TextDisabled("Choose one object in the list below.");
  else
    ImGui::TextDisabled("%s. Esc: done.", InfoOf(spreading->spread).help);
  ImGui::PopTextWrapPos();
}

std::vector<TypeEntry> Window::OwnRows() {
  const LevelDocument& document = *m_session.Document();
  std::vector<TypeEntry> out;
  if (!m_groups)
    m_groups = m_session.Groups();
  for (const std::string& name : *m_groups)
    out.push_back({kGroupMark + name, name, Kind::Own, 0});
  for (const auto& [key, model] : OwnModelsOf(document))
    out.push_back({model.type, model.name, Kind::Own, CountType(document, model.type.c_str())});
  return out;
}

void Window::RemoveOwn() {
  if (m_type.starts_with(kGroupMark)) {
    if (ImGui::Button("Delete this group", {-1, 0})) {
      m_session.RemoveGroup(m_type.substr(sizeof kGroupMark - 1));
      m_groups.reset();
      m_type.clear();
    }
    Hint("Only the saved group. What you have put into levels stays");
    return;
  }
  LevelDocument& document = *m_session.Document();
  const auto own = FindOwn(document, m_type);
  if (!own || CountType(document, m_type.c_str()) != 0)
    return;
  if (ImGui::Button("Take this model out of the list", {-1, 0})) {
    document.Remove({own->key}, "Take out the model " + own->model.name);
    m_type.clear();
  }
  Hint("Nothing in this level uses it. Your .glb file stays");
}

void Window::ClearFields(const std::string& file, const MapFile& map, const std::set<std::string>& now, const std::function<void(std::set<std::string>)>& change) {
  auto known = m_white.find(file);
  if (known == m_white.end())
    known = m_white.emplace(file, map.FindWhite()).first;
  if (known->second.empty() && now.empty())
    return;
  if (!ImGui::TreeNode("White that is see-through"))
    return Hint("For fences, leaves and nets with a white background");
  std::set<std::string> names(known->second.begin(), known->second.end());
  names.insert(now.begin(), now.end());
  for (const std::string& name : names) {
    bool isClear = now.contains(name);
    if (ImGui::Checkbox(name.c_str(), &isClear)) {
      std::set<std::string> changed = now;
      if (isClear)
        changed.insert(name);
      else
        changed.erase(name);
      change(std::move(changed));
    }
  }
  ImGui::TreePop();
}

void Window::OwnFields(const std::string& type) {
  LevelDocument& document = *m_session.Document();
  const auto own = FindOwn(document, type);
  if (!own) {
    ImGui::TextDisabled("The model of this object is not in this level.");
    return;
  }
  ImGui::SeparatorText(own->model.file.empty() ? "Block" : "Model");
  OwnModel changed = own->model;
  bool isChanged = false;
  const auto field = [&](bool isNew) {
    isChanged = isNew || isChanged;
    if (ImGui::IsItemActivated())
      ++m_edit;
  };
  char name[64]{};
  SDL_strlcpy(name, changed.name.c_str(), sizeof name);
  Label("Name");
  const bool isNamed = ImGui::InputText("##own name", name, sizeof name);
  field(isNamed);
  if (isNamed)
    changed.name = name;
  if (changed.file.empty()) {
    Label("Form");
    if (ImGui::BeginCombo("##form", InfoOf(changed.block).name)) {
      for (std::size_t i = 0; i < kBlocks; ++i)
        if (ImGui::Selectable(InfoOf(static_cast<Block>(i)).name, static_cast<std::size_t>(changed.block) == i)) {
          changed.block = static_cast<Block>(i);
          isChanged = true;
          ++m_edit;
        }
      ImGui::EndCombo();
    }
    Label("Colour");
    field(ImGui::ColorEdit3("##own color", changed.color.data(), ImGuiColorEditFlags_NoInputs));
  } else {
    ImGui::TextDisabled("%s", changed.file.substr(changed.file.find_last_of("/\\") + 1).c_str());
    Hint(changed.file.c_str());
    if (ImGui::Button("Read again")) {
      m_white.erase(changed.file);
      m_session.ReadOwnAgain(type);
    }
    Hint("After you have changed it in Blender");
    ImGui::SameLine();
    if (ImGui::Button("Other file...")) {
      m_pickFor = type;
      Pick(Job::OtherOwnModel);
    }
    Label("Size");
    field(ImGui::DragFloat("##own scale", &changed.scale, own->model.scale * 0.005f, 0.0001f, 10000, "%.4g", ImGuiSliderFlags_AlwaysClamp));
    Hint("Of all objects with this model");
    field(ImGui::Checkbox("Seen from both sides", &changed.bothSides));
  }
  field(ImGui::Checkbox("Vexx can stand on it", &changed.isSolid));
  Hint("Without this he goes through it");
  if (changed.isSolid) {
    Label("Surface");
    if (ImGui::BeginCombo("##surface", InfoOf(changed.surface).name)) {
      for (std::size_t i = 0; i < kSurfaces; ++i) {
        const auto surface = static_cast<Surface>(i);
        if (surface != Surface::Air && ImGui::Selectable(InfoOf(surface).name, changed.surface == surface)) {
          changed.surface = surface;
          isChanged = true;
          ++m_edit;
        }
      }
      ImGui::EndCombo();
    }
    Hint("Of all of it. With the usual one, Vexx can hold on to its upper edges");
  }
  if (!changed.file.empty() && !m_white.contains(changed.file)) {
    std::string error;
    if (const auto map = m_session.MapOfOwn(changed, error))
      m_white.emplace(changed.file, map->FindWhite());
    else
      m_white.emplace(changed.file, std::vector<std::string>{});
  }
  if (!changed.file.empty())
    ClearFields(changed.file, {}, changed.clear, [&](std::set<std::string> clear) {
      changed.clear = std::move(clear);
      isChanged = true;
      ++m_edit;
    });
  const std::size_t count = CountType(document, type.c_str());
  if (count > 1)
    ImGui::TextDisabled("%zu objects look like this", count);
  if (isChanged && changed != own->model)
    ChangeOwnModel(document, own->key, changed, m_edit);
}

void Window::TogetherFields() {
  LevelDocument& document = *m_session.Document();
  const std::vector<Key> selected = m_session.Selected();
  if (selected.size() > 1) {
    ImGui::SeparatorText("Line up with the last one");
    constexpr std::pair<const char*, const char*> kAxes[] = {{"Side (x)", "The same x"}, {"Height (y)", "The same height"}, {"Depth (z)", "The same z"}};
    for (std::size_t axis = 0; axis < 3; ++axis) {
      if (ImGui::Button(kAxes[axis].first))
        LineUp(document, selected, axis, ++m_edit);
      Hint(kAxes[axis].second);
      ImGui::SameLine();
    }
    ImGui::NewLine();
    ImGui::BeginDisabled(selected.size() < 3);
    if (ImGui::Button("Space evenly"))
      SpaceEvenly(document, selected, ++m_edit);
    ImGui::EndDisabled();
    Hint("On the line between the two that are farthest apart");
  }
  ImGui::SeparatorText("Save as a group");
  ImGui::SetNextItemWidth(-70 * Scale());
  ImGui::InputTextWithHint("##group", "Name", m_groupName, sizeof m_groupName);
  ImGui::SameLine();
  ImGui::BeginDisabled(m_groupName[0] == 0);
  if (ImGui::Button("Save", {-1, 0}) && m_session.SaveGroup(m_groupName)) {
    m_groups.reset();
    m_groupName[0] = 0;
  }
  ImGui::EndDisabled();
  Hint("With its paths, its links and your own models. You can then add it to every level");
}

} // namespace vexxed::editor
