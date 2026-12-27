// vexxed-files: list, check and extract the files of the player's own disc image.
#include "animation/face.hpp"
#include "animation/pose.hpp"
#include "files/animation.hpp"
#include "files/character.hpp"
#include "files/collision.hpp"
#include "files/compiled_text.hpp"
#include "files/expression.hpp"
#include "files/expression_names.hpp"
#include "files/film.hpp"
#include "files/font.hpp"
#include "files/game_disc.hpp"
#include "files/game_files.hpp"
#include "files/game_text.hpp"
#include "files/level.hpp"
#include "files/links.hpp"
#include "files/model.hpp"
#include "files/particles.hpp"
#include "files/sound.hpp"
#include "files/texture.hpp"
#include "game/level_effects.hpp"
#include "gltf.hpp"
#include "movies/movie_picture.hpp"
#include "movies/movies.hpp"
#include "particles/particle_library.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

int Fail(const std::string& message) {
  std::fprintf(stderr, "ERROR: %s\n", message.c_str());
  return 1;
}

// Where to write a file. Refuses names that would leave the folder.
bool OutputPath(const std::filesystem::path& folder, const std::string& name, std::filesystem::path& out) {
  out = folder;
  std::size_t start = 0;
  while (start <= name.size()) {
    const std::size_t end = std::min(name.find('\\', start), name.size());
    const std::string part = name.substr(start, end - start);
    if (part.empty() || part == "." || part == ".." || part.find_first_of("/:") != std::string::npos)
      return false;
    out /= part;
    start = end + 1;
  }
  return true;
}

using Bytes = std::vector<std::uint8_t>;

// Calls `visit` once for each different file inside the inner archives. Returns how many are damaged.
template <typename Visit>
std::size_t VisitInnerFiles(vexxed::GameFiles& files, Visit&& visit) {
  std::size_t damaged = 0;
  std::set<std::pair<std::uint32_t, std::uint32_t>> seen;
  for (const auto& archive : files.Inner()) {
    for (const auto& entry : archive.Entries()) {
      if (!seen.emplace(entry.nameCrc, entry.dataCrc).second)
        continue;
      std::string error;
      if (const auto data = files.ReadUnnamed(archive, entry, error)) {
        visit(*data);
      } else {
        ++damaged;
        std::fprintf(stderr, "a file of an inner archive: %s\n", error.empty() ? "damaged on the disc" : error.c_str());
      }
    }
  }
  return damaged;
}

// Tries to read a file that describes particles, and looks for the files that it names.
bool ReadableParticle(vexxed::GameFiles& files, const std::string& type, const Bytes& data, std::string& error) {
  std::vector<std::string> needed;
  if (type == ".eff") {
    const auto effect = vexxed::ParticleEffect::Parse(data, error);
    if (!effect)
      return false;
    for (const auto& item : effect->items) {
      needed.push_back(vexxed::ParticleFile(item.particle));
      if (!item.emitter.empty())
        needed.push_back(vexxed::EmitterFile(item.emitter));
    }
  } else if (type == ".emi") {
    const auto emitter = vexxed::ParticleEmitter::Parse(data, error);
    if (!emitter)
      return false;
    needed.push_back(emitter->emitsParticle ? vexxed::ParticleFile(emitter->emits) : vexxed::EffectFile(emitter->emits));
  } else {
    const auto particle = vexxed::Particle::Parse(data, error);
    if (!particle)
      return false;
    if (!particle->invisible) // only these have a picture or a model
      needed.push_back(particle->isModel ? vexxed::ParticleModelFile(particle->texture) : vexxed::ParticleTextureFile(particle->texture, 1));
  }
  for (const std::string& name : needed) {
    if (!files.Has(name)) {
      error = "it needs a file that is missing: " + name;
      return false;
    }
  }
  return true;
}

// Tries to read a file of a type that Vexxed knows. Leaves a message in `error` if that fails.
bool Readable(vexxed::GameFiles& files, const std::string& type, const Bytes& data, std::string& error) {
  if (type == ".tgax")
    return vexxed::Texture::Parse(data, error).has_value();
  if (type == ".txm")
    return vexxed::ParseTexts(data, error).has_value();
  if (type == ".atr" || type == ".ati")
    return vexxed::ParseCompiledText(data, error).has_value();
  if (type == ".anm")
    return vexxed::Animation::Parse(data, error).has_value();
  if (type == ".msf")
    return vexxed::Expression::Parse(data, error).has_value();
  if (type == ".parx" || type == ".emi" || type == ".eff")
    return ReadableParticle(files, type, data, error);
  std::vector<std::string> textures;
  if (type == ".mtf") {
    const auto model = vexxed::Model::Parse(data, error);
    if (!model)
      return false;
    if (vexxed::CollisionMesh::HasCollision(data) && !vexxed::CollisionMesh::Parse(data, error))
      return false;
    textures = model->textureNames;
  } else if (type == ".atf") {
    const auto character = vexxed::Character::Parse(data, error);
    if (!character)
      return false;
    if (vexxed::ExpressionTargets::HasTargets(data) && !vexxed::ExpressionTargets::Parse(data, error))
      return false;
    textures = character->textureNames;
  } else if (type == ".atlx") {
    const auto list = vexxed::FilmList::Parse(data, error);
    if (!list)
      return false;
    textures = list->names;
  } else {
    const auto font = vexxed::Font::Parse(data, error);
    if (!font)
      return false;
    textures = {font->textureName};
  }
  for (const std::string& texture : textures) {
    if (!files.Has(texture)) {
      error = "its texture is missing: " + texture;
      return false;
    }
  }
  return true;
}

// Plays all animations with facial expressions, of all types of objects, and looks at every vertex in every picture.
struct FaceCheck {
  std::set<std::string> models, animations; // `animations`: with the model and the expressions
  std::size_t pictures = 0, bad = 0;
  float farthest = 0; // a vertex was moved, compared with the size of the model

  void Fail(const std::string& name, const std::string& error) {
    std::fprintf(stderr, "%s: %s\n", name.c_str(), error.c_str());
    ++bad;
  }

  void AddType(vexxed::GameFiles& files, const Bytes& data) {
    std::string error;
    const auto parts = vexxed::ParseCompiledText(data, error);
    if (!parts)
      return; // already counted
    for (const auto& actor : *parts) {
      const auto* const modes = actor.Find("modes");
      const auto* const mesh = actor.Find("actor_mesh");
      if (!modes || !mesh)
        continue;
      for (const auto& mode : modes->parts) {
        for (const auto& animation : mode.parts) {
          const auto* const file = animation.name == "anim" ? animation.Find("anim_file") : nullptr;
          const auto names = file ? vexxed::ExpressionNames::Read(actor, animation) : vexxed::ExpressionNames{};
          if (!names.IsEmpty())
            AddAnimation(files, FileName(mesh->text), FileName(file->text), names);
        }
      }
    }
  }

private:
  static std::string FileName(const std::string& name) {
    const std::string clean = vexxed::CleanFileName(name);
    const std::size_t root = clean.find("data\\");
    return root == std::string::npos ? clean : clean.substr(root);
  }

  void AddAnimation(vexxed::GameFiles& files, const std::string& model, const std::string& name, const vexxed::ExpressionNames& names) {
    std::string key = model + "|" + name + "|" + names.file;
    for (const auto& cue : names.cues)
      key += "|" + cue.file;
    if (!animations.insert(key).second)
      return;
    std::string error;
    const auto read = [&](const std::string& file, std::string& message) { return files.Read(file, message); };
    const auto data = files.Read(model, error);
    const auto character = data ? vexxed::Character::Parse(*data, error) : std::nullopt;
    auto targets = character ? vexxed::ExpressionTargets::Parse(*data, error) : std::nullopt;
    const auto animationData = files.Read(name, error);
    const auto animation = animationData ? vexxed::Animation::Parse(*animationData, error) : std::nullopt;
    if (!targets || !animation || animation->bones != character->bones.size())
      return Fail(model + " with " + name, error.empty() ? "they do not belong together" : error);
    for (const auto& target : targets->targets) {
      for (const auto& move : target) {
        if (move.vertex >= character->vertices.size())
          return Fail(model, "a target has an impossible vertex");
      }
    }
    models.insert(model);
    vexxed::Face face(std::move(*targets));
    const auto clip = vexxed::FaceClip::Load(names, face.Targets(), read, [&](const std::string& message) { Fail(model, message); });
    float size = 0;
    for (std::size_t i = 0; i < 3; ++i)
      size = std::max(size, character->high[i] - character->low[i]);
    std::vector<vexxed::Character::Vertex> rest, moved;
    float before = 0, most = 0;
    const float step = 1 / static_cast<float>(animation->framesPerSecond);
    for (std::size_t frame = 0; frame < animation->frames; ++frame, ++pictures) {
      const float time = vexxed::TimeIn(*animation, static_cast<float>(frame) * step);
      face.Update(clip, before, time, animation->Length(), step);
      before = time;
      const auto bones = vexxed::PoseBones(*character, *animation, time);
      vexxed::MoveVertices(*character, bones, rest);
      vexxed::MoveVertices(*character, bones, moved, &face);
      for (std::size_t i = 0; i < moved.size(); ++i) {
        const auto &a = rest[i].position, &b = moved[i].position;
        const float distance = std::hypot(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
        most = std::isfinite(distance) ? std::max(most, distance / size) : 1e9f;
      }
    }
    farthest = std::max(farthest, most);
    if (most > 0.25f)
      Fail(model + " with " + name, "a vertex of the face is far away");
  }
};

int Check(vexxed::GameFiles& files) {
  std::size_t bad = 0;
  for (const auto& entry : files.Main().Entries())
    bad += files.Main().Read(entry) ? 0 : 1;
  std::printf("%zu files, %zu damaged, %zu with a known name\n", files.Main().Entries().size(), bad, files.Names().size());

  std::map<std::string, std::size_t> read;
  std::size_t unreadable = 0, faces = 0;
  std::string error;
  FaceCheck faceCheck;
  const auto count = [&](const std::string& name, const std::string& type, const Bytes& data) {
    if (Readable(files, type, data, error)) {
      ++read[type];
      if (type == ".atr")
        faceCheck.AddType(files, data);
      faces += type == ".atf" && vexxed::ExpressionTargets::HasTargets(data) ? 1 : 0;
    } else {
      std::fprintf(stderr, "%s: %s\n", name.c_str(), error.c_str());
      ++unreadable;
    }
  };
  for (const auto& [name, entry] : files.Names()) {
    const std::string type = name.substr(std::min(name.rfind('.'), name.size()));
    if (type != ".tgax" && type != ".atlx" && type != ".fnt" && type != ".txm" && type != ".mtf" && type != ".atf" &&
        type != ".anm" && type != ".atr" && type != ".ati" && type != ".parx" && type != ".emi" && type != ".eff" &&
        type != ".msf")
      continue;
    if (const auto data = files.Read(name, error)) {
      count(name, type, *data);
    } else {
      std::fprintf(stderr, "%s: %s\n", name.c_str(), error.c_str());
      ++unreadable;
    }
  }
  std::printf("Readable: %zu textures, %zu moving textures, %zu fonts, %zu text files, %zu fixed models, %zu with a skeleton, "
              "%zu animations, %zu types of objects, %zu lists of objects\n", read[".tgax"], read[".atlx"], read[".fnt"], read[".txm"],
              read[".mtf"], read[".atf"], read[".anm"], read[".atr"], read[".ati"]);
  std::printf("Readable: %zu particles, %zu emitters, %zu particle effects\n", read[".parx"], read[".emi"], read[".eff"]);
  std::printf("Readable: %zu facial expressions, %zu models that can show them\n", read[".msf"], faces);

  // The inner archives do not give names, so only the types that show in the contents can be checked.
  read.clear();
  faces = 0;
  std::size_t total = 0, solid = 0;
  const std::size_t innerBad = VisitInnerFiles(files, [&](const Bytes& data) {
    ++total;
    if (vexxed::Model::HasSkeleton(data))
      count("a model with a skeleton of an inner archive", ".atf", data);
    else if (vexxed::Model::IsModel(data)) {
      count("a model of an inner archive", ".mtf", data);
      solid += vexxed::CollisionMesh::HasCollision(data) ? 1 : 0;
    } else if (vexxed::Animation::IsAnimation(data))
      count("an animation of an inner archive", ".anm", data);
    else if (vexxed::Expression::IsExpression(data))
      count("a facial expression of an inner archive", ".msf", data);
    else if (vexxed::Particle::IsParticle(data))
      count("a particle of an inner archive", ".parx", data);
    else if (vexxed::ParticleEmitter::IsEmitter(data))
      count("an emitter of an inner archive", ".emi", data);
    else if (vexxed::ParticleEffect::IsEffect(data))
      count("a particle effect of an inner archive", ".eff", data);
    else if (data.size() > 4 && data[0] == 1 && data[1] == 'a' && data[2] == 't' && (data[3] == 'r' || data[3] == 'i'))
      count("an object file of an inner archive", data[3] == 'r' ? ".atr" : ".ati", data);
  });
  std::printf("%zu inner archives with %zu different files, %zu damaged\n", files.Inner().size(), total + innerBad, innerBad);
  std::printf("Readable: %zu fixed models (%zu with collision), %zu with a skeleton, %zu animations, %zu types of objects\n", read[".mtf"],
              solid, read[".atf"], read[".anm"], read[".atr"]);
  std::printf("Readable: %zu particles, %zu emitters, %zu particle effects\n", read[".parx"], read[".emi"], read[".eff"]);
  std::printf("Readable: %zu facial expressions, %zu models that can show them\n", read[".msf"], faces);
  std::printf("Faces: %zu models with %zu animations, %zu pictures. No vertex moves more than %.0f%% of the size of its model. Wrong: %zu\n",
              faceCheck.models.size(), faceCheck.animations.size(), faceCheck.pictures, 100 * static_cast<double>(faceCheck.farthest), faceCheck.bad);
  std::printf("Not readable: %zu\n", unreadable);
  return faceCheck.bad == 0 && bad == 0 && innerBad == 0 && unreadable == 0 ? 0 : 1;
}

// Reads the links of all objects and types, and counts their causes, conditions and events.
int CountLinks(vexxed::GameFiles& files) {
  struct Uses {
    std::string name; // as the first one is written
    std::size_t objects = 0, types = 0, animations = 0;
  };
  std::map<std::string, Uses> causes, conditions, events;
  vexxed::LinkNotes notes;
  std::size_t objects = 0, types = 0, unreadable = 0;
  Uses links;

  const auto add = [&](std::map<std::string, Uses>& uses, const std::string& name, std::size_t Uses::*where) {
    std::string key = name;
    std::transform(key.begin(), key.end(), key.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    Uses& use = uses[key];
    if (use.name.empty())
      use.name = name;
    ++(use.*where);
  };
  const auto count = [&](const vexxed::LinkSet& set, std::size_t Uses::*where) {
    links.*where += set.All().size();
    for (const vexxed::Link& link : set.All()) {
      add(causes, link.cause.name, where);
      for (const vexxed::LinkCondition& condition : link.conditions)
        add(conditions, condition.name, where);
      for (const vexxed::LinkEvent& event : link.events)
        add(events, event.name, where);
    }
  };
  std::set<Bytes> seen; // many files are in several archives
  const auto read = [&](const Bytes& data) {
    if (!seen.insert(data).second)
      return;
    std::string error;
    const auto file = vexxed::ParseCompiledText(data, error);
    if (!file) {
      std::fprintf(stderr, "%s\n", error.c_str());
      ++unreadable;
    } else if (data[3] == 'i') {
      for (const vexxed::TextPart& part : *file) {
        if (part.name != "actor")
          continue;
        ++objects;
        count(vexxed::ReadLinks(part, &notes), &Uses::objects);
      }
    } else {
      ++types;
      const vexxed::TypeLinks type = vexxed::ReadTypeLinks(*file, &notes);
      count(type.links, &Uses::types);
      for (const vexxed::TypeLinks::Timed& timed : type.timed)
        count(timed.links, &Uses::animations);
    }
  };
  std::string message;
  for (const auto& [name, entry] : files.Names())
    if (name.ends_with(".atr") || name.ends_with(".ati"))
      if (const auto data = files.Read(name, message))
        read(*data);
  VisitInnerFiles(files, [&](const Bytes& data) {
    if (data.size() > 4 && data[0] == 1 && data[1] == 'a' && data[2] == 't' && (data[3] == 'r' || data[3] == 'i'))
      read(data);
  });

  std::printf("%zu objects, %zu types of objects, %zu files not readable\n", objects, types, unreadable);
  std::printf("Links: %zu of objects, %zu of types, %zu of animations\n", links.objects, links.types, links.animations);
  std::printf("Left out: %zu links and %zu events for other consoles, %zu links without events, %zu causes or events without a "
              "partner\n", notes.otherConsoleLinks, notes.otherConsoleEvents, notes.withoutEvents, notes.unpaired);
  const auto show = [](const char* title, const std::map<std::string, Uses>& uses) {
    std::printf("\n%-24s objects   types  animations\n", title);
    for (const auto& [key, use] : uses)
      std::printf("%-24s %7zu %7zu %11zu\n", use.name.c_str(), use.objects, use.types, use.animations);
  };
  show("Causes", causes);
  show("Conditions", conditions);
  show("Events", events);
  for (const auto& [title, unknown] : {std::pair{"causes", &notes.unknownCauses}, std::pair{"conditions", &notes.unknownConditions},
                                       std::pair{"events", &notes.unknownEvents}}) {
    std::printf("\nUnknown %s: %zu\n", title, unknown->size());
    for (const auto& [name, times] : *unknown)
      std::printf("%-24s %7zu\n", name.c_str(), times);
  }
  return unreadable == 0 ? 0 : 1;
}

// Lists the effects that are there from the start of each level.
int ListEffects(vexxed::GameFiles& files, const std::string& filter) {
  const auto readFile = [&files](const std::string& name, std::string& error) { return files.Read(name, error); };
  vexxed::ParticleLibrary library;
  std::size_t levels = 0, total = 0, conditional = 0, elsewhere = 0, bones = 0, hidden = 0;
  std::set<std::string> names, missing;
  for (const auto& [name, entry] : files.Names()) {
    if (!name.starts_with("data\\levels\\") || !name.ends_with(".atr") || name.find(filter) == std::string::npos)
      continue;
    std::string error;
    const auto level = vexxed::LinkedLevel::Load(name, readFile, error);
    if (!level) {
      std::fprintf(stderr, "%s cannot be read: %s\n", name.c_str(), error.c_str());
      continue;
    }
    ++levels;
    const auto effects = vexxed::SetupEffects(*level);
    if (!effects.empty())
      std::printf("%zu effects, %zu objects  %s\n", effects.size(), level->objects.size() - 1, name.c_str());
    for (const vexxed::EffectStart& effect : effects) {
      ++total;
      conditional += effect.conditions.empty() ? 0 : 1;
      names.insert(effect.file);
      if (library.Load(effect.file, readFile, error) == vexxed::ParticleLibrary::kNone)
        missing.insert(effect.file);
      const bool isKnown = effect.target < level->objects.size();
      elsewhere += isKnown ? 0 : 1;
      hidden += effect.IsShown(*level) ? 0 : 1;
      std::string where = isKnown ? level->objects[effect.target].type->file : "not known yet";
      where.erase(0, where.rfind('\\') + 1);
      const vexxed::Matrix place = vexxed::PlaceEffect(effect, *level);
      std::printf("  %-55s %-28s at %8.1f %8.1f %8.1f", effect.file.c_str(), where.c_str(), static_cast<double>(place[0][3]),
                  static_cast<double>(place[1][3]), static_cast<double>(place[2][3]));
      if (isKnown && effect.hotPoint >= 0) {
        const auto& points = level->objects[effect.target].type->hotPoints;
        const auto index = static_cast<std::size_t>(effect.hotPoint);
        const bool hasBone = index < points.size() && points[index].bone >= 0 && level->objects[effect.target].type->isCharacter;
        bones += hasBone ? 1 : 0;
        std::printf("  hot point %d%s", effect.hotPoint, index >= points.size() ? " (missing)" : hasBone ? " on a bone" : "");
      }
      std::printf("%s%s%s", effect.follows ? "  follows" : "", effect.isRelative ? "  turned" : "", effect.usesOffset ? "  offset" : "");
      for (const vexxed::LinkCondition& condition : effect.conditions)
        std::printf("  if %s", condition.name.c_str());
      if (effect.delay != 0)
        std::printf("  after %.2f s", static_cast<double>(effect.delay));
      if (effect.repeats != 0)
        std::printf("  repeats %d", effect.repeats);
      if (effect.chance != 0)
        std::printf("  chance %.0f", static_cast<double>(effect.chance));
      std::printf("  AR %d%s\n", static_cast<int>(effect.atEnd), effect.IsShown(*level) ? "" : "  not shown");
    }
  }
  std::printf("%zu levels with %zu effects at the start, %zu different ones; %zu with conditions, %zu on a bone, %zu not shown at first, "
              "%zu without a known object\n", levels, total, names.size(), conditional, bones, hidden, elsewhere);
  for (const std::string& name : missing)
    std::printf("Cannot be read: %s\n", name.c_str());
  return 0;
}

// Lists the files with these endings. The names of files that exist only in the inner archives are not in the developers' list,
// but the files that describe the game's objects mention them.
std::set<std::string> FindNames(vexxed::GameFiles& files, const std::vector<std::string>& endings) {
  std::set<std::string> names;
  const auto search = [&](const Bytes& data, std::string_view ending) {
    const auto same = [](std::uint8_t a, char b) { return (a >= 'A' && a <= 'Z' ? a + 32 : a) == b; };
    for (auto at = data.begin();; ++at) {
      at = std::search(at, data.end(), ending.begin(), ending.end(), same);
      if (at == data.end())
        break;
      auto start = at;
      while (start != data.begin() && at - start < 255 && *std::prev(start) >= ' ' && *std::prev(start) < 127)
        --start;
      const std::string name = vexxed::CleanFileName(std::string(start, at) + std::string(ending));
      const std::size_t root = name.find("data\\");
      if (root != std::string::npos)
        names.insert(name.substr(root));
    }
  };
  VisitInnerFiles(files, [&](const Bytes& data) {
    for (const std::string& ending : endings)
      search(data, ending);
  });
  for (const auto& [name, entry] : files.Names()) {
    std::string message;
    const auto data = name.ends_with(".atr") ? files.Read(name, message) : std::nullopt;
    for (const std::string& ending : endings) {
      if (data)
        search(*data, ending);
    }
  }
  for (const auto& [name, entry] : files.Names()) {
    for (const std::string& ending : endings) {
      if (name.ends_with(ending))
        names.insert(name);
    }
  }
  std::erase_if(names, [&](const std::string& name) { return !files.Has(name); });
  return names;
}

int ListNames(vexxed::GameFiles& files, const std::vector<std::string>& endings, const std::string& filter) {
  const std::set<std::string> names = FindNames(files, endings);
  std::size_t count = 0;
  for (const std::string& name : names) {
    if (name.find(filter) == std::string::npos)
      continue;
    std::printf("%s\n", name.c_str());
    ++count;
  }
  std::fprintf(stderr, "%zu files\n", count);
  return 0;
}

// Lists the levels that can be read, and what is in them.
int ListLevels(vexxed::GameFiles& files, const std::string& filter) {
  std::size_t count = 0;
  for (const auto& [name, entry] : files.Names()) {
    if (!name.starts_with("data\\levels\\") || !name.ends_with(".atr") || name.find(filter) == std::string::npos)
      continue;
    const auto read = [&](const std::string& file, std::string& error) { return files.Read(file, error); };
    std::string error;
    const auto level = vexxed::Level::Load(name, read, error);
    if (level)
      std::printf("%5zu objects%s  %s\n", level->objects.size(), level->start ? ", start" : "       ", name.c_str());
    else
      std::fprintf(stderr, "%s cannot be read: %s\n", name.c_str(), error.c_str());
    count += level ? 1 : 0;
  }
  std::fprintf(stderr, "%zu levels. The ones with a start can be shown with --inside.\n", count);
  return 0;
}

// Reads all sounds, and lists those with this text in their name.
int ListSounds(const vexxed::SoundFiles& files, const std::string& filter) {
  constexpr const char* kTypes[] = {"sound", "stream", "list", "random", "random", "in turn", "parts", "settings", "-"};
  const auto lower = [](std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return text;
  };
  std::map<int, std::string> names;
  for (const auto& [name, number] : files.Names())
    names.emplace(number, name);
  constexpr int kMost = 10000; // AAA_MAXSOUNDS in sound.h is 7191
  std::size_t count = 0, bad = 0, missing = 0;
  std::string error;
  for (int number = 0; number < kMost; ++number) {
    const auto name = names.find(number);
    if (!files.Has(number) || (!filter.empty() && (name == names.end() || lower(name->second).find(filter) == std::string::npos)))
      continue;
    const auto info = files.ReadInfo(number, error);
    if (info && info->HasData() && !files.HasSound(info->dataNumber)) {
      ++missing;
      continue;
    }
    const auto sound = info && info->HasData() ? files.ReadSound(info->dataNumber, error) : std::nullopt;
    if (!info || (info->HasData() && !sound)) {
      std::fprintf(stderr, "sound %d cannot be read: %s\n", number, error.c_str());
      ++bad;
      continue;
    }
    if (info->type == vexxed::SoundInfo::Type::None)
      continue;
    ++count;
    std::printf("%5d  %-8s", number, kTypes[static_cast<std::size_t>(info->type)]);
    if (sound)
      std::printf("  %7.2f s  %s", static_cast<double>(sound->Length()) / sound->rate, sound->channels > 1 ? "stereo" : "mono  ");
    else
      std::printf("  %7zu sounds   ", info->members.size());
    std::printf("  %s\n", name == names.end() ? "" : name->second.c_str());
  }
  std::fprintf(stderr, "%zu sounds, %zu cannot be read, %zu are not on the disc\n", count, bad, missing);
  return bad == 0 ? 0 : 1;
}

// Writes one sound as a .wav file, which other programs can play. `name`: its name or its number
int SaveSound(const vexxed::SoundFiles& files, const std::string& name, const std::string& path) {
  const auto found = files.Names().find(name);
  int number = found != files.Names().end() ? found->second : -1;
  if (number < 0 && !name.empty() && name.size() < 8 && name.find_first_not_of("0123456789") == std::string::npos)
    number = std::stoi(name);
  if (number < 0)
    return Fail("There is no sound with the name " + name);
  std::string error;
  auto info = files.ReadInfo(number, error);
  // Of a list, the first one
  for (int depth = 0; info && !info->HasData() && !info->members.empty() && depth < 8; ++depth)
    info = files.ReadInfo(info->members[0].number, error);
  if (!info)
    return Fail(error);
  if (!info->HasData())
    return Fail("This one has no sound of its own: " + name);
  const auto sound = files.ReadSound(info->dataNumber, error);
  if (!sound)
    return Fail(error);
  const auto data = sound->ToWave();
  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  if (!file.flush())
    return Fail("Cannot write " + path);
  return 0;
}

// Decodes all pictures and all sound.
bool CheckMovie(vexxed::MovieFile& movie, std::string& error) {
  const vexxed::MovieFile::Info about = movie.About();
  vexxed::MoviePictureDecoder decoder;
  vexxed::Texture picture;
  std::vector<std::int16_t> samples;
  std::uint64_t frames = 0;
  std::chrono::steady_clock::duration time{};
  while (movie.HasNext()) {
    const auto part = movie.ReadNext(error);
    const auto start = std::chrono::steady_clock::now();
    if (!part || !decoder.Decode(part->pixels.data(), part->pixels.size(), about.width, about.height, picture, error))
      return false;
    time += std::chrono::steady_clock::now() - start;
    for (const auto& track : part->sound) {
      samples.clear();
      if (!vexxed::DecodeMovieSound(track, about.channels, samples, error))
        return false;
      frames += samples.size() / 2;
    }
  }
  if (frames != std::uint64_t{about.samples} * about.tracks) {
    error = "the sound has another length than the movie says";
    return false;
  }
  std::printf("            is complete; one picture takes %.2f ms\n", std::chrono::duration<double, std::milli>(time).count() / about.pictures);
  return true;
}

// `text`: only movies with this text in their name. If it is "check", all movies are decoded, too.
int ListMovies(const vexxed::GameDisc& disc, const std::string& text) {
  const bool check = text == "check";
  int damaged = 0;
  for (const auto& [name, size] : vexxed::ListMovies(disc)) {
    if (!check && name.find(text) == std::string::npos)
      continue;
    std::string error;
    auto opened = disc.OpenFile(name);
    auto movie = opened ? vexxed::MovieFile::Open(opened->read, opened->size, error) : std::nullopt;
    if (movie) {
      const auto& about = movie->About();
      std::printf("%10u  %-28s %ux%u, %u pictures, %g a second, %.2f seconds; sound: %u channels, %u Hz, %.2f seconds, %u tracks\n", size, name.c_str(),
                  about.width, about.height, about.pictures, static_cast<double>(about.picturesPerSecond), static_cast<double>(about.Seconds()),
                  about.channels, about.rate, about.rate != 0 ? static_cast<double>(about.samples) / about.rate : 0.0, about.tracks);
      if (!check || CheckMovie(*movie, error))
        continue;
    }
    ++damaged;
    std::printf("%s: %s\n", name.c_str(), error.empty() ? "cannot be read" : error.c_str());
  }
  return damaged == 0 ? 0 : 1;
}

std::vector<std::optional<vexxed::Texture>> ReadTextures(vexxed::GameFiles& files, const vexxed::MaterialSet& set) {
  std::vector<std::optional<vexxed::Texture>> textures;
  for (const std::string& name : set.textureNames) {
    std::string error;
    auto picture = files.Read(name, error);
    if (name.ends_with(".atlx")) { // several pictures that take turns: the first one
      const auto list = picture ? vexxed::FilmList::Parse(*picture, error) : std::nullopt;
      picture = list && !list->names.empty() ? files.Read(list->names[0], error) : std::nullopt;
    }
    textures.push_back(picture ? vexxed::Texture::Parse(*picture, error) : std::nullopt);
    if (!textures.back())
      std::fprintf(stderr, "Without the picture %s: %s\n", name.c_str(), error.c_str());
  }
  return textures;
}

int WriteGltf(const Bytes& bytes, const char* path) {
  std::ofstream file(path, std::ios::binary);
  file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  return file.flush() ? 0 : Fail(std::string("Cannot write ") + path);
}

std::string FileStem(const std::string& name) {
  const std::size_t start = name.find_last_of('\\') + 1;
  return name.substr(start, name.find_last_of('.') - start);
}

// Saves a fixed model (.mtf), or a level (.atr) with the objects that are visible at first. Characters stand as at the start of their
// animation. The sky is left out.
int SaveLevelGltf(vexxed::GameFiles& files, const std::string& name, const char* path) {
  std::string error;
  std::vector<vexxed::Level::Object> objects;
  if (name.ends_with(".mtf")) {
    objects.push_back({name, vexxed::kNoChange, {}, 1, true, false, {}, {}});
  } else {
    auto level = vexxed::Level::Load(name, [&](const std::string& file, std::string& message) { return files.Read(file, message); }, error);
    if (!level)
      return Fail(name + ": " + error);
    objects = std::move(level->objects);
  }
  std::vector<vexxed::GltfModel> models;
  std::vector<vexxed::GltfPlace> places;
  std::map<std::string, std::optional<std::size_t>> known;
  for (const auto& object : objects) {
    const auto [found, isNew] = known.emplace(object.model + "|" + object.animation, std::nullopt);
    if (isNew) {
      vexxed::GltfModel model{FileStem(object.model), {}, {}, {}};
      const auto data = files.Read(object.model, error);
      if (data && vexxed::Model::HasSkeleton(*data)) {
        model.character = vexxed::Character::Parse(*data, error);
        const auto clip = model.character && !object.animation.empty() ? files.Read(object.animation, error) : std::nullopt;
        const auto animation = clip ? vexxed::Animation::Parse(*clip, error) : std::nullopt;
        if (animation && animation->bones == model.character->bones.size()) {
          std::vector<vexxed::Character::Vertex> moved;
          vexxed::MoveVertices(*model.character, vexxed::PoseBones(*model.character, *animation, 0), moved);
          model.character->vertices = std::move(moved);
        }
      } else if (data) {
        model.model = vexxed::Model::Parse(*data, error);
      }
      if (model.model || model.character) {
        model.textures = ReadTextures(files, model.model ? static_cast<const vexxed::MaterialSet&>(*model.model) : *model.character);
        found->second = models.size();
        models.push_back(std::move(model));
      } else {
        std::fprintf(stderr, "Without %s: %s\n", object.model.c_str(), error.c_str());
      }
    }
    if (found->second)
      places.push_back({*found->second, object.place});
  }
  if (places.empty())
    return Fail(name + ": there is nothing to save");
  std::printf("%zu models in %zu places\n", models.size(), places.size());
  return WriteGltf(vexxed::MakeGltf(FileStem(name), models, places), path);
}

// Saves a model with a skeleton for Blender, with each animation of the same bones that has one of the texts in its name.
int SaveGltf(vexxed::GameFiles& files, const std::string& wanted, const char* path, const std::vector<std::string>& texts) {
  std::string error;
  const std::string model = vexxed::CleanFileName(wanted);
  if (!model.ends_with(".atf"))
    return SaveLevelGltf(files, model, path);
  const auto data = files.Read(model, error);
  const auto character = data ? vexxed::Character::Parse(*data, error) : std::nullopt;
  if (!character)
    return Fail(model + ": " + error);
  std::optional<vexxed::ExpressionTargets> targets;
  if (vexxed::ExpressionTargets::HasTargets(*data) && !(targets = vexxed::ExpressionTargets::Parse(*data, error)))
    return Fail(model + ": " + error);
  vexxed::GltfCharacter out{FileStem(model), *character, targets ? &*targets : nullptr,
                            vexxed::NameBones(model, character->bones.size()), {}, {}};
  out.textures = ReadTextures(files, *character);
  // Not all names of a PlayStation 2 disc are known, so a whole name also counts when nothing on the disc lists it.
  std::set<std::string> names = FindNames(files, {".anm"});
  for (const std::string& text : texts)
    if (const std::string name = vexxed::CleanFileName(text); name.ends_with(".anm") && files.Has(name))
      names.insert(name);
  for (const std::string& name : names) {
    if (std::none_of(texts.begin(), texts.end(), [&](const std::string& text) { return name.find(vexxed::CleanFileName(text)) != std::string::npos; }))
      continue;
    const auto file = files.Read(name, error);
    auto animation = file ? vexxed::Animation::Parse(*file, error) : std::nullopt;
    if (!animation)
      return Fail(name + ": " + error);
    if (animation->bones != character->bones.size())
      continue; // of another model
    const std::size_t at = name.find_last_of('\\') + 1;
    std::printf("%s: %zu pictures, %d per second\n", name.c_str(), animation->frames, animation->framesPerSecond);
    out.clips.push_back({name.substr(at, name.size() - 4 - at), std::move(*animation)});
  }
  const auto bytes = vexxed::MakeGltf(out);
  if (WriteGltf(bytes, path) != 0)
    return 1;
  std::printf("%zu bones, %zu animations, %zu bytes\n", character->bones.size(), out.clips.size(), bytes.size());
  return 0;
}

} // namespace

int main(int argc, char* argv[]) {
  const std::string command = argc > 2 ? argv[2] : "";
  const bool extract = command == "extract";
  if ((command != "list" && command != "check" && command != "links" && command != "effects" && command != "models" && command != "animations" && command != "levels" && command != "sounds" && command != "sound" && command != "movies" && command != "gltf" && !extract) ||
      (extract && argc < 4) || ((command == "sound" || command == "gltf") && argc < 5)) {
    std::fprintf(stderr, "Usage: vexxed-files <disc image or game folder> list [text]\n"
                         "       vexxed-files <disc image or game folder> check\n"
                         "       vexxed-files <disc image or game folder> models [text]\n"
                         "       vexxed-files <disc image or game folder> animations [text]\n"
                         "       vexxed-files <disc image or game folder> levels [text]\n"
                         "       vexxed-files <disc image or game folder> links\n"
                         "       vexxed-files <disc image or game folder> effects [text]\n"
                         "       vexxed-files <disc image or game folder> sounds [text]\n"
                         "       vexxed-files <disc image or game folder> movies [text | check]\n"
                         "       vexxed-files <disc image or game folder> sound <name or number> <file.wav>\n"
                         "       vexxed-files <disc image or game folder> extract <folder> [text]\n"
                         "       vexxed-files <disc image or game folder> gltf <model.atf> <file.glb> [text of an animation ...]\n"
                         "       vexxed-files <disc image or game folder> gltf <model.mtf | level.atr> <file.glb>\n"
                         "text: only files with this text in their name\n");
    return 2;
  }

  std::string error;
  const auto disc = vexxed::GameDisc::Open(argv[1], error);
  if (!disc)
    return Fail(error);
  if (command == "movies")
    return ListMovies(*disc, argc > 3 ? argv[3] : "");
  auto archive = disc->OpenArchive(error);
  if (!archive)
    return Fail(error);
  if (command == "sounds" || command == "sound") {
    const auto sounds = vexxed::SoundFiles::Open(*archive, error);
    if (!sounds)
      return Fail(error);
    return command == "sound" ? SaveSound(*sounds, argv[3], argv[4]) : ListSounds(*sounds, argc > 3 ? vexxed::CleanFileName(argv[3]) : "");
  }
  vexxed::GameFiles files(std::move(*archive));

  if (command == "check")
    return Check(files);
  if (command == "links")
    return CountLinks(files);
  if (command == "effects")
    return ListEffects(files, argc > 3 ? vexxed::CleanFileName(argv[3]) : "");
  if (command == "models")
    return ListNames(files, {".mtf", ".atf"}, argc > 3 ? vexxed::CleanFileName(argv[3]) : "");
  if (command == "gltf")
    return SaveGltf(files, argv[3], argv[4], {argv + 5, argv + argc});
  if (command == "levels")
    return ListLevels(files, argc > 3 ? vexxed::CleanFileName(argv[3]) : "");
  if (command == "animations")
    return ListNames(files, {".anm"}, argc > 3 ? vexxed::CleanFileName(argv[3]) : "");

  const int filterAt = extract ? 4 : 3;
  const std::string filter = argc > filterAt ? vexxed::CleanFileName(argv[filterAt]) : "";
  std::size_t count = 0;
  for (const auto& [name, entry] : files.Names()) {
    if (name.find(filter) == std::string::npos)
      continue;
    if (extract) {
      std::filesystem::path path;
      if (!OutputPath(argv[3], name, path))
        return Fail("Unsafe file name: " + name);
      const auto data = files.Main().Read(entry);
      if (!data)
        return Fail("Damaged file: " + name);
      std::filesystem::create_directories(path.parent_path());
      std::ofstream file(path, std::ios::binary);
      file.write(reinterpret_cast<const char*>(data->data()), static_cast<std::streamsize>(data->size()));
      if (!file.flush())
        return Fail("Cannot write " + path.string());
    } else {
      std::printf("%10u  %s\n", entry.length, name.c_str());
    }
    ++count;
  }
  std::fprintf(stderr, "%zu files\n", count);
  return 0;
}
