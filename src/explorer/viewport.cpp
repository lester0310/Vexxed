#include "window.hpp"

#include "render.hpp"
#include "style.hpp"

#include <aurora/gfx.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace vexxed::explorer {
namespace {

bool PreparingMaterials() {
  // Aurora updates this counter on its pipeline compilation thread.
  const auto& count = aurora_get_stats()->queuedPipelines;
#if defined(__cpp_lib_atomic_ref)
  return std::atomic_ref(const_cast<std::uint32_t&>(count)).load(std::memory_order_relaxed) != 0;
#else
  return __atomic_load_n(&count, __ATOMIC_RELAXED) != 0;
#endif
}

void Toggle(float& x, const char* name, Icon icon, bool& on, bool compact) {
  const float width = compact ? 36 : Measure(name, Bold) + 43;
  if (Hit(name, x, 12, width, 34))
    on = !on;
  const bool hover = ImGui::IsItemHovered();
  Box(x, 12, width, 34, on ? Selected : hover ? Raised : Base, 6);
  Symbol(icon, x + 9, 20, on ? Blue : Muted);
  if (!compact)
    Label(x + 33, 21, name, on ? Blue : Muted, Bold);
  else if (hover || ImGui::IsItemFocused())
    ImGui::SetTooltip("%s", name);
  x += width + 6;
}

bool IconButton(const char* id, Icon icon, float x, float y, bool active, const char* tip) {
  const bool clicked = Hit(id, x, y, 34, 34);
  const bool hover = ImGui::IsItemHovered() || ImGui::IsItemFocused();
  Box(x, y, 34, 34, active ? Selected : hover ? Line : Raised, 6);
  Symbol(icon, x + 8, y + 8, active ? Blue : Text);
  if (hover && tip)
    ImGui::SetTooltip("%s", tip);
  return clicked;
}

Orbit DefaultCamera(bool isLevel) {
  Orbit camera;
  if (isLevel)
    camera.pitch = 0.48f;
  return camera;
}

void Controls(Orbit& camera, float w, float h, bool isLevel) {
  At(0, 58);
  ImGui::InvisibleButton("Orbit", {w * Scale(), h * Scale()}, ImGuiButtonFlags_MouseButtonLeft |
                         ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_EnableNav);
  const auto& io = ImGui::GetIO();
  if (ImGui::IsItemHovered()) {
    camera.Zoom(io.MouseWheel);
    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
      camera = DefaultCamera(isLevel);
  }
  if (ImGui::IsItemActive()) {
    const float dx = io.MouseDelta.x / Scale(), dy = io.MouseDelta.y / Scale();
    if (io.KeyShift || io.MouseDown[1] || io.MouseDown[2]) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
      camera.panX += dx / w;
      camera.panY += dy / h;
    } else if (io.MouseDown[0]) {
      camera.Turn(dx * 0.009f, dy * 0.009f);
    }
  }
  if (io.WantTextInput || io.KeyCtrl || io.KeySuper || io.KeyAlt || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
    return;
  const auto key = [](ImGuiKey code) { return ImGui::IsKeyPressed(code) ? 1.f : 0.f; };
  const float dx = key(ImGuiKey_D) - key(ImGuiKey_A), dy = key(ImGuiKey_S) - key(ImGuiKey_W);
  if (io.KeyShift) {
    camera.panX += dx * 0.04f;
    camera.panY += dy * 0.04f;
  } else {
    camera.Turn(dx * 0.1f, dy * 0.1f);
  }
  camera.Zoom(key(ImGuiKey_Equal) - key(ImGuiKey_Minus));
  if (key(ImGuiKey_R))
    camera = DefaultCamera(isLevel);
}

} // namespace

void Window::PlayClip(const std::string& animation) {
  if (!m_disc || !m_requested || !m_preview || !m_preview->character)
    return;
  const auto& catalog = m_disc->catalog;
  const auto& model = catalog.items[*m_requested].name;
  m_clipError.clear();
  m_loadingClip = animation;
  ExpressionNames expressions;
  if (const auto modelIt = catalog.types.find(model); modelIt != catalog.types.end()) {
    if (const auto clipIt = modelIt->second.find(animation); clipIt != modelIt->second.end())
      expressions = clipIt->second;
  }
  m_worker.LoadClip(model, animation, std::move(expressions));
}

void Window::StopClip() {
  m_loadingClip.clear();
  m_clipError.clear();
  m_playback.Clear();
}

void Window::UpdatePreview() {
  const auto index = m_browser.selected;
  auto& items = m_disc->catalog.items;
  const bool changed = m_requested != index;
  if (changed) {
    m_worker.Cancel();
    m_showImport = true;
    m_requested = index;
    m_preview.reset();
    m_frame.reset();
    m_camera = {};
    StopClip();
    ResetExportClips();
    if (index)
      FindImport();
  }
  if (!index)
    return;
  auto& item = items[*index];
  if (!m_preview) {
    if (!item.triangles || !item.error.empty())
      return;
    if (changed || std::exchange(m_reload, false))
      m_worker.LoadPreview(item.name, m_showImport ? m_import : std::filesystem::path());
    m_preview = m_worker.TakePreview();
    if (!m_preview)
      return;
    item.error = m_preview->error;
    if (!m_preview->warning.empty() && !m_preview->replacement)
      item.warning = m_preview->warning;
    if (!item.error.empty() || !m_preview->warning.empty()) {
      const auto entry = item.name + "\n" + (item.error.empty() ? m_preview->warning : item.error);
      if (std::find(m_log.begin(), m_log.end(), entry) == m_log.end())
        m_log.push_back(entry);
    }
    if (item.error.empty()) {
      m_frame.emplace(m_preview->positions);
      if (!std::exchange(m_keepCamera, false))
        m_camera = DefaultCamera(m_preview->isLevel);
    }
    return;
  }
  if (!m_preview->character)
    return;
  if (auto clip = m_worker.TakeClip()) {
    if (clip->model == item.name && clip->name == m_loadingClip) {
      m_loadingClip.clear();
      if (!clip->warning.empty()) {
        const auto entry = clip->name + "\n" + clip->warning;
        if (std::find(m_log.begin(), m_log.end(), entry) == m_log.end())
          m_log.push_back(entry);
      }
      if (!clip->error.empty()) {
        m_clipError = clip->error;
        m_playback.Clear();
      } else if (!m_playback.Start(*m_preview->character, m_preview->targets, std::move(*clip))) {
        m_clipError = "This animation does not fit the model's skeleton.";
        m_playback.Clear();
      }
    }
  }
  if (m_playback.Active())
    m_playback.Advance(*m_preview->character, ImGui::GetIO().DeltaTime);
}

void Window::PlaybackBar(float w, float y) {
  Box(0, y, w, 54, Panel);
  Rule(y);
  if (!m_loadingClip.empty()) {
    Symbol(Icon::Clip, 18, y + 18, Blue);
    Label(44, y + 18, "Loading " + FileName(m_loadingClip) + "...", Muted, Body, w - 150);
    if (Button("Cancel", Icon::None, w - 98, y + 9, 84))
      StopClip();
    return;
  }
  if (!m_clipError.empty()) {
    Symbol(Icon::Warning, 18, y + 18, Red);
    Label(44, y + 18, m_clipError, Red, Body, w - 120);
    if (Button("Close", Icon::None, w - 84, y + 9, 70))
      m_clipError.clear();
    return;
  }
  if (!m_playback.Active())
    return;

  const auto& io = ImGui::GetIO();
  const bool shortcuts = !io.WantTextInput && !io.KeyCtrl && !io.KeySuper && !io.KeyAlt &&
                         !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
  const auto togglePlay = [&] {
    if (!m_playback.playing && !m_playback.loop && m_playback.Length() > 0 && m_playback.time >= m_playback.Length())
      m_playback.Seek(*m_preview->character, m_preview->targets, 0.f);
    m_playback.playing = !m_playback.playing;
  };
  if (shortcuts) {
    if (ImGui::IsKeyPressed(ImGuiKey_Space))
      togglePlay();
    if (ImGui::IsKeyPressed(ImGuiKey_Comma) || ImGui::IsKeyPressed(ImGuiKey_LeftBracket))
      m_playback.StepFrame(*m_preview->character, m_preview->targets, -1);
    if (ImGui::IsKeyPressed(ImGuiKey_Period) || ImGui::IsKeyPressed(ImGuiKey_RightBracket))
      m_playback.StepFrame(*m_preview->character, m_preview->targets, 1);
  }

  float x = 14;
  if (IconButton("PlayPause", m_playback.playing ? Icon::Pause : Icon::Play, x, y + 10, m_playback.playing,
                 m_playback.playing ? "Pause (Space)" : "Play (Space)"))
    togglePlay();
  x += 40;
  if (IconButton("StopClip", Icon::Stop, x, y + 10, false, "Return to rest pose")) {
    StopClip();
    return;
  }
  x += 40;
  if (IconButton("LoopClip", Icon::Loop, x, y + 10, m_playback.loop, "Loop animation"))
    m_playback.loop = !m_playback.loop;
  x += 40;

  constexpr std::array<float, 4> kSpeeds = {0.25f, 0.5f, 1.f, 2.f};
  char speedLabel[16];
  std::snprintf(speedLabel, sizeof speedLabel, "%gx", m_playback.speed);
  if (Hit("Speed", x, y + 10, 48, 34)) {
    std::size_t next = 0;
    for (std::size_t i = 0; i < kSpeeds.size(); ++i)
      if (std::abs(m_playback.speed - kSpeeds[i]) < 0.01f)
        next = (i + 1) % kSpeeds.size();
    m_playback.speed = kSpeeds[next];
  }
  const bool speedHover = ImGui::IsItemHovered();
  Box(x, y + 10, 48, 34, speedHover ? Line : Raised, 6);
  Label(x + (48 - Measure(speedLabel, Bold)) / 2, y + 19, speedLabel, Text, Bold);
  if (speedHover)
    ImGui::SetTooltip("Playback speed (click to cycle)");
  x += 58;

  char readout[64];
  const float length = m_playback.Length();
  if (w >= 660)
    std::snprintf(readout, sizeof readout, "%.2f / %.2f s  (%zu/%zu)", m_playback.time, length,
                  m_playback.Frame() + 1, std::max<std::size_t>(1, m_playback.FrameCount()));
  else
    std::snprintf(readout, sizeof readout, "%.2f / %.2f s", m_playback.time, length);
  const float readoutWidth = Measure(readout, Small) + 18;
  const float sliderWidth = std::max(60.f, w - x - readoutWidth - 16);

  At(x, y + 15);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {6 * Scale(), 4 * Scale()});
  ImGui::PushStyleColor(ImGuiCol_FrameBg, Base);
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, Raised);
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, Raised);
  ImGui::PushStyleColor(ImGuiCol_SliderGrab, Blue);
  ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(146, 206, 255, 255));
  ImGui::SetNextItemWidth(sliderWidth * Scale());
  float t = m_playback.time;
  if (ImGui::SliderFloat("##timeline", &t, 0.f, std::max(length, 0.001f), ""))
    m_playback.Seek(*m_preview->character, m_preview->targets, t);
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s  ( , / . to step frames )", FileName(m_playback.name).c_str());
  ImGui::PopStyleColor(5);
  ImGui::PopStyleVar();

  Right(w - 16, y + 20, readout, Muted, Small);
}

void Window::Viewport(float height) {
  const bool hasBar = m_playback.Active() || !m_loadingClip.empty() || !m_clipError.empty();
  const float barHeight = hasBar ? 54.f : 0.f;
  const float w = Width(), h = height - 100 - barHeight;
  if (w <= 0 || h <= 0)
    return;
  if (!m_preview || !m_frame) {
    const auto* item = m_requested ? &m_disc->catalog.items[*m_requested] : nullptr;
    const bool level = item && Browser::KindOf(*item) == Browser::Kind::Levels;
    const bool bad = item && !item->error.empty();
    Box(0, 0, w, height, Base);
    Symbol(bad ? Icon::Warning : level ? Icon::Layers : Icon::Cube, w / 2 - 18, height / 2 - 43, bad ? Red : Muted, 36);
    const char* text = bad ? "Preview unavailable" : !item ? "Select a model or level" :
                       !item->triangles ? (level ? "This level has no triangles" : "This model has no triangles") :
                       level ? "Loading level..." : "Loading model...";
    Label((w - Measure(text)) / 2, height / 2 + 10, text, Muted);
    return;
  }
  const bool compact = w < 550;
  Box(0, 0, w, 58, Base);
  float x = 14;
  Toggle(x, "Textures", Icon::Picture, m_textured, compact);
  Toggle(x, "Wireframe", Icon::Cube, m_wire, compact);
  if (m_preview->character)
    Toggle(x, "Bones", Icon::Bone, m_bones, compact);
  if (w > 612)
    Right(w - 155, 22, "Background");
  At(w - 145, 13);
  ImGui::PushStyleColor(ImGuiCol_Border, Muted);
  if (ImGui::ColorButton("Background", {m_background[0], m_background[1], m_background[2], 1},
                         ImGuiColorEditFlags_NoAlpha, {32 * Scale(), 32 * Scale()}))
    ImGui::OpenPopup("Background color");
  ImGui::PopStyleColor();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12 * Scale(), 12 * Scale()});
  if (ImGui::BeginPopup("Background color")) {
    ImGui::TextUnformatted("Background");
    ImGui::SetNextItemWidth(215 * Scale());
    ImGui::ColorPicker3("##color", m_background.data(), ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoInputs);
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar();
  if (Button("Reset", Icon::None, w - 98, 11, 82))
    m_camera = DefaultCamera(m_preview->isLevel);
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("Reset camera (R)");
  Controls(m_camera, w, h, m_preview->isLevel);
  const auto display = ImGui::GetIO().DisplaySize;
  const auto start = Point(0, 58);
  const explorer::Viewport viewport{start.x / display.x, start.y / display.y, w * Scale() / display.x,
                                    h * Scale() / display.y, w / h, m_wire, m_bones, m_background};
  m_preview->ShowTextures(m_textured);
  const Framing& activeFrame = (m_playback.Active() && m_playback.framing) ? *m_playback.framing : *m_frame;
  viewport.Draw(*m_preview, activeFrame, m_camera, static_cast<float>(ImGui::GetTime()),
                m_playback.Active() ? &m_playback : nullptr);
  if (PreparingMaterials()) {
    Box(12, 70, 169, 32, Base, 6);
    Label(24, 79, "Preparing materials...", Muted);
  }
  if (hasBar)
    PlaybackBar(w, height - 42 - barHeight);
  Box(0, height - 42, w, 42, Base);
  Rule(height - 42);
  Label(18, height - 27, compact ? "Drag to orbit   /   Shift to pan" : "Drag to orbit     /     Shift + drag to pan     /     Scroll to zoom",
        Muted, Small);
  Right(w - 17, height - 27, std::to_string(std::lround(m_camera.zoom * 100)) + "%", Text);
  if (ImGui::IsMouseHoveringRect(Point(0, height - 42), Point(w, height)))
    ImGui::SetTooltip("W A S D to orbit, Shift + W A S D to pan, + / - to zoom, R to reset");
}

} // namespace vexxed::explorer
