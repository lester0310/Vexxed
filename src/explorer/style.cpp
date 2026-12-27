#include "style.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace vexxed::explorer {

void SetUpStyle(const AuroraWindowSize* size) {
  auto& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  const float density = size->width ? static_cast<float>(size->native_fb_width) / size->width : 1;
  const float scale = std::max(1.f, size->scale / std::max(1.f, density));
  io.FontGlobalScale = scale / 2;
#if defined(__APPLE__)
  const char* normal = "/System/Library/Fonts/Supplemental/Arial.ttf";
  const char* bold = "/System/Library/Fonts/Supplemental/Arial Bold.ttf";
#elif defined(_WIN32)
  const char* normal = "C:/Windows/Fonts/segoeui.ttf";
  const char* bold = "C:/Windows/Fonts/seguisb.ttf";
#else
  const char* normal = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
  const char* bold = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf";
#endif
  const auto add = [&](const char* path, float pixels) {
    std::error_code error;
    if (std::filesystem::is_regular_file(path, error) && io.Fonts->AddFontFromFileTTF(path, pixels * 2))
      return;
    ImFontConfig config;
    config.SizePixels = pixels * 2;
    io.Fonts->AddFontDefault(&config);
  };
  add(normal, 15);
  add(normal, 13);
  add(bold, 15);
  add(bold, 21);
  add(bold, 30);

  auto& style = ImGui::GetStyle();
  style.WindowPadding = {8, 6};
  style.ItemSpacing = {0, 0};
  style.WindowBorderSize = style.ChildBorderSize = 0;
  style.PopupRounding = style.FrameRounding = 6;
  style.FramePadding = {10, 10};
  style.ScrollbarSize = 10;
  style.ScaleAllSizes(scale);
  const auto color = [&](ImGuiCol key, ImU32 value) { style.Colors[key] = ImGui::ColorConvertU32ToFloat4(value); };
  color(ImGuiCol_Text, Text);
  color(ImGuiCol_TextDisabled, Muted);
  color(ImGuiCol_WindowBg, Base);
  color(ImGuiCol_PopupBg, Raised);
  color(ImGuiCol_Border, Line);
  color(ImGuiCol_FrameBg, Base);
  color(ImGuiCol_FrameBgHovered, Base);
  color(ImGuiCol_FrameBgActive, Base);
  color(ImGuiCol_HeaderHovered, Selected);
  color(ImGuiCol_NavCursor, Blue);
  color(ImGuiCol_ScrollbarBg, 0);
  color(ImGuiCol_ScrollbarGrab, IM_COL32(76, 95, 119, 255));
}

float Scale() { return ImGui::GetIO().FontGlobalScale * 2; }

ImVec2 Point(float x, float y) {
  const auto p = ImGui::GetWindowPos();
  return {p.x + x * Scale() - ImGui::GetScrollX(), p.y + y * Scale() - ImGui::GetScrollY()};
}

void At(float x, float y) { ImGui::SetCursorPos({x * Scale(), y * Scale()}); }
float Width() { return ImGui::GetWindowWidth() / Scale(); }

void Box(float x, float y, float w, float h, ImU32 color, float radius) {
  ImGui::GetWindowDrawList()->AddRectFilled(Point(x, y), Point(x + w, y + h), color, radius * Scale());
}

void Rule(float y) { Box(0, y, Width(), 1, Line); }

static ImFont* Face(Font font) { return ImGui::GetIO().Fonts->Fonts[font]; }
static float Size(Font font) { return Face(font)->FontSize * ImGui::GetIO().FontGlobalScale; }

float Measure(const std::string& text, Font font) {
  return Face(font)->CalcTextSizeA(Size(font), 1e6f, 0, text.c_str()).x / Scale();
}

void Label(float x, float y, const std::string& text, ImU32 color, Font font, float width) {
  const auto draw = [&](const char* s) {
    ImGui::GetWindowDrawList()->AddText(Face(font), Size(font), Point(x, y), color, s);
  };
  if (width > 0 && Measure(text, font) > width) {
    const char* end = nullptr;
    Face(font)->CalcTextSizeA(Size(font), std::max(0.f, width - Measure("...", font)) * Scale(), 0, text.c_str(), nullptr, &end);
    draw((std::string(text.c_str(), end) + "...").c_str());
  } else {
    draw(text.c_str());
  }
}

void Right(float x, float y, const std::string& text, ImU32 color, Font font) {
  Label(x - Measure(text, font), y, text, color, font);
}

bool Hit(const char* id, float x, float y, float w, float h) {
  At(x, y);
  const bool clicked = ImGui::InvisibleButton(id, {w * Scale(), h * Scale()}, ImGuiButtonFlags_EnableNav);
  if (ImGui::IsItemHovered())
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  return clicked;
}

bool Button(const char* name, Icon icon, float x, float y, float w, bool primary) {
  const bool clicked = Hit(name, x, y, w, 36);
  const bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
  const auto ink = primary ? Base : Text;
  Box(x, y, w, 36, primary ? (over ? IM_COL32(146, 206, 255, 255) : Blue) : (over ? Line : Raised), 6);
  const float left = x + (w - Measure(name, Bold) - (icon == Icon::None ? 0 : 25)) / 2;
  Symbol(icon, left, y + 9, ink);
  Label(left + (icon == Icon::None ? 0 : 25), y + 10, name, ink, Bold);
  return clicked;
}

std::string FileName(const std::string& path) { return path.substr(path.find_last_of("/\\") + 1); }

std::string Count(std::size_t n) {
  auto text = std::to_string(n);
  for (auto i = text.size(); i > 3; i -= 3)
    text.insert(i - 3, ",");
  return text;
}

} // namespace vexxed::explorer
