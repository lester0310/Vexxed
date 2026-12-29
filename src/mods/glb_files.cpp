#include "mods/glb_files.hpp"

#include "files/film.hpp"
#include "files/mods.hpp"
#include "files/tree_archive.hpp"
#include "mods/picture_file.hpp"

#include <algorithm>
#include <fstream>

namespace vexxed {
namespace {

bool IsCharacter(const std::string& name) { return CleanFileName(name).ends_with(".atf"); }

// Writes the whole file beside its place first, so that the game never finds half of one.
bool WriteFile(const std::filesystem::path& path, const std::vector<std::uint8_t>& data, std::string& error) {
  std::error_code problem;
  std::filesystem::create_directories(path.parent_path(), problem);
  std::filesystem::path other = path;
  other += ".new";
  {
    std::ofstream out(other, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    out.close();
    if (!out)
      problem = std::make_error_code(std::errc::io_error);
  }
  if (!problem)
    std::filesystem::rename(other, path, problem);
  if (!problem)
    return true;
  std::error_code ignored;
  std::filesystem::remove(other, ignored);
  error = "cannot write " + path.string();
  return false;
}

} // namespace

std::optional<GlbFile> GlbFile::Open(GameFiles& files, const std::filesystem::path& path, std::string& error) {
  auto data = ReadWholeFile(path, error);
  return data ? std::optional(GlbFile(files, path, std::move(*data))) : std::nullopt;
}

// Without the mods: the names and pictures in the file come from the disc. A model that only a mod has is there instead.
std::optional<std::vector<std::uint8_t>> GlbFile::ReadOriginal(const std::string& name, std::string& error) const {
  auto data = m_files->ReadFromDisc(name, error);
  return data ? std::move(data) : m_files->Read(name, error);
}

GlbPictures GlbFile::Pictures() const {
  return {m_path.parent_path(), [this](const std::string& name) -> std::optional<Texture> {
            std::string error;
            auto data = m_files->ReadFromDisc(name, error);
            if (data && name.ends_with(".atlx")) { // Vexxed Explorer saves the first of its pictures
              const auto list = FilmList::Parse(*data, error);
              data = list && !list->names.empty() ? m_files->ReadFromDisc(list->names[0], error) : std::nullopt;
            }
            return data ? Texture::Parse(*data, error) : std::nullopt;
          }};
}

std::optional<GlbModel> GlbFile::LoadModel(const std::string& name, std::string& error) const {
  const auto data = ReadOriginal(name, error);
  const auto original = data ? Model::Parse(*data, error) : std::nullopt;
  return original ? LoadGlbModel(m_data, *original, name, Pictures(), error) : std::nullopt;
}

std::optional<GlbModel> GlbFile::LoadNewModel(const std::string& name, std::string& error) const {
  return LoadGlbModel(m_data, Model{}, name, Pictures(), error);
}

std::optional<GlbCharacter> GlbFile::LoadCharacter(const std::string& name, std::string& error) const {
  const auto data = ReadOriginal(name, error);
  const auto original = data ? Character::Parse(*data, error) : std::nullopt;
  if (!original)
    return std::nullopt;
  std::string ignored;
  const auto targets = ExpressionTargets::HasTargets(*data) ? ExpressionTargets::Parse(*data, ignored) : std::nullopt;
  return LoadGlbCharacter(m_data, *original, targets ? &*targets : nullptr, name, Pictures(), error);
}

std::optional<GlbReport> GlbFile::Check(const std::string& name, std::string& error) const {
  if (CleanFileName(name).ends_with(".atr")) {
    auto loaded = LoadNewModel(name, error);
    return loaded ? std::optional(std::move(loaded->report)) : std::nullopt;
  }
  if (!CanReplace(name)) {
    error = "only a model of the game (.mtf or .atf) can be replaced, not " + name;
    return std::nullopt;
  }
  if (IsCharacter(name)) {
    auto loaded = LoadCharacter(name, error);
    return loaded ? std::optional(std::move(loaded->report)) : std::nullopt;
  }
  auto loaded = LoadModel(name, error);
  return loaded ? std::optional(std::move(loaded->report)) : std::nullopt;
}

bool CanReplace(const std::string& name) {
  const std::string clean = CleanFileName(name);
  return clean.ends_with(".mtf") || clean.ends_with(".atf");
}

std::optional<std::filesystem::path> PlaceInMod(const std::filesystem::path& mod, const std::string& name) {
  auto path = CanReplace(name) ? ResolveModPath(mod, name) : std::nullopt;
  if (path)
    path->replace_extension(".glb");
  return path;
}

std::optional<GlbReport> InstallGlb(GameFiles& files, const std::filesystem::path& source, const std::string& name, const std::filesystem::path& mod,
                                    std::string& error) {
  const auto file = GlbFile::Open(files, source, error);
  auto report = file ? file->Check(name, error) : std::nullopt;
  const auto place = report ? PlaceInMod(mod, name) : std::nullopt;
  if (!place) {
    if (report)
      error = "this is not the name of a file of the game: " + name;
    return std::nullopt;
  }
  std::error_code ignored;
  if (std::filesystem::equivalent(source, *place, ignored)) // it is there already
    return report;
  // The pictures first: the .glb is not complete without them.
  std::vector<std::filesystem::path> all = report->files;
  std::sort(all.begin(), all.end());
  all.erase(std::unique(all.begin(), all.end()), all.end());
  for (const std::filesystem::path& picture : all) {
    const auto data = ReadWholeFile(source.parent_path() / picture, error);
    if (!data || !WriteFile(place->parent_path() / picture, *data, error))
      return std::nullopt;
  }
  const auto data = ReadWholeFile(source, error);
  if (!data || !WriteFile(*place, *data, error))
    return std::nullopt;
  if (const auto about = mod / "mod.txt"; !std::filesystem::exists(about, ignored)) {
    const std::string text = "name " + mod.filename().string() + "\nenabled true\n";
    WriteFile(about, {text.begin(), text.end()}, error); // the mod works without it
    error.clear();
  }
  return report;
}

} // namespace vexxed
