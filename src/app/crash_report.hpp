// Writes down why the program crashed: the reason, the address, and the calls that led there. See docs/notes/logs.md.
//
// Only what is safe in a program that is already broken: no memory from the heap, and no streams. Afterwards the system goes on as
// it would without this, so its own crash reports still appear.
#pragma once

#include <string>

namespace vexxed {

class CrashReport {
public:
  static constexpr char kMark[] = "=== CRASH ==="; // the first line of a report

  // `file`: an open file, which must stay open as long as this. Only one may exist at a time.
  explicit CrashReport(int file);
  ~CrashReport();
  CrashReport(const CrashReport&) = delete;
  CrashReport& operator=(const CrashReport&) = delete;

  static std::string System(); // such as "Darwin 27.3.0 arm64"
};

} // namespace vexxed
