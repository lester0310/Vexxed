#include "particle_library.hpp"

#include "files/tree_archive.hpp"
#include "particles/emitter_shape.hpp"

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

std::optional<Matrix> Used(const ParticleOffset& offset) { return offset.used ? std::optional(ToMatrix(offset)) : std::nullopt; }

// Names in the files have no folder and often no ending, but those in links have both.
std::string ShortName(const std::string& name) {
  constexpr std::string_view kFolder = "data\\particle\\";
  std::string out = CleanFileName(name);
  if (const auto at = out.find(kFolder); at != std::string::npos)
    out.erase(0, at + kFolder.size());
  for (const std::string_view ending : {".eff", ".emi", ".parx", ".par"}) {
    if (out.ends_with(ending)) {
      out.resize(out.size() - ending.size());
      break;
    }
  }
  return out;
}

// The original has a lighter kind of particle, which knows only a part of the settings: simple_particle.cpp.
void Simplify(Particle& p) {
  const Particle old = std::move(p);
  p = {};
  p.simple = true;
  p.priority = old.priority;
  p.colors[0] = old.colors[0];
  p.colorPick = Particle::ColorPick::One;
  p.lifetime = old.lifetime;
  p.endsAfterLifetime = old.endsAfterLifetime;
  p.levelGravity = old.levelGravity;
  p.gravity = old.gravity;
  p.mass = old.mass;
  p.align = Particle::Align::Screen;
  p.texture = old.texture;
  p.play = old.play;
  p.picturesPerSecond = old.picturesPerSecond;
  p.synchronized = old.synchronized;
  p.scale = {1, 1, old.scale[2]};
  p.randomScale = {0, 0, old.randomScale[2]};
  p.endScale = {-1, -1, old.endScale[2] >= 0 ? old.endScale[2] : -1};
  p.anchor = old.anchor;
  p.blend = old.blend;
  p.physics = true;
  p.velocity = old.velocity;
  p.randomVelocity = old.randomVelocity;
  p.turn[2] = old.turn[2];
  p.randomTurn[2] = old.randomTurn[2];
  p.turnSpeed[2] = old.turnSpeed[2];
  p.randomTurnSpeed[2] = old.randomTurnSpeed[2];
  p.alphaFormula = old.alphaFormula;
  p.fadeIn = old.fadeIn;
  p.fadeOut = old.fadeOut;
  p.fadesWithParent = old.fadesWithParent;
  p.drawOrder = old.drawOrder;
  p.nearScale = old.nearScale;
  p.farScale = old.farScale;
  p.nearDistance = old.nearDistance;
  p.farDistance = old.farDistance;
  p.visibleNearSquared = old.visibleNearSquared;
  p.visibleFarSquared = old.visibleFarSquared;
  p.frames = old.frames;
  p.firstFrame = old.firstFrame;
  p.sheetSide = old.sheetSide;
}

// An unreadable formula counts as none.
std::optional<Formula> Translate(const std::string& text) { return text.empty() ? std::nullopt : Formula::Parse(text); }

} // namespace

Matrix ToMatrix(const ParticleOffset& offset) {
  Matrix out = Turned(offset.turn);
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 3; ++column)
      out[row][column] *= offset.scale[column];
    out[row][3] = offset.move[row];
  }
  return out;
}

std::size_t ParticleLibrary::Load(const std::string& name, const ReadFile& read, std::string& error) {
  const bool isEffect = CleanFileName(name).ends_with(".eff");
  const std::string file = isEffect ? EffectFile(ShortName(name)) : ParticleFile(ShortName(name));
  if (const auto found = m_effectNames.find(file); found != m_effectNames.end()) {
    if (found->second == kNone)
      error = file + " could not be read before";
    return found->second;
  }
  m_effectNames[file] = kNone;
  Effect effect;
  effect.file = file;
  if (!isEffect) {
    const std::size_t kind = LoadKind(name, read, error);
    if (kind == kNone)
      return kNone;
    effect.items.push_back({kind, kNone, std::nullopt});
  } else {
    const auto data = read(file, error);
    const auto parsed = data ? ParticleEffect::Parse(*data, error) : std::nullopt;
    if (!parsed)
      return kNone;
    effect.radius = parsed->radius;
    // An emitter can emit the effect that it belongs to. So this one must be known before its emitters are read.
    const std::size_t number = m_effects.size();
    m_effectNames[file] = number;
    m_effects.push_back({});
    for (const auto& item : parsed->items) {
      const std::size_t kind = LoadKind(item.particle, read, error);
      const std::size_t emitter = item.emitter.empty() ? kNone : LoadEmitter(item.emitter, read, error);
      if (kind == kNone || (emitter == kNone && !item.emitter.empty())) {
        m_effectNames[file] = kNone; // the empty effect stays, because somebody may have its number already
        return kNone;
      }
      effect.items.push_back({kind, emitter, Used(item.offset)});
    }
    m_effects[number] = std::move(effect);
    return number;
  }
  m_effects.push_back(std::move(effect));
  return m_effectNames[file] = m_effects.size() - 1;
}

std::size_t ParticleLibrary::LoadKind(const std::string& name, const ReadFile& read, std::string& error) {
  const std::string file = ParticleFile(ShortName(name));
  if (const auto found = m_kindNames.find(file); found != m_kindNames.end())
    return found->second;
  m_kindNames[file] = kNone;
  const auto data = read(file, error);
  auto parsed = data ? Particle::Parse(*data, error) : std::nullopt;
  if (!parsed)
    return kNone;
  if (parsed->simple && !parsed->isModel && !parsed->invisible)
    Simplify(*parsed);
  Kind kind;
  kind.time = Translate(parsed->timeFormula);
  kind.alpha = Translate(parsed->alphaFormula);
  for (std::size_t i = 0; i < 3; ++i) {
    kind.position[i] = Translate(parsed->positionFormula[i]);
    kind.turn[i] = Translate(parsed->turnFormula[i]);
    kind.scale[i] = Translate(parsed->scaleFormula[i]);
  }
  kind.first = Used(parsed->first);
  if (parsed->isModel) {
    const std::string model = ParticleModelFile(parsed->texture);
    const auto [found, isNew] = m_modelNames.try_emplace(model, m_models.size());
    if (isNew)
      m_models.push_back(model);
    kind.model = found->second;
  } else if (!parsed->invisible) {
    // One texture can hold several pictures.
    const int inTexture = std::max(parsed->sheetSide * parsed->sheetSide, 1);
    const int last = std::max(parsed->firstFrame + parsed->frames - 1, 0);
    const int count = std::min(last / inTexture + 1, 1000);
    kind.firstPicture = AddPictures(parsed->texture, count);
    kind.pictures = static_cast<std::size_t>(count);
  }
  if (!parsed->swoosh.empty())
    kind.trail = LoadTrail(parsed->swoosh, read);
  if (!parsed->links.empty()) {
    TextPart links;
    links.parts = std::move(parsed->links);
    kind.links = ReadLinks(links);
  }
  kind.settings = std::move(*parsed);
  const std::size_t number = m_kinds.size();
  m_kinds.push_back(std::move(kind));
  m_kindNames[file] = number;
  // Their effects can lead back to this particle, so it must be known before.
  std::map<std::string, std::size_t> starts;
  for (const Link& link : m_kinds[number].links.All()) {
    for (const LinkEvent& event : link.events)
      if (event.kind == EventKind::SpawnParticle)
        starts.emplace(event.parameters.Text("name"), kNone);
  }
  for (auto& [effect, place] : starts) {
    std::string problem;
    place = Load(effect, read, problem);
    if (place == kNone)
      std::fprintf(stderr, "WARNING: The effect %s of the particle %s is missing: %s\n", effect.c_str(), file.c_str(), problem.c_str());
  }
  m_kinds[number].starts = std::move(starts);
  return number;
}

std::size_t ParticleLibrary::AddPictures(const std::string& name, int count) {
  const auto [found, isNew] = m_pictureNames.try_emplace(ParticleTextureFile(name, 1) + '*' + std::to_string(count), m_pictures.size());
  if (isNew) {
    for (int i = 1; i <= count; ++i)
      m_pictures.push_back(ParticleTextureFile(name, i));
  }
  return found->second;
}

// Without its trail, a particle can still be shown. The original does the same.
std::size_t ParticleLibrary::LoadTrail(const std::string& name, const ReadFile& read) {
  const auto [found, isNew] = m_trailNames.try_emplace(name, kNone);
  if (!isNew)
    return found->second;
  if (!m_allTrails) {
    std::string error;
    const auto data = read(kTrailFile, error);
    m_allTrails = data ? TrailSettings::Parse(*data, error) : std::nullopt;
    if (!m_allTrails) {
      std::fprintf(stderr, "WARNING: There are no trails: %s\n", error.c_str());
      m_allTrails.emplace();
    }
  }
  for (const TrailSettings& settings : *m_allTrails) {
    if (settings.name == name) {
      found->second = m_trails.size();
      m_trails.push_back({settings, settings.hasTexture ? AddPictures(settings.texture, settings.pictures) : kNone});
      break;
    }
  }
  return found->second;
}

std::size_t ParticleLibrary::LoadEmitter(const std::string& name, const ReadFile& read, std::string& error) {
  const std::string file = EmitterFile(ShortName(name));
  if (const auto found = m_emitterNames.find(file); found != m_emitterNames.end())
    return found->second;
  m_emitterNames[file] = kNone;
  const auto data = read(file, error);
  auto parsed = data ? ParticleEmitter::Parse(*data, error) : std::nullopt;
  if (!parsed)
    return kNone;
  const std::size_t number = m_emitters.size();
  m_emitterNames[file] = number;
  m_emitters.push_back({std::move(*parsed), std::nullopt, kNone});
  m_emitters[number].offset = Used(m_emitters[number].settings.offset);
  const bool emitsParticle = m_emitters[number].settings.emitsParticle;
  const std::string emits = ShortName(m_emitters[number].settings.emits) + (emitsParticle ? ".par" : ".eff");
  const std::size_t effect = Load(emits, read, error);
  m_emitters[number].effect = effect;
  return number;
}

} // namespace vexxed
