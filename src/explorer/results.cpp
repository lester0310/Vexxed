#include "window.hpp"

#include "style.hpp"

#include <algorithm>
#include <numeric>
#include <utility>

namespace vexxed::explorer {
namespace {

struct Group {
  const char* name;
  Icon icon;
};

constexpr Group kGroups[] = {
    {"Vexx", Icon::User}, {"Main characters", Icon::People}, {"Enemies", Icon::Enemy},
    {"Bosses", Icon::Crown}, {"Movie characters", Icon::Film}, {"Objects", Icon::Cube},
    {"Worlds", Icon::Globe}, {"Other levels", Icon::Layers}, {"Other models", Icon::Boxes},
};

bool CategoryRow(float y, const Group& group, std::size_t n, bool active, bool world = false) {
  const float w = Width() - 26;
  const float height = world ? 31 : 35;
  const bool clicked = Hit(group.name, 10, y, w, height);
  if (active || ImGui::IsItemHovered())
    Box(10, y, w, height, active ? Selected : Raised, 6);
  if (world)
    y -= 2;
  if (active)
    Box(10, y + 6, 3, 23, Blue, 2);
  Symbol(group.icon, world ? 40 : 21, y + 8, active ? Blue : Muted);
  Label(world ? 65 : 49, y + 10, group.name, active ? Blue : Text, active ? Bold : Body, w - (world ? 96 : 77));
  Right(w - 1, y + 11, Count(n), active ? Blue : Muted);
  return clicked;
}

} // namespace

void Window::Filter() {
  m_browser.Filter(m_disc->catalog, m_query);
  m_resetList = m_resetDetails = true;
}

void Window::Categories() {
  const float w = Width();
  At(16, 19);
  ImGui::SetNextItemWidth((w - (*m_query ? 63 : 32)) * Scale());
  if (std::exchange(m_focusSearch, false))
    ImGui::SetKeyboardFocusHere();
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10 * Scale(), 11 * Scale()});
  if (ImGui::InputTextWithHint("##search", "Search names or paths", m_query, sizeof m_query, ImGuiInputTextFlags_AutoSelectAll))
    Filter();
  ImGui::PopStyleVar();
  if (ImGui::IsItemActive())
    ImGui::GetWindowDrawList()->AddRect(Point(16, 19), Point(w - (*m_query ? 47 : 16), 56), Blue, 6 * Scale());
  if (*m_query) {
    if (Hit("Clear search", w - 45, 22, 28, 30)) {
      m_query[0] = 0;
      Filter();
    }
    Box(w - 43, 22, 25, 30, ImGui::IsItemHovered() ? Raised : Panel, 5);
    Symbol(Icon::Close, w - 38, 30, Muted, 14);
  }
  auto& b = m_browser;
  const auto show = [&](std::optional<Category> category, int world) {
    b.category = category;
    b.world = world;
    b.kind = Browser::Kind::All;
    Filter();
  };
  const auto total = std::accumulate(b.counts.begin(), b.counts.end(), std::size_t{0});
  const Group all{"All items", Icon::Grid};
  const Group group = b.category ? kGroups[static_cast<int>(*b.category)] : all;
  if (Hit("Category", 16, 67, w - 32, 38))
    ImGui::OpenPopup("Categories");
  Box(16, 67, w - 32, 38, ImGui::IsItemHovered() ? Line : Raised, 6);
  Symbol(group.icon, 28, 77, Blue);
  Label(57, 78, b.world ? "World " + std::to_string(b.world) : group.name, Text, Bold);
  Symbol(Icon::Down, w - 46, 78, Muted, 16);
  ImGui::SetNextWindowPos(Point(6, 108));
  ImGui::SetNextWindowSize({(w - 12) * Scale(), std::min(559.f * Scale(), ImGui::GetIO().DisplaySize.y - Point(0, 120).y)});
  if (ImGui::BeginPopup("Categories")) {
    const auto choice = [&](const Group& row, std::size_t count, float y, std::optional<Category> category, int world) {
      if (CategoryRow(y, row, count, b.category == category && b.world == world, world != 0)) {
        show(category, world);
        ImGui::CloseCurrentPopup();
      }
    };
    choice(all, total, 7, {}, 0);
    float y = 42;
    for (std::size_t i = 0; i < std::size(kGroups); ++i) {
      const auto category = static_cast<Category>(i);
      choice(kGroups[i], b.counts[i], y, category, 0);
      y += 35;
      if (category == Category::Worlds) {
        for (int world = 1; world <= 6; ++world) {
          const auto label = "World " + std::to_string(world);
          choice({label.c_str(), Icon::None}, b.worlds[world], y, category, world);
          y += 32;
        }
      }
    }
    ImGui::EndPopup();
  }
}

void Window::Results(float height) {
  auto& b = m_browser;
  const auto& catalog = m_disc->catalog;
  const float w = Width();
  Label(18, 126, Count(b.results.size()) + (b.results.size() == 1 ? " result" : " results"), Muted, Small);
  const char* names[] = {"All types", "Characters", "Fixed models", "Levels"};
  At(w - 158, 116);
  ImGui::SetNextItemWidth(142 * Scale());
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8 * Scale(), 8 * Scale()});
  if (ImGui::BeginCombo("##type", names[static_cast<int>(b.kind)])) {
    for (int i = 0; i < 4; ++i) {
      const auto kind = static_cast<Browser::Kind>(i);
      if (ImGui::Selectable(names[i], b.kind == kind)) {
        b.kind = kind;
        Filter();
      }
    }
    ImGui::EndCombo();
  }
  ImGui::PopStyleVar();
  Rule(163);
  At(0, 164);
  ImGui::BeginChild("Results", {0, (height - 164) * Scale()});
  constexpr float row = 61;
  if (std::exchange(m_resetList, false)) {
    const auto selected = std::find(b.results.begin(), b.results.end(), b.selected);
    const float y = static_cast<float>(selected - b.results.begin()) * row;
    ImGui::SetScrollY(std::max(0.f, y - (height - 164 - row) / 2) * Scale());
  }
  if (b.results.empty()) {
    Label(24, 32, "No matching items", Text, Bold);
    if (Button("Clear filters", Icon::Close, 24, 68, 145)) {
      m_browser = {};
      m_query[0] = 0;
      Filter();
    }
  }
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(b.results.size()), row * Scale());
  while (clipper.Step()) {
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
      const auto index = b.results[i];
      const auto& item = catalog.items[index];
      const float y = i * row;
      ImGui::PushID(static_cast<int>(index));
      const bool clicked = Hit("Row", 10, y + 2, w - 24, row - 4);
      if (clicked || (ImGui::IsItemFocused() && b.selected != index)) {
        b.Select(catalog, index);
        m_resetDetails = true;
      }
      const bool selected = b.selected == index;
      const auto kind = Browser::KindOf(item);
      const bool level = kind == Browser::Kind::Levels, character = kind == Browser::Kind::Characters;
      const bool bad = !item.error.empty();
      const bool warning = !item.warning.empty();
      const auto ink = bad ? Red : selected ? Blue : Text;
      if (selected || ImGui::IsItemHovered())
        Box(10, y + 2, w - 24, row - 4, selected ? Selected : Raised, 6);
      if (selected)
        Box(10, y + 8, 3, row - 16, Blue, 2);
      Box(23, y + 13, 35, 35, selected ? IM_COL32(42, 80, 120, 255) : Raised, 7);
      Symbol(bad || warning ? Icon::Warning : level ? Icon::Layers : character ? Icon::Bone : Icon::Cube, 31, y + 21,
             bad ? Red : warning ? Amber : character || selected ? Blue : Muted, 19);
      Label(71, y + 12, item.label, ink, Bold, w - 102);
      const auto file = FileName(item.name);
      const auto folder = item.name.substr(0, item.name.size() - file.size());
      const auto& description = bad ? item.error : warning ? item.warning : item.label == file ? folder : item.name;
      const bool empty = !level && !bad && !item.triangles;
      Label(71, y + 34, empty ? "No triangles" : description, bad ? Red : warning ? Amber : Muted, Small, w - 102);
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("%s", bad || warning ? description.c_str() : item.name.c_str());
      ImGui::PopID();
    }
  }
  ImGui::EndChild();
}

} // namespace vexxed::explorer
