#include "app/frame_overlay.hpp"

#include "menu/action_buttons.hpp"
#include "video/picture.hpp"
#include "video/text.hpp"

#include <aurora/aurora.h>
#include <aurora/gfx.h>
#include <aurora/imgui.h>

#include <cstdio>
#include <string_view>

namespace vexxed {
namespace {

bool IsPhone() {
#ifdef __ANDROID__
  return true;
#else
  return showsActions; // to try it on a computer
#endif
}

} // namespace

bool DrawPhoneNumbers(const FrameTimes& times, const LoadingScreen* writing, const TouchControls& touch, bool showsAll, bool hasPage) {
  if (!IsPhone() || !writing)
    return false;
  constexpr float kRateHeight = 17, kHeight = 13, kStep = 16, kEdge = 6; // units: 1 is about 0.14 mm
  const auto summary = times.Summarize(60);
  const Font& font = writing->Writing();
  const auto width = [&](std::string_view text, float height) { return font.Width(text) * height / font.LineHeight(); };
  const auto print = [&](std::string_view text, float x, float y, float height, const Color& color) {
    const Color shadow{0, 0, 0, 200};
    const float scale = height / font.LineHeight();
    PrintText(font, writing->Letters(), text, x + 1, y + 1, {scale, shadow, shadow});
    PrintText(font, writing->Letters(), text, x, y, {scale, color, color});
  };
  const auto number = [](const char* format, double value) {
    char text[32];
    std::snprintf(text, sizeof(text), format, value);
    return std::string(text);
  };
  constexpr Color kName{170, 200, 235, 255}, kValue{255, 255, 255, 255};
  SetUpFlatDrawing();
  UseWholeScreen();

  const std::string rate = number("%.0f FPS", summary.whole.average > 0 ? 1000 / summary.whole.average : 0);
  const TouchControls::Area& safe = touch.Safe();
  constexpr float kPauseEnds = 30, kPageBegins = 48; // from the middle of Pause; the page with the settings
  const float rateWidth = width(rate, kRateHeight), middle = safe.top + 28;
  const float x = hasPage ? kPageBegins - kEdge - rateWidth : (safe.left + safe.right) / 2 + kPauseEnds + kEdge;
  DrawBox({0, 0, 0}, 0.45f, {x - kEdge, middle - kRateHeight / 2 - 3, x + rateWidth + kEdge, middle + kRateHeight / 2 + 3});
  print(rate, x, middle - kRateHeight / 2, kRateHeight, kValue);
  if (!showsAll || hasPage)
    return true;

  // Below what he has, and above the stick
  constexpr float kWidth = 186, kAverageEnds = 126, kTop = 104;
  const float left = safe.left + 14;
  float y = safe.top + kTop;
  DrawBox({0, 0, 0}, 0.5f, {left - kEdge, y - 4, left + kWidth + kEdge, y + static_cast<float>(FrameTimes::kParts + 4) * kStep + 2});
  const auto add = [&](std::string_view name, const std::string& average, const std::string& slow, const Color& color) {
    print(name, left, y, kHeight, kName);
    print(average, left + kAverageEnds - width(average, kHeight), y, kHeight, color);
    print(slow, left + kWidth - width(slow, kHeight), y, kHeight, color);
    y += kStep;
  };
  const auto line = [&](std::string_view name, const FrameTimes::Summary::Line& one) { add(name, number("%.1f", one.average), number("%.1f", one.slow), kValue); };
  add("ms", "average", "slow", kName);
  for (std::size_t i = 0; i < FrameTimes::kParts; ++i)
    line(FrameTimes::Name(static_cast<FrameTimes::Part>(i)), summary.parts[i]);
  line("All work", summary.work);
  line("Frame", summary.whole);
  add("Drawing calls", "", std::to_string(aurora_get_stats()->drawCallCount), kValue);
  return true;
}

void DrawRate(const FrameTimes& times) {
  if (!ImGui::GetCurrentContext()) // none without a window
    return;
  const auto summary = times.Summarize(60);
  ImGui::SetNextWindowPos({10, 10});
  ImGui::SetNextWindowBgAlpha(0.6f);
  if (ImGui::Begin("Frame rate", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing)) {
    ImGui::Text("%.0f FPS", summary.whole.average > 0 ? 1000 / summary.whole.average : 0);
  }
  ImGui::End();
}

void DrawTimes(const FrameTimes& times) {
  if (!ImGui::GetCurrentContext()) // none without a window
    return;
  const auto summary = times.Summarize(60);
  const AuroraStats& stats = *aurora_get_stats();
  ImGui::SetNextWindowPos({10, 10});
  ImGui::SetNextWindowBgAlpha(0.7f);
  if (ImGui::Begin("Frame times", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing)) {
    ImGui::TextUnformatted(FrameTimes::Table(summary).c_str());
    ImGui::Text("%.0f frames a second, %u drawing calls", summary.whole.average > 0 ? 1000 / summary.whole.average : 0,
                stats.drawCallCount);
  }
  ImGui::End();
}

void DrawPosition(const Vexx& vexx, const std::string& level) {
  if (!ImGui::GetCurrentContext()) // none without a window
    return;
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos({size.x - 10, 10}, ImGuiCond_Always, {1, 0});
  ImGui::SetNextWindowBgAlpha(0.7f);
  if (ImGui::Begin("Position", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                                            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing)) {
    constexpr float kDegrees = 57.29578f;
    ImGui::TextUnformatted(level.c_str());
    ImGui::Text("X %.2f  Y %.2f  Z %.2f  facing %.0f", static_cast<double>(vexx.position[0]), static_cast<double>(vexx.position[1] - Vexx::kSole),
                static_cast<double>(vexx.position[2]), static_cast<double>(vexx.yaw * kDegrees)); // of his feet, as --from takes them
  }
  ImGui::End();
}

void DrawControllerUnplugged(bool& visible, bool unplugged, bool hasController, bool anyInput, int language) {
  if (unplugged)
    visible = true;
  else if (visible && (hasController || anyInput))
    visible = false;
  if (!visible || !ImGui::GetCurrentContext())
    return;
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos({size.x * 0.5f, 24.0f}, ImGuiCond_Always, {0.5f, 0.0f});
  ImGui::SetNextWindowBgAlpha(0.85f);
  if (ImGui::Begin("Controller disconnected", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing))
  {
    // The numbers of vexxed::Language. The game's texts have no such message.
    const char* const text = language == 3   ? "Manette déconnectée : rebranchez-la ou appuyez sur une touche"
                             : language == 4 ? "Controller getrennt: neu verbinden oder eine Taste drücken"
                             : language == 6 ? "Mando desconectado: vuelve a conectarlo o pulsa una tecla"
                             : language == 7 ? "Controller scollegato: ricollegalo o premi un tasto"
                                             : "Controller disconnected: reconnect it or press any key";
    ImGui::TextUnformatted(text);
  }
  ImGui::End();
}

CameraControls BenchmarkControls(long frame) {
  CameraControls controls;
  controls.forward = 1;
  controls.turnRight = frame / 150 % 2 == 0 ? 0.4f : -0.4f;
  controls.jump = frame % 90 == 45;
  controls.jumpHeld = frame % 90 >= 45 && frame % 90 < 60;
  return controls;
}

} // namespace vexxed
