#include "app/state_trace.hpp"

#include "player/vexx_modes.hpp"
#include "scene/scene.hpp"

#include <cmath>
#include <cstdlib>
#include <fstream>

namespace vexxed {

StateTrace::StateTrace(const std::string& path, const std::string& steer) {
  std::ifstream angles(steer);
  for (std::string line; std::getline(angles, line);)
    m_steer.push_back(line == "-" ? std::nullopt : std::optional(std::strtof(line.c_str(), nullptr)));
  if (path.empty())
    return;
  m_file.reset(std::fopen(path.c_str(), "wb"));
  if (!m_file)
    std::fprintf(stderr, "WARNING: The state of Vexx cannot be written to %s\n", path.c_str());
}

void StateTrace::Follow(Scene& scene, float passed) {
  if (!m_file || !scene.vexx)
    return;
  const Vexx& vexx = scene.vexx->play.Get();
  if (m_scene != &scene) {
    m_scene = &scene;
    m_time = 0;
    m_frame = 0;
    std::fprintf(m_file.get(), "l %s\n", scene.levelFile.c_str());
  }
  const auto d = [](float value) { return static_cast<double>(value); };
  const std::string_view mode = ModeName(vexx.action);
  std::fprintf(m_file.get(), "%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.2f\t%d\t%.*s\n", m_time, d(vexx.position[0]),
               d(vexx.position[1] - Vexx::kSole), d(vexx.position[2]), d(vexx.velocity[0]), d(vexx.velocity[1]), d(vexx.velocity[2]), d(vexx.yaw),
               d(vexx.lean), d(std::remainder(scene.vexx->play.SteeringYaw(), 6.2831853f)), d(vexx.health), vexx.onGround ? 1 : 0, static_cast<int>(mode.size()), mode.data());
  m_time += static_cast<double>(passed);
  ++m_frame;
  scene.vexx->play.SteerBy(m_frame < m_steer.size() ? m_steer[m_frame] : std::nullopt);
}

} // namespace vexxed
