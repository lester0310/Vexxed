// vexxed-compare: runs parts of the original game's code and the port's version of them with the same input, and compares
// their results and their speed. Only in builds with VEXXED_GAME_CODE.
//
// Both are compiled for this computer with the same optimization, so this says nothing about the speed on a GameCube.
#include "collision/solid_world.hpp"
#include "files/collision.hpp"
#include "files/game_disc.hpp"
#include "files/game_files.hpp"
#include "files/model.hpp"
#include "files/vector.hpp"
#include "game_code/hit_test.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace vexxed::vector_math;
using vexxed::CollisionMesh;
using vexxed::Hit;
using vexxed::Vector;

struct Result {
  std::string name;
  std::size_t runs = 0, different = 0;
  double original = 0, port = 0; // nanoseconds for one run
  bool isReliable = true;        // false if the times changed a lot between the rounds
};

// Nanoseconds that `work` takes.
template <typename Work>
double Measure(Work&& work) {
  const auto start = std::chrono::steady_clock::now();
  work();
  return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
}

// Measures both several times, and changes which one is first, so that neither profits from the other.
template <typename Original, typename Port>
void MeasureBoth(Result& result, Original&& original, Port&& port) {
  constexpr int kRounds = 15;
  original(), port(); // once before, so that everything is in the caches
  std::vector<double> times[2];
  for (int i = 0; i < kRounds; ++i) {
    if (i % 2 == 0)
      times[0].push_back(Measure(original));
    times[1].push_back(Measure(port));
    if (i % 2 != 0)
      times[0].push_back(Measure(original));
  }
  // The fastest round is the one that other programs disturbed the least.
  double fastest[2];
  for (int i = 0; i < 2; ++i) {
    std::sort(times[i].begin(), times[i].end());
    fastest[i] = times[i][0];
    result.isReliable = result.isReliable && times[i][kRounds / 3] < fastest[i] * 1.1;
  }
  result.original = fastest[0] / static_cast<double>(result.runs);
  result.port = fastest[1] / static_cast<double>(result.runs);
}

std::vector<CollisionMesh> LoadMeshes(vexxed::GameFiles& files) {
  std::vector<CollisionMesh> meshes;
  std::set<std::uint32_t> seen;
  std::string error;
  for (const auto& archive : files.Inner()) {
    for (const auto& entry : archive.Entries()) {
      if (!seen.insert(entry.dataCrc).second)
        continue;
      const auto data = files.ReadUnnamed(archive, entry, error);
      if (!data || vexxed::Model::HasSkeleton(*data) || !vexxed::Model::IsModel(*data) || !CollisionMesh::HasCollision(*data))
        continue;
      auto mesh = CollisionMesh::Parse(*data, error);
      if (mesh && !mesh->nodes.empty() && !mesh->faces.empty())
        meshes.push_back(std::move(*mesh));
    }
  }
  return meshes;
}

struct Movement {
  std::size_t mesh;
  Vector start, way;
  float radius;
};

// Balls that move near the surfaces of all meshes: some short, some long. The numbers are the same each time.
std::vector<Movement> MakeMovements(const std::vector<CollisionMesh>& meshes) {
  constexpr int kForEachMesh = 200;
  std::mt19937 random(11);
  const auto number = [&] { return static_cast<float>(random()) / 2147483648.0f - 1; };
  const auto vector = [&](float most) {
    const float x = number(), y = number(), z = number();
    return Vector{x * most, y * most, z * most};
  };
  std::vector<Movement> movements;
  for (std::size_t m = 0; m < meshes.size(); ++m) {
    for (int i = 0; i < kForEachMesh; ++i) {
      const auto& face = meshes[m].faces[random() % meshes[m].faces.size()];
      const float size = i % 3 == 0 ? 20 : 1.5f;
      const Vector start = meshes[m].corners[face.corners[random() % 3]] + vector(size);
      const Vector way = vector(i % 5 == 0 ? 0.1f : size);
      movements.push_back({m, start, way, 0.05f + 0.5f * (number() + 1)});
    }
  }
  return movements;
}

bool IsSame(const std::optional<Hit>& a, const std::optional<Hit>& b) {
  if (a.has_value() != b.has_value())
    return false;
  return !a || (std::fabs(a->fraction - b->fraction) < 0.0001f && Dot(a->normal, b->normal) > 0.9999f &&
                Length(a->point - b->point) < 0.001f);
}

Result CompareHitTest(const std::vector<CollisionMesh>& meshes) {
  std::vector<vexxed::GameHitTest> originals;
  originals.reserve(meshes.size());
  for (const CollisionMesh& mesh : meshes)
    originals.emplace_back(mesh);
  const auto movements = MakeMovements(meshes);
  const auto original = [&](const Movement& m) { return originals[m.mesh].FindHit(meshes[m.mesh], m.start, m.way, m.radius); };
  const auto port = [&](const Movement& m) { return vexxed::FindHit(meshes[m.mesh], m.start, m.way, m.radius); };

  Result result{"Hit test", movements.size()};
  for (const Movement& m : movements)
    result.different += IsSame(original(m), port(m)) ? 0 : 1;
  // The sum is used, so that the compiler cannot leave the work out.
  volatile float sum = 0;
  const auto all = [&](const auto& test) {
    return [&] {
      float fractions = 0;
      for (const Movement& m : movements)
        if (const auto hit = test(m))
          fractions += hit->fraction;
      sum = sum + fractions;
    };
  };
  MeasureBoth(result, all(original), all(port));
  return result;
}

} // namespace

int main(int argc, char* argv[]) {
  const bool json = argc == 3 && std::strcmp(argv[2], "--json") == 0;
  if (argc != 2 && !json) {
    std::fprintf(stderr, "Usage: vexxed-compare <disc image> [--json]\n");
    return 2;
  }
  std::string error;
  const auto disc = vexxed::GameDisc::Open(argv[1], error);
  auto archive = disc ? disc->OpenArchive(error) : std::nullopt;
  if (!archive) {
    std::fprintf(stderr, "ERROR: %s\n", error.c_str());
    return 1;
  }
  vexxed::GameFiles files(std::move(*archive));
  const auto meshes = LoadMeshes(files);
  if (meshes.empty()) {
    std::fprintf(stderr, "ERROR: no models with collision\n");
    return 1;
  }

  const Result results[] = {CompareHitTest(meshes)};
  std::size_t different = 0;
  if (!json)
    std::printf("%-16s %12s %12s %12s   %s\n", "Part", "Original", "Port", "Speed", "Results");
  for (const Result& r : results) {
    different += r.different;
    if (json)
      std::printf("{\"name\": \"%s\", \"original_ns\": %.1f, \"port_ns\": %.1f, \"runs\": %zu, \"different\": %zu, \"reliable\": %s}\n", r.name.c_str(),
                  r.original, r.port, r.runs, r.different, r.isReliable ? "true" : "false");
    else
      std::printf("%-16s %9.0f ns %9.0f ns %11.2fx   %zu of %zu different\n", r.name.c_str(), r.original, r.port,
                  r.original / r.port, r.different, r.runs);
    if (!r.isReliable)
      std::fprintf(stderr, "The computer was busy, so the times are not reliable. Close other programs and try again.\n");
  }
  return different == 0 ? 0 : 1;
}
