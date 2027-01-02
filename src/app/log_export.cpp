#include "app/log_export.hpp"

#include "app/log_file.hpp"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

namespace vexxed {
namespace {

namespace fs = std::filesystem;
constexpr std::size_t kMostBytes = 20 << 20; // GitHub takes files of 25 MB

void ReplaceAll(std::string& text, const std::string& what, const std::string& with) {
  if (what.size() < 3) // "/" alone is no folder of a player
    return;
  for (std::size_t at = 0; (at = text.find(what, at)) != std::string::npos; at += with.size())
    text.replace(at, what.size(), with);
}

} // namespace

std::string JoinLogs(const fs::path& folder, const std::string& home) {
  std::vector<fs::path> files;
  std::error_code error;
  for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
    const std::string name = it->path().filename().string();
    const auto isOf = [&](const LogProgram* program) { return name.starts_with(program->log) || name.starts_with(program->crash); };
    if (name.ends_with(".txt") && std::any_of(std::begin(kLogPrograms), std::end(kLogPrograms), isOf))
      files.push_back(it->path());
  }
  const auto isCrash = [](const fs::path& path) { return path.filename().string().find("crash-") != std::string::npos; };
  std::sort(files.begin(), files.end(), [&](const fs::path& a, const fs::path& b) { // their names have the date
    return isCrash(a) != isCrash(b) ? isCrash(a) : a.filename() > b.filename();
  });
  std::string slashes = home;
  while (slashes.size() > 1 && (slashes.back() == '/' || slashes.back() == '\\'))
    slashes.pop_back();
  std::string forward = slashes;
  std::replace(forward.begin(), forward.end(), '\\', '/');
  std::string all;
  for (const fs::path& path : files) {
    std::ifstream in(path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), {}};
    ReplaceAll(text, slashes, "~");
    ReplaceAll(text, forward, "~");
    const std::string title = "######## " + path.filename().string() + " ########\n";
    if (all.size() + title.size() + text.size() + 2 > kMostBytes)
      break;
    all += title + text + (text.ends_with('\n') ? "\n" : "\n\n");
  }
  return all;
}

std::string NameOfJoinedLogs() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#if defined(_WIN32)
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  char date[16];
  std::strftime(date, sizeof(date), "%Y%m%d", &local);
  return std::string("vexxed-logs-") + date + ".txt";
}

bool WriteText(const fs::path& file, const std::string& text) {
  std::ofstream out(file, std::ios::binary);
  out << text;
  out.close();
  return !out.fail();
}

} // namespace vexxed
