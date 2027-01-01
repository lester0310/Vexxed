#include "generators.hpp"

#include "files/tree_archive.hpp"
#include "game/level_effects.hpp"
#include "game/level_links.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

using namespace vector_math;

namespace {

constexpr float kPause = 0.2f, kShortest = 0.01f, kUsualTime = 10; // seconds

} // namespace

void GeneratorSettings::Apply(const TextPart& settings) {
  const auto read = [&](const char* name, float& value) {
    if (const TextPart* part = settings.Find(name))
      if (const double number = part->Number(value); std::isfinite(number) && std::fabs(number) < 1e9)
        value = static_cast<float>(number);
  };
  const auto count = [&](const char* name, int& value) {
    float number = static_cast<float>(value);
    read(name, number);
    value = static_cast<int>(std::clamp(number, 0.0f, 1000.0f));
  };
  if (const TextPart* part = settings.Find("g_a1")) {
    const std::string clean = CleanFileName(part->text);
    const std::size_t root = clean.find("data\\");
    file = root == std::string::npos ? clean : clean.substr(root);
  }
  read("g_p1", chance);
  count("g_n1", mostAlive);
  count("g_m1", mostMade);
  read("g_t", every);
  read("g_tv", varies);
  read("g_x", range[0]);
  read("g_y", range[1]);
  read("g_z", range[2]);
  read("g_d", cameraDistance);
  int flags = static_cast<int>(looks);
  count("g_f", flags);
  looks = static_cast<std::uint32_t>(flags);
  read("au_d", reach);
}

int GeneratorSettings::CountSpares() const {
  constexpr int kWithoutLimit = 8, kMost = 64; // no level has one without a limit
  // With a limit only for all that it ever makes, all of them can live at once (CGenerator::Generate asks each limit by itself).
  const int alive = mostAlive > 0 ? mostAlive : mostMade > 0 ? mostMade : kWithoutLimit;
  return file.empty() ? 0 : std::min({alive, mostMade > 0 ? mostMade : alive, kMost});
}

Generators::Generators(const LinkedLevel& level, std::uint32_t seed) : m_random(seed) {
  for (std::size_t i = 0; i < level.objects.size(); ++i) {
    const auto& settings = level.objects[i].generator;
    if (!settings || settings->file.empty())
      continue;
    Generator& one = m_generators.emplace_back(Generator{i, &*settings, {}, kPause, 0, {}});
    for (std::size_t spare = 0; spare < level.objects.size(); ++spare)
      if (level.objects[spare].isSpare && level.objects[spare].type->file == settings->file)
        one.spares.push_back(spare);
  }
}

float Generators::Random(float least, float most) {
  const float part = static_cast<float>(m_random() - std::minstd_rand::min()) / static_cast<float>(std::minstd_rand::max() - std::minstd_rand::min());
  return least + (most - least) * part;
}

// The first half of CGenerator::Generate
bool Generators::CanMake(Generator& generator, const LevelLinks& links, const Camera& camera) {
  const GeneratorSettings& settings = *generator.settings;
  std::erase_if(generator.alive, [&](std::size_t object) { return links.Get(object).isRemoved; });
  if (settings.chance != 0 && Random(0, 100) > settings.chance)
    return false;
  if ((settings.mostMade > 0 && generator.made >= settings.mostMade) ||
      (settings.mostAlive > 0 && generator.alive.size() >= static_cast<std::size_t>(settings.mostAlive)))
    return false;
  // The port makes only as many as it has kept: no other may disappear for a new one.
  if (std::none_of(generator.spares.begin(), generator.spares.end(), [&](std::size_t spare) { return links.Get(spare).isRemoved; }))
    return false;
  const LevelLinks::State& state = links.Get(generator.object);
  if (settings.cameraDistance > 0 && Length(state.position - camera.position) <= settings.cameraDistance)
    return false;
  if (settings.looks == 0 || !camera.sees)
    return true;
  const bool isSeen = camera.sees(state.position, Length(state.scale) / 2);
  return ((settings.looks & GeneratorSettings::kUnseen) == 0 || !isSeen) && ((settings.looks & GeneratorSettings::kSeen) == 0 || isSeen);
}

// RelativeSpawnPoint
Vector Generators::FindPlace(const Generator& generator, const LevelLinks& links) {
  const LevelLinks::State& state = links.Get(generator.object);
  Vector offset{};
  for (std::size_t i = 0; i < 3; ++i) {
    const float range = generator.settings->range[i], half = (range == 0 ? state.scale[i] : std::max(range, 0.0f)) / 2;
    offset[i] = Random(-half, half);
  }
  return state.position + Rotate(PlaceObject({}, state.degrees, {1, 1, 1}), offset);
}

void Generators::Update(float seconds, const LevelLinks& links, const Vector& vexx, const Camera& camera, const Make& make) {
  for (Generator& one : m_generators) {
    const LevelLinks::State& state = links.Get(one.object);
    const GeneratorSettings& settings = *one.settings;
    if (!state.isOn || !state.IsActive() || !state.isUpdated || (settings.reach >= 0 && Length(state.position - vexx) > settings.reach))
      continue;
    if ((one.left -= seconds) > 0)
      continue;
    one.left = kPause;
    if (!CanMake(one, links, camera))
      continue;
    const std::size_t made = make(one.object, settings.file, FindPlace(one, links));
    if (made == LinkedLevel::kNone)
      continue;
    one.alive.push_back(made);
    ++one.made;
    const float time = settings.every == 0 ? kUsualTime : settings.every;
    one.left = std::max(time + Random(-settings.varies, settings.varies), kShortest);
  }
}

void Generators::ReplaceRecord(std::size_t oldObject, std::size_t newObject) {
  for (Generator& one : m_generators)
    for (std::size_t& alive : one.alive)
      if (alive == oldObject)
        alive = newObject;
}

} // namespace vexxed
