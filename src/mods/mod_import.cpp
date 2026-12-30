#include "mods/mod_import.hpp"

#include "mods/glb_files.hpp"
#include "mods/picture_file.hpp"
#include "mods/zip_file.hpp"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace vexxed {
namespace {

constexpr std::size_t kMostFiles = 50'000;
constexpr std::uint64_t kLargestFile = 512ull << 20, kLargestMod = 8ull << 30;
constexpr std::string_view kData = "data", kAbout = "mod.txt";

std::string Lower(std::string_view text) {
  std::string out(text);
  for (char& letter : out)
    letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
  return out;
}

std::string GenericText(const std::filesystem::path& path) { // with / also on Windows
  std::string out = PathToText(path);
  std::replace(out.begin(), out.end(), '\\', '/');
  return out;
}

// A folder or a .zip file. Names have / between the folders.
struct Source {
  struct File {
    std::string name;
    std::uint64_t size = 0;
    std::filesystem::path path; // in a folder
    std::size_t entry = 0;      // in a .zip file
  };
  std::string name; // of itself, without ".zip"
  std::vector<File> files;
  std::optional<ZipFile> zip;

  std::optional<std::vector<std::uint8_t>> Read(const File& file, std::string& error) {
    return zip ? zip->Read(zip->Entries()[file.entry], error) : ReadWholeFile(file.path, error);
  }
};

std::optional<Source> OpenZip(const std::filesystem::path& path, const std::filesystem::path& shown, std::string& error) {
  Source out;
  out.name = PathToText(shown.stem());
  if (!(out.zip = ZipFile::Open(path, error))) {
    if (const std::string ending = Lower(PathToText(shown.extension())); ending != ".zip")
      error = "only a .zip file or a folder can be imported; unpack this file first, and then import the folder";
    return std::nullopt;
  }
  const auto& entries = out.zip->Entries();
  for (std::size_t i = 0; i < entries.size(); ++i)
    out.files.push_back({entries[i].name, entries[i].size, {}, i});
  return out;
}

std::optional<Source> OpenFolder(std::filesystem::path path, const std::stop_token& stop, std::string& error) {
  if (!path.has_filename()) // it ends with a slash
    path = path.parent_path();
  Source out;
  out.name = PathToText(path.filename());
  std::string before;
  if (Lower(out.name) == kData) { // the player went one folder too far
    before = "data/";
    out.name = PathToText(path.parent_path().filename());
  }
  std::error_code problem;
  for (std::filesystem::recursive_directory_iterator at(path, std::filesystem::directory_options::skip_permission_denied, problem), end; !problem && at != end;
       at.increment(problem)) {
    std::error_code ignored;
    if (!at->is_regular_file(ignored))
      continue;
    if (out.files.size() == kMostFiles || stop.stop_requested()) {
      error = "there are too many files in this folder; choose the folder of the mod itself";
      return std::nullopt;
    }
    out.files.push_back({before + GenericText(at->path().lexically_relative(path)), at->file_size(ignored), at->path(), 0});
  }
  if (problem) {
    error = "the folder cannot be read";
    return std::nullopt;
  }
  return out;
}

// Files that systems leave everywhere
bool IsHidden(std::string_view name) {
  return name.starts_with('.') || name.starts_with("__MACOSX/") || name.find("/.") != std::string_view::npos || Lower(name).ends_with("thumbs.db") ||
         Lower(name).ends_with("desktop.ini");
}

// Where the mod begins in the names: before "data/". The one that lies least deep counts.
std::optional<std::string> FindRoot(const std::vector<Source::File>& files, std::string& error) {
  std::set<std::string> roots;
  std::ptrdiff_t least = -1;
  for (const Source::File& file : files) {
    if (IsHidden(file.name))
      continue;
    const std::string name = "/" + Lower(file.name);
    const std::size_t found = name.find("/data/");
    if (found == std::string::npos)
      continue;
    std::string root = file.name.substr(0, found == 0 ? 0 : found - 1); // `name` has one more letter
    const std::ptrdiff_t depth = std::count(name.begin(), name.begin() + static_cast<std::ptrdiff_t>(found), '/');
    if (least < 0 || depth < least) {
      least = depth;
      roots.clear();
    }
    if (depth == least)
      roots.insert(std::move(root));
  }
  if (roots.empty())
    error = "there is no folder \"data\" in it, so it is not a mod for this game";
  else if (roots.size() > 1)
    error = "there is more than one mod in it; import them one after the other";
  return roots.size() == 1 ? std::optional(*roots.begin()) : std::nullopt;
}

// A name that every system accepts
std::string FolderName(std::string_view name) {
  std::string out;
  for (const char letter : Lower(name))
    if ((letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '.' || letter == '_')
      out += letter;
    else if (!out.empty() && out.back() != '-')
      out += '-';
  while (!out.empty() && (out.back() == '-' || out.back() == '.'))
    out.pop_back();
  out.erase(0, out.find_first_not_of('.'));
  constexpr std::size_t kLongest = 64;
  return out.empty() ? "mod" : out.substr(0, kLongest);
}

bool Write(const std::filesystem::path& path, const std::vector<std::uint8_t>& data) {
  std::error_code problem;
  std::filesystem::create_directories(path.parent_path(), problem);
  std::ofstream out(path, std::ios::binary);
  out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  out.close();
  return static_cast<bool>(out);
}

} // namespace

std::optional<CopiedMod> CopyMod(const std::filesystem::path& source, const std::filesystem::path& place, const Progress& progress, const std::stop_token& stop,
                                 std::string& error, const std::string& name) {
  std::error_code ignored;
  auto from = std::filesystem::is_directory(source, ignored) ? OpenFolder(source, stop, error) : OpenZip(source, name.empty() ? source : TextToPath(name), error);
  const auto root = from ? FindRoot(from->files, error) : std::nullopt;
  if (!root)
    return std::nullopt;
  const std::string before = root->empty() ? "" : *root + "/";
  std::vector<std::pair<const Source::File*, std::filesystem::path>> wanted;
  std::uint64_t all = 0, done = 0;
  for (const Source::File& file : from->files) {
    if (IsHidden(file.name) || !file.name.starts_with(before))
      continue;
    const std::string inMod = Lower(std::string_view(file.name).substr(before.size())); // the game asks for its files in small letters
    if (inMod != kAbout && !inMod.starts_with("data/"))
      continue;
    const auto path = ResolveModPath(place, inMod);
    if (!path) {
      error = "it has a file with an impossible name: " + file.name;
      return std::nullopt;
    }
    if (file.size > kLargestFile || (all += file.size) > kLargestMod || wanted.size() == kMostFiles) {
      error = "it is too large: " + file.name;
      return std::nullopt;
    }
    wanted.emplace_back(&file, *path);
  }
  for (const auto& [file, path] : wanted) {
    if (stop.stop_requested())
      return std::nullopt;
    const auto data = from->Read(*file, error);
    if (!data)
      return std::nullopt;
    if (!Write(path, *data)) {
      error = "cannot write " + PathToText(path) + "; perhaps the disk is full";
      return std::nullopt;
    }
    done += file->size;
    progress(all == 0 ? 1.0f : static_cast<float>(static_cast<double>(done) / static_cast<double>(all)));
  }
  const std::string shown = root->empty() ? from->name : root->substr(root->rfind('/') + 1);
  if (!std::filesystem::exists(place / kAbout, ignored)) {
    const std::string text = "name " + shown + "\n";
    Write(place / kAbout, {text.begin(), text.end()});
  }
  CopiedMod mod{FolderName(shown), ReadModInfo(place)};
  if (mod.info.name == PathToText(place.filename())) // its mod.txt has no name
    mod.info.name = shown;
  return mod;
}

bool CheckMod(GameFiles& files, const std::filesystem::path& mod, const std::function<void(const ModFileCheck&)>& tell, const Progress& progress,
              const std::stop_token& stop) {
  std::error_code problem;
  std::vector<std::filesystem::path> paths;
  for (std::filesystem::recursive_directory_iterator at(mod, problem), end; !problem && at != end; at.increment(problem)) {
    std::error_code ignored;
    if (const auto ending = at->path().extension(); at->is_regular_file(ignored) && (ending == ".glb" || ending == ".png"))
      paths.push_back(at->path());
  }
  if (problem)
    return false;
  std::sort(paths.begin(), paths.end());
  for (std::size_t i = 0; i < paths.size() && !stop.stop_requested(); ++i) {
    const std::filesystem::path& path = paths[i];
    const std::string name = GenericText(path.lexically_relative(mod).replace_extension());
    ModFileCheck check{name, {}, {}, {}};
    if (path.extension() == ".png") {
      const auto data = ReadWholeFile(path, check.error);
      if (data && PictureFile::Read(*data, check.error) && !files.Has(name + ".tgax") && !name.starts_with("data/levels/custom/"))
        check.note = "the game has no picture with this name"; // perhaps a .glb beside it uses it
    } else {
      // A .glb beside the .atr of an object without a model adds one.
      check.name = name + (files.Has(name + ".atf") ? ".atf" : files.Has(name + ".mtf") || !files.Has(name + ".atr") ? ".mtf" : ".atr");
      if (!files.Has(check.name))
        check.error = "the game has no model with this name";
      else if (const auto file = GlbFile::Open(files, path, check.error))
        check.report = file->Check(check.name, check.error);
    }
    tell(check);
    progress(static_cast<float>(i + 1) / static_cast<float>(paths.size()));
  }
  return true;
}

} // namespace vexxed
