#include "settings.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>

namespace vexxed::explorer {
namespace {

constexpr int kMinWidth = 960, kMinHeight = 600, kMaxWidth = 4096, kMaxHeight = 2560;
constexpr std::size_t kMaxRecent = 6;

std::string CleanLine(std::string line) {
  while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
    line.pop_back();
  return line;
}

bool IsExistingDirectory(const std::string& path) {
  if (path.empty())
    return false;
  std::error_code ec;
  return std::filesystem::is_directory(Utf8Path(path), ec);
}

} // namespace

std::filesystem::path Utf8Path(const std::string& path) {
  const auto* begin = reinterpret_cast<const char8_t*>(path.data());
  return std::filesystem::path(begin, begin + path.size());
}

std::string PathToUtf8(const std::filesystem::path& path) {
  const auto u8 = path.u8string();
  return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

bool FileExists(const std::string& path) {
  std::error_code ec;
  return std::filesystem::exists(Utf8Path(path), ec);
}

std::string ParentFolderOf(const std::string& path) {
  if (path.empty())
    return {};
  const auto p = Utf8Path(path);
  std::error_code ec;
  if (std::filesystem::is_directory(p, ec))
    return PathToUtf8(p);
  const auto parent = p.parent_path();
  return parent.empty() ? std::string{} : PathToUtf8(parent);
}

std::string ResolveFolder(const std::string& preferred, const std::string& fallback) {
  if (IsExistingDirectory(preferred))
    return preferred;
  if (IsExistingDirectory(fallback))
    return fallback;
  return {};
}

std::string ResolveSavePath(const std::string& preferredFolder, const std::string& fallbackFolder,
                            const std::string& filename) {
  const auto folder = ResolveFolder(preferredFolder, fallbackFolder);
  if (folder.empty())
    return filename;
  return PathToUtf8(Utf8Path(folder) / Utf8Path(filename));
}

void ExplorerSettings::AddRecent(const std::string& path) {
  if (path.empty())
    return;
  std::erase(recent, path);
  recent.insert(recent.begin(), path);
  if (recent.size() > kMaxRecent)
    recent.resize(kMaxRecent);
  if (const auto parent = ParentFolderOf(path); !parent.empty())
    lastOpenFolder = parent;
}

ExplorerSettings ExplorerSettings::Parse(const std::string& text) {
  ExplorerSettings out;
  std::istringstream lines(text);
  std::string raw;
  while (std::getline(lines, raw)) {
    const auto line = CleanLine(std::move(raw));
    const auto space = line.find(' ');
    if (space == std::string::npos)
      continue;
    const auto key = line.substr(0, space);
    const auto value = line.substr(space + 1);
    if (value.empty())
      continue;
    if (key == "window") {
      std::istringstream in(value);
      int w = 0, h = 0;
      if (in >> w >> h && w >= kMinWidth && h >= kMinHeight) {
        out.windowWidth = std::min(w, kMaxWidth);
        out.windowHeight = std::min(h, kMaxHeight);
      }
    } else if (key == "open_folder") {
      out.lastOpenFolder = value;
    } else if (key == "export_folder") {
      out.lastExportFolder = value;
    } else if (key == "import_folder") {
      out.lastImportFolder = value;
    } else if (key == "recent") {
      if (out.recent.size() < kMaxRecent && std::find(out.recent.begin(), out.recent.end(), value) == out.recent.end())
        out.recent.push_back(value);
    }
  }
  return out;
}

std::string ExplorerSettings::Write() const {
  std::ostringstream out;
  const int w = std::clamp(windowWidth, kMinWidth, kMaxWidth);
  const int h = std::clamp(windowHeight, kMinHeight, kMaxHeight);
  out << "window " << w << " " << h << "\n";
  if (!lastOpenFolder.empty())
    out << "open_folder " << lastOpenFolder << "\n";
  if (!lastExportFolder.empty())
    out << "export_folder " << lastExportFolder << "\n";
  if (!lastImportFolder.empty())
    out << "import_folder " << lastImportFolder << "\n";
  for (std::size_t i = 0; i < std::min(recent.size(), kMaxRecent); ++i)
    if (!recent[i].empty())
      out << "recent " << recent[i] << "\n";
  return out.str();
}

ExplorerSettings ExplorerSettings::Load(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in)
    return {};
  return Parse({std::istreambuf_iterator<char>(in), {}});
}

bool ExplorerSettings::Save(const std::filesystem::path& file) const {
  if (file.empty())
    return false;
  std::error_code error;
  if (file.has_parent_path())
    std::filesystem::create_directories(file.parent_path(), error);
  std::filesystem::path temp = file;
  temp += ".new";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << Write();
    out.flush();
    if (!out) {
      std::error_code ignored;
      std::filesystem::remove(temp, ignored);
      return false;
    }
  }
  error.clear();
  std::filesystem::rename(temp, file, error);
  if (error) {
    std::error_code rm;
    std::filesystem::remove(file, rm);
    error.clear();
    std::filesystem::rename(temp, file, error);
    if (error) {
      std::error_code ignored;
      std::filesystem::remove(temp, ignored);
      return false;
    }
  }
  return true;
}

} // namespace vexxed::explorer
