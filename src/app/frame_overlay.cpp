#include "app/frame_overlay.hpp"

#include <aurora/aurora.h>
#include <aurora/gfx.h>
#include <aurora/imgui.h>

namespace vexxed {

void DrawRate(const FrameTimes& times) {
  const auto summary = times.Summarize(60);
  ImGui::SetNextWindowPos({10, 10});
  ImGui::SetNextWindowBgAlpha(0.6f);
  if (ImGui::Begin("Frame rate", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing))
    ImGui::Text("%.0f FPS", summary.whole.average > 0 ? 1000 / summary.whole.average : 0);
  ImGui::End();
}

void DrawTimes(const FrameTimes& times) {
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

CameraControls BenchmarkControls(long frame) {
  CameraControls controls;
  controls.forward = 1;
  controls.turnRight = frame / 150 % 2 == 0 ? 0.4f : -0.4f;
  controls.jump = frame % 90 == 45;
  controls.jumpHeld = frame % 90 >= 45 && frame % 90 < 60;
  return controls;
}

} // namespace vexxed
