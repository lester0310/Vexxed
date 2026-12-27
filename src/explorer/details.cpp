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

} // namespace

void Window::Details(float) {
  const auto& catalog = m_disc->catalog;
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
  const auto list = [&](const char* title, const std::vector<std::size_t>& indices, bool& open) {
    if (!Section(y, title, indices.size(), open))
      return;
    for (const auto index : indices) {
      const auto& clip = catalog.animations[index];
      char length[32];
      std::snprintf(length, sizeof length, "%.2f s", static_cast<double>(clip.frames - 1) / clip.framesPerSecond);
      FileRow(y, Icon::Clip, clip.name, length);
    }
    y += 10;
  };
  if (item.bones) {
    list("Animations", m_browser.clips.preferred, m_clipsOpen);
    if (!m_browser.clips.other.empty())
      list("Other compatible animations", m_browser.clips.other, m_otherOpen);
  }
  At(0, y);
  ImGui::Dummy({1, 12 * Scale()});
}

} // namespace vexxed::explorer
