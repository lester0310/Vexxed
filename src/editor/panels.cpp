// The lists at the left and the settings at the right.
#include "window.hpp"

#include "link_parts.hpp"

#include "explorer/style.hpp"
#include "files/links.hpp" // SameName
#include "files/tree_archive.hpp"

#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>

namespace vexxed::editor {

using explorer::Scale;

namespace {

constexpr float kRowHeight = 62; // of the lists, in units of the layout

ImVec4 ColorOf(Kind kind) {
  const auto& c = InfoOf(kind).color;
  return ImGui::ColorConvertU32ToFloat4(IM_COL32(c[0], c[1], c[2], 255));
}

void Hint(const std::string& text) {
  if (!text.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
    ImGui::SetTooltip("%s", text.c_str());
}

// A choice of one kind, or -1 for all
void KindChoice(const char* id, int& kind) {
  ImGui::SetNextItemWidth(-1);
  if (!ImGui::BeginCombo(id, kind < 0 ? "All kinds" : InfoOf(static_cast<Kind>(kind)).name, ImGuiComboFlags_HeightLargest))
    return;
  if (ImGui::Selectable("All kinds", kind < 0))
    kind = -1;
  for (int i = 0; i < static_cast<int>(kKinds); ++i) {
    ImGui::PushStyleColor(ImGuiCol_Text, ColorOf(static_cast<Kind>(i)));
    if (ImGui::Selectable(InfoOf(static_cast<Kind>(i)).name, kind == i))
      kind = i;
    ImGui::PopStyleColor();
  }
  ImGui::EndCombo();
}

std::string Lower(const std::string& text) { return CleanFileName(text); }

// Only texts that the box can show and give back. Others stay as they are.
bool IsPlain(const std::string& text) {
  return std::all_of(text.begin(), text.end(), [](char c) { return c >= ' ' && c < 127; });
}

} // namespace

std::string Window::TitleOf(Key key) {
  const Stage::Thing* const thing = m_session.Scene() ? m_session.Scene()->Find(key) : nullptr;
  if (thing)
    return thing->title;
  const NodePtr node = m_session.Document()->Find(key); // what is no object can have links too
  return node ? NameOf(*node) : std::string();
}

bool Window::ListRow(const Row& row) {
  const float s = Scale(), tile = kRowHeight * s - 8 * s;
  const ImVec2 at = ImGui::GetCursorScreenPos(), end{at.x + ImGui::GetContentRegionAvail().x, at.y + kRowHeight * s};
  // The usual background would cover the picture, which lies below everything of ImGui.
  for (const ImGuiCol color : {ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive})
    ImGui::PushStyleColor(color, 0);
  const bool isClicked = ImGui::Selectable("##row", row.isSelected, ImGuiSelectableFlags_AllowDoubleClick, {0, kRowHeight * s});
  ImGui::PopStyleColor(3);
  const bool isHovered = ImGui::IsItemHovered();
  ImDrawList& list = *ImGui::GetWindowDrawList();
  const ImVec2 corner{at.x + 4 * s, at.y + 4 * s}, middle{corner.x + tile / 2, corner.y + tile / 2};
  if (row.isSelected || isHovered)
    list.AddRectFilled({corner.x + tile + 4 * s, at.y}, end, row.isSelected ? explorer::Selected : explorer::Raised, 5 * s);
  list.AddRect(corner, {corner.x + tile, corner.y + tile}, row.isSelected ? explorer::Blue : explorer::Line, 5 * s);
  const ImVec2 top = ImGui::GetWindowPos();
  const auto state = row.type.empty() ? Previews::State::Nothing :
                     m_view.previews.Show(*m_session.Scene(), row.type, {corner.x, corner.y}, {tile, tile}, top.y, top.y + ImGui::GetWindowHeight(), row.isSelected || isHovered);
  const ImU32 color = ImGui::ColorConvertFloat4ToU32(ColorOf(row.kind));
  if (state == Previews::State::Nothing) { // the same mark as in the level
    if (row.kind == Kind::Trigger)
      list.AddRect({middle.x - 9 * s, middle.y - 9 * s}, {middle.x + 9 * s, middle.y + 9 * s}, color, 0, 0, 1.5f * s);
    else if (row.kind == Kind::Path)
      list.AddBezierCubic({middle.x - 13 * s, middle.y + 7 * s}, {middle.x - 3 * s, middle.y - 18 * s}, {middle.x + 3 * s, middle.y + 18 * s}, {middle.x + 13 * s, middle.y - 7 * s}, color, 2 * s);
    else
      list.AddCircleFilled(middle, 6 * s, color);
  }
  const float x = corner.x + tile + 12 * s;
  list.PushClipRect({x, at.y}, {end.x - 4 * s, end.y}, true);
  const auto& fonts = ImGui::GetIO().Fonts->Fonts;
  const auto line = [&](int font, float y, ImU32 ink, const std::string& text) {
    ImGui::PushFont(fonts[font]);
    list.AddText({x, at.y + y * s}, ink, text.c_str());
    ImGui::PopFont();
  };
  line(explorer::Bold, 11, explorer::Text, row.title);
  line(explorer::Small, 33, color, row.line);
  list.PopClipRect();
  return isClicked;
}

void Window::ObjectList() {
  const Stage& stage = *m_session.Scene();
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##filter", "Search by name, type or ID", m_objectFilter, sizeof m_objectFilter);
  KindChoice("##kind", m_objectKind);
  const std::string filter = Lower(m_objectFilter);
  std::vector<std::pair<Key, const Stage::Thing*>> rows;
  for (const auto& [key, thing] : stage.Things()) {
    if (m_objectKind >= 0 && thing.kind != static_cast<Kind>(m_objectKind))
      continue;
    if (!filter.empty() && Lower(thing.title).find(filter) == std::string::npos && LabelOf(TypeOf(*thing.node)).find(filter) == std::string::npos &&
        std::to_string(IdOf(*thing.node)) != filter)
      continue;
    rows.emplace_back(key, &thing);
  }
  ImGui::TextDisabled("%zu of %zu", rows.size(), stage.Things().size());
  ImGui::BeginChild("Rows");
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(rows.size()));
  while (clipper.Step()) {
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
      const auto& [key, thing] = rows[static_cast<std::size_t>(i)];
      const std::string type = thing->kind == Kind::Path ? std::string() : TypeOf(*thing->node);
      ImGui::PushID(static_cast<int>(key));
      if (ListRow({type, thing->title, (type.empty() ? "path" : LabelOf(type)) + "   ID " + std::to_string(IdOf(*thing->node)), thing->kind, m_session.IsSelected(key)})) {
        if (ImGui::GetIO().KeyShift || ImGui::GetIO().KeyCtrl)
          m_session.Toggle(key);
        else
          m_session.Select({key});
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
          m_view.Frame(m_session);
      }
      Hint(thing->title + "\n" + (type.empty() ? "" : type + "\n") + "Double click to go there");
      ImGui::PopID();
    }
  }
  ImGui::EndChild();
}

void Window::Catalog() {
  BuildButtons();
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##filter", "Search", m_typeFilter, sizeof m_typeFilter);
  KindChoice("##kind", m_typeKind);
  const std::string filter = Lower(m_typeFilter);
  std::vector<const TypeEntry*> rows;
  const std::vector<TypeEntry> own = OwnRows();
  std::vector<const TypeEntry*> all;
  for (const auto* const list : {&own, &m_session.Types()})
    for (const TypeEntry& type : *list)
      all.push_back(&type);
  for (const TypeEntry* const one : all) {
    const TypeEntry& type = *one;
    if ((m_typeKind < 0 || type.kind == static_cast<Kind>(m_typeKind)) && (filter.empty() || Lower(type.label).find(filter) != std::string::npos || type.file.find(filter) != std::string::npos))
      rows.push_back(one);
  }
  SpreadFields();
  if (!m_type.empty())
    RemoveOwn();
  ImGui::BeginDisabled(m_type.empty() || m_view.spreading);
  if (ImGui::Button("Add in front of the camera", {-1, 0}))
    m_view.AddInFront(m_session, m_type);
  ImGui::EndDisabled();
  if (!m_view.spreading)
    ImGui::TextDisabled("Or drag it into the level");
  ImGui::BeginChild("Rows");
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(rows.size()));
  while (clipper.Step()) {
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
      const TypeEntry& type = *rows[static_cast<std::size_t>(i)];
      const bool isGroup = type.file.starts_with(kGroupMark);
      ImGui::PushID(type.file.c_str());
      if (ListRow({isGroup ? std::string() : type.file, type.label, isGroup ? "Group of yours" : std::string(InfoOf(type.kind).name) + "   used " + std::to_string(type.used) + " times", type.kind, type.file == m_type}))
        m_type = type.file;
      if (ImGui::BeginDragDropSource()) {
        m_type = type.file;
        ImGui::SetDragDropPayload(kDraggedType, type.file.data(), type.file.size());
        ImGui::TextUnformatted(type.label.c_str());
        ImGui::EndDragDropSource();
      }
      Hint(type.file + (type.kind == Kind::Boss ? "\nAlone he does not fight. The tab Action has whole fights." : ""));
      ImGui::PopID();
    }
  }
  ImGui::EndChild();
}

bool Window::KnownField(const SettingInfo& info, TextNode& part) {
  const auto value = static_cast<long long>(part.Number());
  long long next = value;
  bool isStep = true; // of its own for the undo list. What is typed or pulled is one step as long as it goes on
  if (info.show == Show::Switch) {
    bool isOn = value != 0;
    if (ImGui::Checkbox("##value", &isOn))
      next = isOn;
  } else if (info.show == Show::Color) {
    std::array<float, 3> color{};
    for (std::size_t i = 0; i < color.size(); ++i)
      color[i] = static_cast<float>(value >> (8 * i) & 255) / 255;
    if (ImGui::ColorEdit3("##value", color.data(), ImGuiColorEditFlags_NoInputs)) {
      isStep = false;
      next = value & ~0xFFFFFFLL;
      for (std::size_t i = 0; i < color.size(); ++i)
        next |= std::lround(std::clamp(color[i], 0.0f, 1.0f) * 255) << (8 * i);
    }
    if (ImGui::IsItemActivated())
      ++m_edit;
  } else {
    const std::string now = DescribeValue(info, value);
    const bool isOpen = ImGui::BeginCombo("##value", now.c_str(), ImGuiComboFlags_HeightLargest);
    if (!isOpen)
      Hint(now); // it can be longer than the field
    if (isOpen) {
      for (const Choice& one : info.choices) {
        if (info.show == Show::Choice) {
          if (ImGui::Selectable(one.label, one.value == value))
            next = one.value;
        } else if (bool isOn = (value & one.value) != 0; ImGui::Checkbox(one.label, &isOn)) {
          next = value ^ one.value;
        }
      }
      // For what the choices do not have
      ImGui::Separator();
      int number = static_cast<int>(value);
      ImGui::SetNextItemWidth(130 * Scale());
      if (ImGui::InputInt("as a number", &number, 0, 0) && number != value) {
        next = number;
        isStep = false;
      }
      if (ImGui::IsItemActivated())
        ++m_edit;
      ImGui::EndCombo();
    }
  }
  if (next == value)
    return false;
  if (isStep)
    ++m_edit;
  part.SetNumbers({static_cast<double>(next)});
  return true;
}

bool Window::Field(TextNode& part, const std::string& link) {
  const bool isWay = SameName(part.name, "type") && part.IsText(); // of a path. Objects have a sum of bits with the same name
  const SettingInfo* const known = isWay ? nullptr : FindSetting(part.name, link);
  const float column = 165 * Scale();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::PushClipRect(at, {ImGui::GetWindowPos().x + column - 6 * Scale(), at.y + ImGui::GetFrameHeight()}, true); // long names end at the field
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(isWay ? "Way" : known ? known->label : part.name.c_str());
  ImGui::PopClipRect();
  Hint(known ? std::string(known->label) + "  " + part.name + (*known->help ? "\n" : "") + known->help : isWay ? "Whether it ends, goes round, or comes back" : part.name + "\nIts meaning is not known to the editor.");
  ImGui::SameLine(column);
  ImGui::SetNextItemWidth(-1);
  bool isChanged = false;
  const auto numbers = part.Numbers();
  if (isWay) {
    constexpr std::pair<const char*, const char*> kWays[] = {{"Open", "Once, then it stops"}, {"Closed", "Round and round"}, {"PingPong", "There and back"}};
    const auto now = std::find_if(std::begin(kWays), std::end(kWays), [&](const auto& way) { return SameName(way.first, part.Text()); });
    if (ImGui::BeginCombo("##value", now == std::end(kWays) ? part.Text().c_str() : now->second)) {
      for (const auto& [name, label] : kWays) {
        if (ImGui::Selectable(label, SameName(name, part.Text())) && !SameName(name, part.Text())) {
          part.SetText(name);
          isChanged = true;
          ++m_edit;
        }
      }
      ImGui::EndCombo();
    }
    return isChanged;
  }
  if (known && known->show != Show::Number && part.IsNumber() && numbers.size() == 1)
    return KnownField(*known, part);
  if (part.IsText() && IsPlain(part.Text())) {
    char text[512]{};
    if (part.Text().size() >= sizeof text) {
      ImGui::TextDisabled("a long text");
      return false;
    }
    SDL_strlcpy(text, part.Text().c_str(), sizeof text);
    isChanged = ImGui::InputText("##value", text, sizeof text);
    if (isChanged)
      part.SetText(text);
  } else if (!part.IsNumber() || numbers.empty() || numbers.size() > 4) {
    ImGui::TextDisabled(part.bytes.empty() ? "empty" : "%zu bytes", part.bytes.size());
    return false;
  } else if (part.Kind() == TextNode::kFloat) {
    std::array<float, 4> values{};
    std::transform(numbers.begin(), numbers.end(), values.begin(), [](double n) { return static_cast<float>(n); });
    isChanged = ImGui::DragScalarN("##value", ImGuiDataType_Float, values.data(), static_cast<int>(numbers.size()), 0.05f, nullptr, nullptr, "%.3g");
    if (isChanged)
      part.SetNumbers({values.begin(), values.begin() + static_cast<std::ptrdiff_t>(numbers.size())});
  } else {
    std::array<int, 4> values{};
    std::transform(numbers.begin(), numbers.end(), values.begin(), [](double n) { return static_cast<int>(n); });
    isChanged = ImGui::InputScalarN("##value", ImGuiDataType_S32, values.data(), static_cast<int>(numbers.size()));
    if (isChanged)
      part.SetNumbers({values.begin(), values.begin() + static_cast<std::ptrdiff_t>(numbers.size())});
  }
  if (ImGui::IsItemActivated())
    ++m_edit; // a new step for the undo list
  return isChanged;
}

bool Window::Fields(TextNode& node, int level, const std::string& link) {
  bool isChanged = false;
  for (std::size_t i = 0; i < node.parts.size(); ++i) {
    TextNode& part = node.parts[i];
    ImGui::PushID(static_cast<int>(i));
    if (part.IsGroup()) {
      const std::string name = part.name + (part.text.empty() ? "" : "  " + part.text);
      if (ImGui::TreeNodeEx("##group", level == 0 ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen, "%s", name.c_str())) {
        isChanged = Fields(part, level + 1, link) || isChanged;
        ImGui::TreePop();
      }
    } else if (!SameName(part.name, "id")) {
      isChanged = Field(part, link) || isChanged;
    }
    ImGui::PopID();
  }
  return isChanged;
}

void Window::PlaceFields(const Entry& entry) {
  LevelDocument& document = *m_session.Document();
  const auto row = [&](const char* name, const char* label, const Vector& other, float speed) {
    Vector value = VectorOf(*entry.node, name, other);
    const Vector before = value;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(80 * Scale());
    ImGui::SetNextItemWidth(-1);
    const bool isChanged = ImGui::DragFloat3((std::string("##") + name).c_str(), value.data(), speed, 0, 0, "%.3f");
    if (ImGui::IsItemActivated())
      ++m_edit;
    if (!isChanged)
      return;
    if (!SameName(name, "pos"))
      return document.Change({entry.key}, [&](TextNode& node) { SetVector(node, name, value); }, label, m_edit);
    // Its path comes along, as when it is pulled.
    using namespace vector_math;
    document.Change(document.WithPaths({entry.key}), [&](TextNode& node) {
      if (!IsPath(node))
        return SetVector(node, name, value);
      const auto points = PointsOf(node);
      for (std::size_t i = 0; i < points.size(); ++i)
        MovePoint(node, i, points[i] + (value - before));
    }, "Move", m_edit);
  };
  row("POS", "Position", {}, 0.05f);
  row("ROT", "Turn", {}, 0.5f);
  const auto own = FindOwn(document, TypeOf(*entry.node));
  row("SCALE", own && own->model.file.empty() ? "Size (m)" : "Scale", {1, 1, 1}, 0.01f);
}

void Window::AddSetting(const Entry& entry) {
  const TextNode* const settings = entry.node->Find("actor_variables");
  if (ImGui::Button("Add a setting..."))
    ImGui::OpenPopup("Settings");
  if (!ImGui::BeginPopup("Settings"))
    return;
  ImGui::SetNextItemWidth(260 * Scale());
  ImGui::InputTextWithHint("##filter", "Search", m_settingFilter, sizeof m_settingFilter);
  ImGui::BeginChild("Known", {260 * Scale(), 300 * Scale()});
  for (const SettingInfo& one : AddableSettings()) {
    if ((settings && settings->Find(one.name)) || Lower(one.label).find(Lower(m_settingFilter)) == std::string::npos)
      continue;
    if (ImGui::Selectable(one.label)) {
      m_session.Document()->Change({entry.key}, [&](TextNode& node) {
        TextNode* group = node.Find("actor_variables");
        const auto depth = static_cast<std::uint8_t>(node.depth + 1);
        if (!group)
          group = &node.parts.emplace_back(TextNode::Group("ACTOR_VARIABLES", {}, depth));
        const auto below = static_cast<std::uint8_t>(depth + 1);
        group->parts.push_back(one.isWhole ? TextNode::Whole(one.name, 0, below) : TextNode::Floats(one.name, {one.usual}, below));
        group->count = static_cast<std::uint16_t>(group->parts.size());
      }, std::string("Add ") + one.label);
      ImGui::CloseCurrentPopup();
    }
    Hint(one.help);
  }
  ImGui::EndChild();
  ImGui::EndPopup();
}

void Window::LinkedObjects(const Entry& entry) {
  const LevelDocument& document = *m_session.Document();
  const auto others = document.LinkedTo({entry.key});
  if (others.empty() || !ImGui::CollapsingHeader(("Used by " + std::to_string(others.size()) + " others").c_str()))
    return;
  for (const Key key : others) {
    ImGui::PushID(static_cast<int>(key));
    if (ImGui::Selectable(TitleOf(key).c_str())) {
      m_session.Select({key});
      m_view.Frame(m_session);
    }
    ImGui::PopID();
  }
}

void Window::Inspector() {
  LevelDocument& document = *m_session.Document();
  const std::vector<Key> selected = m_session.Selected();
  const NodePtr node = document.Find(selected.back());
  if (!node)
    return;
  const Entry entry{selected.back(), node};
  const Kind kind = IsPath(*node) ? Kind::Path : KindOf(TypeOf(*node));
  ImGui::PushFont(ImGui::GetIO().Fonts->Fonts[explorer::Title]);
  ImGui::TextUnformatted(selected.size() > 1 ? (std::to_string(selected.size()) + " objects").c_str() : TitleOf(entry.key).c_str());
  ImGui::PopFont();
  if (selected.size() == 1) {
    ImGui::TextColored(ColorOf(kind), "%s", InfoOf(kind).name);
    ImGui::SameLine();
    ImGui::TextDisabled("ID %lld", IdOf(*node));
    if (!IsPath(*node)) {
      ImGui::TextDisabled("%s", LabelIn(document, TypeOf(*node)).c_str());
      Hint(TypeOf(*node));
    }
  }
  ImGui::Dummy({0, 4 * Scale()});
  if (ImGui::Button("Go to"))
    m_view.Frame(m_session);
  ImGui::SameLine();
  if (ImGui::Button("Duplicate"))
    return Duplicate();
  ImGui::SameLine();
  if (ImGui::Button("Delete"))
    return Delete();
  ImGui::Separator();
  if (selected.size() > 1) {
    ImGui::PushTextWrapPos();
    ImGui::TextDisabled("Move, turn and scale them together with the handles. Select one to see its settings.");
    ImGui::PopTextWrapPos();
    TogetherFields();
    return;
  }
  ImGui::PushID(static_cast<int>(entry.key));
  if (!IsPath(*node)) {
    PlaceFields(entry);
    if (IsOwnType(TypeOf(*node)))
      OwnFields(TypeOf(*node));
    ImGui::Dummy({0, 4 * Scale()});
  } else {
    ImGui::TextDisabled(IsAbsolutePath(*node) ? "Its points are fixed places in the level." : "Only the way between its points counts, not where they are.");
  }
  MessageFields(entry);
  if (document.Find(entry.key) != node)
    return ImGui::PopID();
  PathFields(entry);
  if (document.Find(entry.key) != node) // the panel shows the new one in the next frame
    return ImGui::PopID();
  // The settings of the object first, then its links and everything else as it is in the file.
  auto copy = std::make_shared<TextNode>(*node);
  bool isChanged = false;
  if (TextNode* const settings = copy->Find("actor_variables")) {
    ImGui::SeparatorText("Settings");
    ImGui::PushID("settings");
    isChanged = Fields(*settings, 0);
    ImGui::PopID();
  }
  if (!IsPath(*node))
    AddSetting(entry);
  if (isChanged && document.Find(entry.key) == node) {
    document.Replace({{entry.key, copy}}, "Change a setting", m_edit);
    return ImGui::PopID();
  }
  if (!IsPath(*node))
    LinkFields(entry);
  ImGui::SeparatorText("In the file");
  for (std::size_t i = 0; i < copy->parts.size(); ++i) {
    TextNode& part = copy->parts[i];
    if (SameName(part.name, "actor_variables") || SameName(part.name, "pos") || SameName(part.name, "rot") || SameName(part.name, "scale") || IsLink(part))
      continue;
    TextNode alone;
    alone.parts.push_back(std::move(part));
    ImGui::PushID(static_cast<int>(i) + 1000);
    isChanged = Fields(alone, 0) || isChanged;
    ImGui::PopID();
    part = std::move(alone.parts.front());
  }
  if (isChanged && document.Find(entry.key) == node)
    document.Replace({{entry.key, copy}}, "Change a setting", m_edit);
  LinkedObjects(entry);
  if (!IsPath(*node))
    TogetherFields();
  ImGui::PopID();
}

} // namespace vexxed::editor
