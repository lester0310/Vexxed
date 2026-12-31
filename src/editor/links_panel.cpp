// What an object does: the path that it follows, and its links as a list that can be changed.
#include "window.hpp"

#include "link_parts.hpp"
#include "path_edit.hpp"

#include "explorer/style.hpp"
#include "files/links.hpp" // SameName
#include "files/tree_archive.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace vexxed::editor {

using explorer::Scale;
using namespace vector_math;

namespace {

void Hint(const char* text) {
  if (*text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s", text);
}

// Returns the one that has just been chosen
const LinkKind* ChooseKind(const char* label, const std::vector<LinkKind>& kinds) {
  const LinkKind* out = nullptr;
  if (ImGui::Button(label))
    ImGui::OpenPopup(label);
  if (!ImGui::BeginPopup(label))
    return nullptr;
  for (const LinkKind& kind : kinds) {
    if (ImGui::Selectable(kind.label))
      out = &kind;
    Hint(kind.help);
  }
  ImGui::EndPopup();
  return out;
}

// What the numbers below mean, if the editor knows it
void Explain(const TextNode& node, const std::vector<LinkKind>& kinds) {
  const auto known = std::find_if(kinds.begin(), kinds.end(), [&](const LinkKind& kind) { return SameName(kind.kind, node.text) && *kind.help; });
  if (known == kinds.end())
    return;
  ImGui::PushTextWrapPos();
  ImGui::TextDisabled("%s", known->help);
  ImGui::PopTextWrapPos();
}

// All that is the same for each cause or event has its own place, or is not needed often.
constexpr std::array kCommon = {"cm", "cr", "cp", "cc", "targetid", "ef", "ex", "ep", "er", "el", "ee", "es", "ea"};

TextNode OwnParts(const TextNode& node) {
  TextNode out;
  for (const TextNode& part : node.parts)
    if (std::none_of(kCommon.begin(), kCommon.end(), [&](const char* name) { return SameName(part.name, name); }))
      out.parts.push_back(part);
  return out;
}

void TakeParts(TextNode& node, const TextNode& own) {
  std::size_t next = 0;
  for (TextNode& part : node.parts)
    if (next < own.parts.size() && std::none_of(kCommon.begin(), kCommon.end(), [&](const char* name) { return SameName(part.name, name); }))
      part = own.parts[next++];
}

} // namespace

// -- Paths ----------------------------------------------------------------------------------------------------------------

void Window::PointFields(Key path) {
  LevelDocument& document = *m_session.Document();
  const NodePtr node = document.Find(path);
  const auto points = PointsOf(*node);
  if (!m_session.point || *m_session.point >= points.size() || !m_session.IsSelected(path)) {
    ImGui::TextDisabled("Click on a point for its times.");
    return;
  }
  const std::size_t point = *m_session.point;
  ImGui::Text("Point %zu of %zu", point + 1, points.size());
  PointTimes times = TimesOf(*node, point);
  const auto field = [&](const char* label, float& value, const char* help) {
    ImGui::SetNextItemWidth(90 * Scale());
    const bool isChanged = ImGui::DragFloat(label, &value, 0.05f, 0, 600, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemActivated())
      ++m_edit;
    Hint(help);
    if (isChanged)
      document.Change({path}, [&](TextNode& one) { SetTimes(one, point, times); }, label, m_edit);
  };
  field("to get here", times.travel, "From the point before");
  field("waits here", times.pause, "");
  if (ImGui::Button("Add one after it")) {
    const bool isLast = point + 1 == points.size();
    const Vector place = isLast ? points[point] + (points[point] - points[point - 1]) * 0.5f : (points[point] + points[point + 1]) * 0.5f;
    InsertPoint(document, path, point + 1, place, ++m_edit);
    m_session.point = point + 1;
  }
  ImGui::SameLine();
  ImGui::BeginDisabled(points.size() <= 2);
  if (ImGui::Button("Remove it")) {
    RemovePoint(document, path, point);
    m_session.point.reset();
  }
  ImGui::EndDisabled();
  Hint("A path needs two points");
}

void Window::PathFields(const Entry& entry) {
  LevelDocument& document = *m_session.Document();
  const Kind kind = IsPath(*entry.node) ? Kind::Path : KindOf(TypeOf(*entry.node));
  const auto path = kind == Kind::Path ? std::optional(entry.key) : PathOf(document, entry.key);
  if (!path) {
    if (kind != Kind::Enemy && kind != Kind::Platform && kind != Kind::Prop && kind != Kind::Pickup && kind != Kind::Other && kind != Kind::Device)
      return;
    if (TypeOf(*entry.node).find("flemblossom") != std::string::npos)
      return; // a plant
    if (ImGui::Button("Give it a path")) {
      const Key made = AddPath(document, entry.key, kind == Kind::Enemy ? Vector{6, 0, 0} : Vector{0, 5, 0}, ++m_edit);
      m_session.Select({made});
      m_session.point = 1;
      m_view.tool = Tool::Move;
      m_view.showsMovement = true;
    }
    Hint(kind == Kind::Enemy ? "The way that it walks until it sees Vexx, if it is one that walks.\nThen you can pull the points and add more"
                             : "It goes there and back between two points. Then you can pull them and add more");
    return;
  }
  const NodePtr node = document.Find(*path);
  if (PointsOf(*node).size() < 2)
    return;
  ImGui::SeparatorText("Path");
  float speed = SpeedOf(*node);
  ImGui::SetNextItemWidth(90 * Scale());
  const bool isFaster = ImGui::DragFloat("speed", &speed, 0.05f, 0.1f, 60, "%.1f m/s", ImGuiSliderFlags_AlwaysClamp);
  if (ImGui::IsItemActivated())
    ++m_edit;
  Hint("The same on all of the way");
  if (isFaster)
    return document.Change({*path}, [&](TextNode& one) { SetSpeed(one, speed); }, "Speed", m_edit);
  bool isStraight = IsStraight(*node);
  if (ImGui::Checkbox("Straight", &isStraight))
    return document.Change({*path}, [&](TextNode& one) { SetStraight(one, isStraight); }, "Shape of the path", ++m_edit);
  Hint("From point to point, slower near each of them. Else it is one round curve");
  ImGui::SameLine();
  ImGui::Checkbox("Show the movement", &m_view.showsMovement);
  Hint("Lets everything with a path move in the picture");
  if (kind != Kind::Path) {
    bool waits = WaitsForLink(*entry.node);
    if (kind != Kind::Enemy) {
      if (ImGui::Checkbox("Waits for a link", &waits))
        return document.Change({entry.key}, [&](TextNode& one) { SetWaitsForLink(one, waits); }, "Wait at the start", ++m_edit);
      Hint("It stands still until the event \"Starts on its path\", such as from a puzzle");
    }
    if (ImGui::Button("Edit its points")) {
      m_session.Select({*path});
      m_session.point = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove the path"))
      LeavePath(document, entry.key, ++m_edit);
    return;
  }
  bool isDrawing = m_view.drawnPath == path;
  if (ImGui::Checkbox("Add points with clicks", &isDrawing))
    m_view.drawnPath = isDrawing ? path : std::nullopt;
  Hint("Each click in the picture adds one at the end. Esc ends it");
  PointFields(*path);
}

// -- Links ----------------------------------------------------------------------------------------------------------------

std::string Window::DescribeTarget(const TextNode& event, long long self) {
  const long long id = TargetOf(event, self);
  if (id == 0)
    return DescribeOtherTarget(event);
  if (id == self)
    return "itself";
  const auto key = m_session.Document()->FindId(id);
  return key ? TitleOf(*key) : "an object that is not there";
}

std::optional<long long> Window::ChooseObject(const char* label) {
  std::optional<long long> out;
  if (ImGui::SmallButton(label)) {
    m_targetFilter[0] = 0;
    ImGui::OpenPopup("Objects");
  }
  if (!ImGui::BeginPopup("Objects"))
    return out;
  if (ImGui::IsWindowAppearing())
    ImGui::SetKeyboardFocusHere();
  ImGui::SetNextItemWidth(280 * Scale());
  ImGui::InputTextWithHint("##filter", "Search", m_targetFilter, sizeof m_targetFilter);
  ImGui::BeginChild("Rows", {280 * Scale(), 300 * Scale()});
  const std::string filter = CleanFileName(m_targetFilter);
  for (const auto& [key, thing] : m_session.Scene()->Things()) {
    if (thing.kind == Kind::Path || (!filter.empty() && CleanFileName(thing.title).find(filter) == std::string::npos))
      continue;
    if (ImGui::Selectable((thing.title + "##" + std::to_string(key)).c_str())) {
      out = IdOf(*thing.node);
      ImGui::CloseCurrentPopup();
    }
  }
  ImGui::EndChild();
  ImGui::EndPopup();
  return out;
}

void Window::LinkFields(const Entry& entry) {
  LevelDocument& document = *m_session.Document();
  const long long self = IdOf(*entry.node);
  auto copy = std::make_shared<TextNode>(*entry.node);
  bool isChanged = false;
  const auto step = [&] { ++m_edit, isChanged = true; }; // of the undo list
  ImGui::SeparatorText("What happens when");
  std::optional<std::size_t> lost;
  for (std::size_t i = 0; i < copy->parts.size(); ++i) {
    TextNode& link = copy->parts[i];
    TextNode* const cause = IsLink(link) ? link.Find("cause") : nullptr;
    TextNode* const events = cause ? link.Find("events") : nullptr;
    if (!events)
      continue;
    ImGui::PushID(static_cast<int>(i));
    const bool isOpen = ImGui::TreeNodeEx("##link", ImGuiTreeNodeFlags_AllowOverlap, "%s", DescribeCause(*cause).c_str());
    if (const std::string comment = WordsOf(link, "comment"); !comment.empty())
      Hint(comment.c_str());
    if (!isOpen) {
      ImGui::PopID();
      continue;
    }
    ImGui::PushID("cause");
    Explain(*cause, KnownCauses());
    TextNode own = OwnParts(*cause);
    if (Fields(own, 1, cause->text)) {
      TakeParts(*cause, own);
      isChanged = true;
    }
    if (TextNode* const rest = cause->Find("cr"); rest && rest->IsNumber()) {
      bool isOnce = rest->Number() < 0;
      if (ImGui::Checkbox("Only once", &isOnce)) {
        rest->SetNumbers({isOnce ? -1.0 : 0.0});
        step();
      }
    }
    ImGui::PopID();
    std::optional<std::size_t> gone;
    for (std::size_t n = 0; n < events->parts.size(); ++n) {
      TextNode& event = events->parts[n];
      ImGui::PushID(static_cast<int>(n));
      const std::string text = DescribeTarget(event, self) + ": " + DescribeEvent(event);
      if (ImGui::TreeNodeEx("##event", ImGuiTreeNodeFlags_None, "%s", text.c_str())) {
        Explain(event, KnownEvents());
        TextNode parts = OwnParts(event);
        if (Fields(parts, 1, event.text)) {
          TakeParts(event, parts);
          isChanged = true;
        }
        if (const auto id = ChooseObject("Other object...")) {
          for (TextNode& part : event.parts) {
            if (SameName(part.name, "targetid"))
              part.SetNumbers({static_cast<double>(*id)});
            else if (SameName(part.name, "es"))
              part.SetNumbers({0});
          }
          step();
        }
        ImGui::SameLine();
        if (const long long id = TargetOf(event, self); id != 0 && id != self && ImGui::SmallButton("Go there"))
          if (const auto key = document.FindId(id)) {
            m_session.Select({*key});
            m_view.Frame(m_session);
          }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove"))
          gone = n;
        ImGui::TreePop();
      } else {
        Hint(text.c_str());
      }
      ImGui::PopID();
    }
    if (gone) {
      auto parts = std::move(events->parts);
      parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(*gone));
      *events = TextNode::Group(events->name, std::move(parts), events->depth);
      step();
    }
    if (const LinkKind* const kind = ChooseKind("Then also...", KnownEvents())) {
      AddEvent(link, EventPart(kind->kind, self, kind->usual));
      step();
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove this link"))
      lost = i;
    ImGui::TreePop();
    ImGui::PopID();
  }
  if (lost) {
    copy->parts.erase(copy->parts.begin() + static_cast<std::ptrdiff_t>(*lost));
    step();
  }
  if (const LinkKind* const kind = ChooseKind("Add: when...", KnownCauses())) {
    AddLink(*copy, LinkPart(CausePart(kind->kind, kind->usual), {}));
    step();
  }
  if (isChanged && document.Find(entry.key) == entry.node)
    document.Replace({{entry.key, copy}}, "Change a link", m_edit);
}

} // namespace vexxed::editor
