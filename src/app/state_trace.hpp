// Writes down the state of Vexx in each frame, to compare the port with the original game: tools/record_original.py writes the
// same file from the game that runs in Dolphin, and tools/compare_traces.py finds where the two part. See docs/notes/compare.md.
//
// A text file. "l NAME" for each level that begins, then a line for each frame with these values, with tabs between them:
//   time  x y z  vx vy vz  yaw lean  view  health  ground  mode
// `time` is in seconds since the level began. The place is that of his feet. Angles are radians. `view` is
// where the camera looks, which is where he goes when the stick is pushed forward. `ground` is 1 or 0. `mode` is the name of the game for what he does.
#pragma once

#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct Scene;

class StateTrace {
public:
  // An empty path: it does nothing. `steer` is a text file with a line for each frame since the level began: the angle to take for
  // "forward" instead of that of the camera, or "-". With the camera of the original game, only what Vexx does is compared.
  // `objects`, `names`: a second file with the places of the objects that have these names in the level, in each frame:
  //   time  x y z  x y z ...     ("-" three times for one that is gone: taken, destroyed or hidden)
  // after a line with the names. tools/record_original.py writes the same from the original (watch.txt of a scene).
  StateTrace(const std::string& path, const std::string& steer, const std::string& objects = {}, const std::string& names = {});
  void Follow(Scene& scene, float passed); // once a frame

private:
  struct Close {
    void operator()(std::FILE* file) const { std::fclose(file); }
  };
  std::unique_ptr<std::FILE, Close> m_file, m_objects;
  std::vector<std::string> m_names;
  std::vector<std::size_t> m_watched; // in the level; one for each name
  const Scene* m_scene = nullptr;
  double m_time = 0;
  std::vector<std::optional<float>> m_steer;
  std::size_t m_frame = 0;
};

} // namespace vexxed
