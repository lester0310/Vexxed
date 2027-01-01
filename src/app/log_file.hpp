// Keeps what the program prints in a file, for bug reports: most players never see a console. If the program crashes, the reason and
// the calls that led there are added (crash_report.hpp). See docs/notes/logs.md.
#pragma once

#include "app/crash_report.hpp"

#include <chrono>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace vexxed {

class LogFile {
public:
  static constexpr std::size_t kKept = 5;               // of each kind, with the new one: logs, and logs of crashes
  static constexpr std::size_t kMostBytes = 4 << 20;    // of one log; what comes after is only printed

  // From now on, all that goes to stdout and stderr also goes to a new file in `folder`. Empty: it does nothing.
  // It never fails: without a file, the program only prints, as before.
  explicit LogFile(const std::filesystem::path& folder);
  ~LogFile();
  LogFile(const LogFile&) = delete;
  LogFile& operator=(const LogFile&) = delete;

  const std::filesystem::path& Path() const { return m_path; } // empty: there is none

  // Gives the logs that end with a crash a name that says so, and deletes the oldest ones, so that there is room for a new one.
  static void TidyUp(const std::filesystem::path& folder);

private:
  class Stream; // stdout or stderr

  void Add(std::string_view text); // called by the threads of the streams

  std::filesystem::path m_path;
  int m_file = -1;
  std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();
  std::mutex m_mutex; // for what follows
  std::size_t m_bytes = 0;
  bool m_isNewLine = true;
  std::unique_ptr<Stream> m_out, m_error;
  std::optional<CrashReport> m_crash;
};

} // namespace vexxed
