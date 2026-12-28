#include "window.hpp"

#include "style.hpp"

#include <cstdio>
#include <utility>

namespace vexxed::explorer {
namespace {

float Paragraph(float y, const std::string& text, ImU32 color) {
  At(21, y);
  ImGui::PushTextWrapPos((Width() - 24) * Scale());
  ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s", text.c_str());
  ImGui::PopTextWrapPos();
  return ImGui::GetCursorPosY() / Scale() + 15;
}

void Metric(float x, float y, const char* title, std::size_t value) {
  Label(x, y, title, Muted, Small);
  Label(x, y + 21, Count(value), Text, Title);
}

bool Section(float& y, const char* title, std::size_t count, bool& open) {
  Rule(y);
  if (Hit(title, 12, y + 3, Width() - 30, 42))
    open = !open;
  Label(21, y + 16, title, ImGui::IsItemHovered() ? Blue : Text, Bold, Width() - 110);
  Right(Width() - 51, y + 17, Count(count));
  Symbol(open ? Icon::Down : Icon::Right, Width() - 39, y + 17, Muted, 14);
  y += 48;
  return open;
}

void FileRow(float& y, Icon icon, const std::string& name, const char* length = "") {
  Symbol(icon, 22, y + 6, Muted, 15);
  Label(47, y + 7, FileName(name), Text, Small, Width() - (*length ? 125 : 72));
  Right(Width() - 24, y + 7, length);
  if (ImGui::IsMouseHoveringRect(Point(19, y), Point(Width() - 20, y + 27)))
    ImGui::SetTooltip("%s", name.c_str());
  y += 28;
}

bool Checkbox(const char* id, float x, float y, bool checked) {
  const bool clicked = Hit(id, x, y, 22, 24);
  const bool hover = ImGui::IsItemHovered();
  auto* draw = ImGui::GetWindowDrawList();
  const ImVec2 a = Point(x + 3, y + 4), b = Point(x + 19, y + 20);
  if (checked) {
    draw->AddRectFilled(a, b, Blue, 4 * Scale());
    const ImVec2 tick[3] = {Point(x + 6, y + 12), Point(x + 10, y + 16), Point(x + 16, y + 8)};
    draw->AddPolyline(tick, 3, Base, 0, 2.f * Scale());
  } else {
    draw->AddRectFilled(a, b, hover ? Raised : Base, 4 * Scale());
    draw->AddRect(a, b, hover ? Blue : Line, 4 * Scale(), 0, 1.3f * Scale());
  }
  return clicked;
}

bool SmallLink(const char* id, const char* label, float x, float y) {
  const float w = Measure(label, Small) + 8;
  const bool clicked = Hit(id, x - 4, y - 3, w, 22);
  Label(x, y, label, ImGui::IsItemHovered() ? Blue : Muted, Small);
  return clicked;
}

} // namespace

void Window::ResetExportClips() {
  m_exportItemIndex = m_browser.selected;
  m_exportClips.clear();
  if (!m_disc || !m_browser.selected)
    return;
  const auto& catalog = m_disc->catalog;
  for (const auto index : m_browser.clips.preferred) {
    if (catalog.animations[index].error.empty())
      m_exportClips.insert(catalog.animations[index].name);
  }
}

void Window::Details(float) {
  const auto& catalog = m_disc->catalog;
  if (m_exportItemIndex != m_browser.selected)
    ResetExportClips();
  if (std::exchange(m_resetDetails, false)) {
    ImGui::SetScrollY(0);
    m_otherOpen = false;
  }
  const float w = Width();
  Label(21, 27, "DETAILS", Muted, Small);
  if (!m_browser.selected) {
    Label(21, 68, "No item selected", Muted);
    return;
  }
  const auto& item = catalog.items[*m_browser.selected];
  const bool level = Browser::KindOf(item) == Browser::Kind::Levels;
  if (Hit("Copy path", w - 52, 17, 32, 32))
    ImGui::SetClipboardText(item.name.c_str());
  Symbol(Icon::Copy, w - 45, 24, ImGui::IsItemHovered() ? Blue : Muted);
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("Copy file path");
  Label(21, 58, item.label, Text, Title, w - 42);
  auto path = item.name;
  const auto slash = path.rfind('\\');
  if (slash != std::string::npos && Measure(path) > w - 48)
    path.insert(slash + 1, "\n");
  float y = Paragraph(91, path, Muted);
  if (!item.error.empty()) {
    Paragraph(y + 10, item.error, Red);
    return;
  }
  if (!level && !item.warning.empty())
    y = Paragraph(y, item.warning, Amber);
  Rule(y);
  Metric(21, y + 19, "Triangles", item.triangles);
  Metric(w / 2 + 8, y + 19, "Vertices", item.vertices);
  Metric(21, y + 82, level ? "Objects" : "Bones", level ? item.objects : item.bones);
  Metric(w / 2 + 8, y + 82, "Textures", item.textures.size());
  y += 146;

  if (item.triangles > 0 || level) {
    const bool busy = !m_exportingPath.empty();
    if (busy) {
      Box(21, y, w - 42, 36, Raised, 6);
      Label(21 + (w - 42 - Measure("Exporting...", Bold)) / 2, y + 10, "Exporting...", Muted, Bold);
    } else if (Button("Export GLB...", Icon::Export, 21, y, w - 42, true)) {
      PickExport();
    }
    if (!busy && ImGui::IsItemHovered())
#if defined(__APPLE__)
      ImGui::SetTooltip("Export as a glTF Binary (.glb) for Blender (Cmd+E)");
#else
      ImGui::SetTooltip("Export as a glTF Binary (.glb) for Blender (Ctrl+E)");
#endif
    y += 44;
    if (item.bones) {
      const auto n = m_exportClips.size();
      const std::string caption = n == 0 ? "Rest pose only"
                                         : "Includes " + Count(n) + (n == 1 ? " animation" : " animations");
      Label(21, y, caption, Muted, Small, w - 42);
      y += 24;
    }
    if (!level)
      y = ImportDetails(y);
  }

  if (level) {
    if (!item.warning.empty())
      y = Paragraph(y, item.warning, Amber);
    y = Paragraph(y, "Level exports omit the sky and game lighting. Characters stand still.", Muted);
  }
  if (Section(y, "Textures", item.textures.size(), m_texturesOpen)) {
    if (item.textures.empty())
      y = Paragraph(y, "No textures", Muted);
    for (const auto& name : item.textures)
      FileRow(y, Icon::Picture, name);
    y += 10;
  }
  const auto list = [&](const char* title, const char* idPrefix, const std::vector<std::size_t>& indices, bool& open) {
    if (!Section(y, title, indices.size(), open))
      return;
    if (!indices.empty()) {
      float lx = 21;
      if (SmallLink((std::string(idPrefix) + "_all").c_str(), "Select all", lx, y)) {
        for (const auto index : indices)
          if (catalog.animations[index].error.empty())
            m_exportClips.insert(catalog.animations[index].name);
      }
      lx += Measure("Select all", Small) + 16;
      if (SmallLink((std::string(idPrefix) + "_none").c_str(), "Select none", lx, y)) {
        for (const auto index : indices)
          m_exportClips.erase(catalog.animations[index].name);
      }
      y += 24;
    }
    for (const auto index : indices) {
      const auto& clip = catalog.animations[index];
      const bool active = m_playback.Active() && m_playback.name == clip.name;
      const bool loading = m_loadingClip == clip.name;
      const bool checked = m_exportClips.contains(clip.name);
      const bool valid = clip.error.empty();
      char length[32];
      std::snprintf(length, sizeof length, "%.2f s", static_cast<double>(clip.frames - 1) / clip.framesPerSecond);

      ImGui::PushID(static_cast<int>(index));
      if (active || loading)
        Box(12, y - 1, w - 24, 28, Selected, 6);
      if (valid && Checkbox("##exp", 18, y + 1, checked)) {
        if (checked)
          m_exportClips.erase(clip.name);
        else
          m_exportClips.insert(clip.name);
      }
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip(checked ? "Included in GLB export" : "Excluded from GLB export");

      if (Hit("##play", 44, y - 1, w - 58, 28)) {
        if (active || loading)
          StopClip();
        else if (valid)
          PlayClip(clip.name);
      }
      const bool hover = ImGui::IsItemHovered();
      if (hover && !active && !loading)
        Box(44, y - 1, w - 58, 28, Raised, 6);
      Symbol(active && m_playback.playing ? Icon::Pause : Icon::Play, 49, y + 5,
             active || loading ? Blue : valid ? (hover ? Blue : Muted) : Red, 15);
      Label(71, y + 6, FileName(clip.name),
            active || loading ? Blue : valid ? Text : Red, active ? Bold : Small, w - 142);
      Right(w - 22, y + 6, length, active ? Blue : Muted);
      if (hover)
        ImGui::SetTooltip("%s\n%s", clip.name.c_str(),
                          !valid ? clip.error.c_str() : active ? "Click to stop" : "Click to preview animation");
      ImGui::PopID();
      y += 28;
    }
    y += 10;
  };
  if (item.bones) {
    list("Animations", "pref", m_browser.clips.preferred, m_clipsOpen);
    if (!m_browser.clips.other.empty())
      list("Other compatible animations", "other", m_browser.clips.other, m_otherOpen);
  }
  At(0, y);
  ImGui::Dummy({1, 12 * Scale()});
}

} // namespace vexxed::explorer
