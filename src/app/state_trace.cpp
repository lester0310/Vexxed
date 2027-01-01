#include "app/state_trace.hpp"

#include "player/vexx_modes.hpp"
#include "scene/scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>

namespace vexxed {

StateTrace::StateTrace(const std::string& path, const std::string& steer, const std::string& objects, const std::string& names) {
  for (std::size_t from = 0; from < names.size();) {
    const std::size_t to = std::min(names.find(',', from), names.size());
    if (to > from)
      m_names.push_back(names.substr(from, to - from));
    from = to + 1;
  }
  if (!objects.empty() && !m_names.empty()) {
    m_objects.reset(std::fopen(objects.c_str(), "wb"));
    if (!m_objects)
      std::fprintf(stderr, "WARNING: The places of the objects cannot be written to %s\n", objects.c_str());
  }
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
    m_watched.clear();
    if (m_objects && scene.links) {
      std::fputs("time", m_objects.get());
      for (const std::string& name : m_names) {
        std::size_t found = 0; // the level itself, if there is none
        for (std::size_t i = 1; i < scene.links->objects.size() && found == 0; ++i)
          if (scene.links->objects[i].name == name)
            found = i;
        if (found == 0)
          std::fprintf(stderr, "WARNING: The level has no object with the name %s\n", name.c_str());
        m_watched.push_back(found);
        std::fprintf(m_objects.get(), "\t%s.x\t%s.y\t%s.z", name.c_str(), name.c_str(), name.c_str());
      }
      std::fputc('\n', m_objects.get());
    }
  }
  if (!m_watched.empty() && scene.reactions) {
    std::fprintf(m_objects.get(), "%.4f", m_time);
    for (const std::size_t object : m_watched) {
      const auto& state = scene.reactions->Links().Get(object);
      if (state.IsActive())
        std::fprintf(m_objects.get(), "\t%.4f\t%.4f\t%.4f", static_cast<double>(state.position[0]), static_cast<double>(state.position[1]), static_cast<double>(state.position[2]));
      else // taken, destroyed or hidden
        std::fputs("\t-\t-\t-", m_objects.get());
    }
    std::fputc('\n', m_objects.get());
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
