#include "app/frame_overlay.hpp"

#include <aurora/aurora.h>
#include <aurora/gfx.h>
#include <aurora/imgui.h>

namespace vexxed {

void DrawRate(const FrameTimes& times) {
  if (!ImGui::GetCurrentContext()) // none without a window
    return;
  const auto summary = times.Summarize(60);
  ImGui::SetNextWindowPos({10, 10});
  ImGui::SetNextWindowBgAlpha(0.6f);
  if (ImGui::Begin("Frame rate", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing))
    ImGui::Text("%.0f FPS", summary.whole.average > 0 ? 1000 / summary.whole.average : 0);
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
