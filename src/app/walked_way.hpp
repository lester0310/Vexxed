// Writes down where Vexx goes, for the level editor: it shows the way of the last test in its picture.
//
// A text file with a line for each fifth of a second: "g X Y Z" on the ground, "a X Y Z" in the air, both of his feet, "d X Y Z" where he
// begins to die, and "l NAME" for each level that begins.
#pragma once

#include <cstdio>
#include <memory>
#include <string>

namespace vexxed {

struct Scene;

class WalkedWay {
public:
  // An empty path: it does nothing
  explicit WalkedWay(const std::string& path);
  void Follow(const Scene& scene, float passed); // once a frame

private:
  struct Close {
    void operator()(std::FILE* file) const { std::fclose(file); }
  };
  std::unique_ptr<std::FILE, Close> m_file;
  const Scene* m_scene = nullptr;
  float m_wait = 0;
  bool m_wasDying = false;
};

} // namespace vexxed
