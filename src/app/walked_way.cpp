#include "app/walked_way.hpp"

#include "scene/scene.hpp"

namespace vexxed {

WalkedWay::WalkedWay(const std::string& path) {
  if (path.empty())
    return;
  m_file.reset(std::fopen(path.c_str(), "wb"));
  if (!m_file)
    std::fprintf(stderr, "WARNING: The way of Vexx cannot be written to %s\n", path.c_str());
}

void WalkedWay::Follow(const Scene& scene, float passed) {
  if (!m_file || !scene.vexx)
    return;
  constexpr float kEach = 0.2f; // seconds
  const Vexx& vexx = scene.vexx->play.Get();
  if (m_scene != &scene) {
    m_scene = &scene;
    m_wait = 0;
    m_wasDying = false;
    std::fprintf(m_file.get(), "l %s\n", scene.levelFile.c_str());
  }
  if (m_wasDying) // until the level begins again
    return;
  const bool isNew = vexx.IsDying();
  m_wasDying = isNew;
  if ((m_wait -= passed) > 0 && !isNew)
    return;
  m_wait = kEach;
  std::fprintf(m_file.get(), "%c %.2f %.2f %.2f\n", isNew ? 'd' : vexx.onGround ? 'g' : 'a', static_cast<double>(vexx.position[0]),
               static_cast<double>(vexx.position[1] - Vexx::kSole), static_cast<double>(vexx.position[2]));
  std::fflush(m_file.get()); // the editor reads it while the game runs
}

} // namespace vexxed
