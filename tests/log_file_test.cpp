// The log and the crash report. The test starts itself again as a program that prints something and then crashes in a certain way.
#include "app/log_file.hpp"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;
using vexxed::CrashReport;
using vexxed::LogFile;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

constexpr int kHandledBefore = 86; // how the program ends if what handled crashes before still gets them

#if defined(_WIN32)
static LONG WINAPI Before(EXCEPTION_POINTERS*) { std::_Exit(kHandledBefore); }
#endif
static void BeforeSignal(int) { std::_Exit(kHandledBefore); }

static volatile int* volatile nowhere = nullptr;
static void WriteNowhere() { *nowhere = 1; }

static volatile bool goesOn = true;
static int CallForever(volatile int* from) {
  if (!goesOn)
    return 0;
  volatile int here[256];
  here[0] = from ? *from + 1 : 0;
  return CallForever(here) + here[0];
}

static int Child(const std::string& kind, const fs::path& folder) {
#if defined(_WIN32)
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
  SetUnhandledExceptionFilter(Before);
  std::signal(SIGABRT, BeforeSignal);
#else
  struct sigaction before{};
  before.sa_handler = BeforeSignal;
  before.sa_flags = SA_ONSTACK; // the stack may have overflowed
  for (const int number : {SIGSEGV, SIGBUS, SIGABRT})
    sigaction(number, &before, nullptr);
#endif
  const LogFile log(folder);
  std::printf("first line\n");
  std::fprintf(stderr, "WARNING: second line\n");
  std::printf("no end of line");
  if (kind == "memory")
    WriteNowhere();
  if (kind == "thread")
    std::thread(WriteNowhere).join();
  if (kind == "exception")
    throw std::runtime_error("the reason");
  if (kind == "stack")
    return CallForever(nullptr);
  if (kind == "long")
    for (std::size_t i = 0; i < LogFile::kMostBytes / 50; ++i)
      std::printf("a line that is repeated until the log is really full, and more\n");
  return 0;
}

static std::string ReadFile(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

static bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

static std::size_t Count(const fs::path& folder, const std::string& beginning) {
  std::size_t n = 0;
  for (const auto& entry : fs::directory_iterator(folder))
    n += entry.path().filename().string().starts_with(beginning);
  return n;
}

struct Result {
  int code;
  std::string log, printed;
};

static Result Run(const std::string& program, const fs::path& root, const std::string& kind) {
  const fs::path folder = root / kind, printed = root / (kind + ".out");
  std::string command = "\"" + program + "\" " + kind + " \"" + folder.string() + "\" > \"" + printed.string() + "\" 2>&1";
#if defined(_WIN32)
  command = "\"" + command + "\"";
  const int code = std::system(command.c_str());
#else
  const int status = std::system(command.c_str());
  const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
  Result out{code, {}, ReadFile(printed)};
  for (const auto& entry : fs::directory_iterator(folder))
    out.log = ReadFile(entry.path());
  return out;
}

static void TestTidyUp(const fs::path& root) {
  const fs::path folder = root / "tidy";
  fs::create_directories(folder);
  const auto write = [&](const std::string& name, const std::string& text) { std::ofstream(folder / name) << text; };
  for (int i = 0; i < 9; ++i) {
    write("vexxed-2026010" + std::to_string(i) + "-120000.txt", "fine\n");
    write("crash-2025010" + std::to_string(i) + "-120000.txt", "old\n");
  }
  write("vexxed-20260102-130000.txt", std::string("text\n") + CrashReport::kMark + "\n");
  write("notes.txt", "of the player");
  LogFile::TidyUp(folder);
  CHECK(Count(folder, "vexxed-") == LogFile::kKept - 1);
  CHECK(fs::exists(folder / "vexxed-20260108-120000.txt") && !fs::exists(folder / "vexxed-20260104-120000.txt"));
  // The log with a crash has a new name, and is the newest of its kind.
  CHECK(Count(folder, "crash-") == LogFile::kKept);
  CHECK(fs::exists(folder / "crash-20260102-130000.txt") && !fs::exists(folder / "crash-20250104-120000.txt"));
  CHECK(fs::exists(folder / "notes.txt"));
  LogFile::TidyUp(root / "missing"); // no folder is no problem
}

int main(int argc, char* argv[]) {
  if (argc == 3)
    return Child(argv[1], argv[2]);
  const fs::path root = fs::temp_directory_path() / "vexxed log test";
  fs::remove_all(root);
  fs::create_directories(root);

  const Result fine = Run(argv[0], root, "fine");
  CHECK(fine.code == 0);
  CHECK(Has(fine.log, "Vexxed ") && Has(fine.log, "first line") && Has(fine.log, "WARNING: second line") && Has(fine.log, "no end of line"));
  CHECK(Has(fine.printed, "first line") && Has(fine.printed, "WARNING: second line") && Has(fine.printed, "no end of line"));
  CHECK(!Has(fine.log, CrashReport::kMark));

  for (const std::string kind : {"memory", "thread", "exception", "stack"}) {
    const Result crash = Run(argv[0], root, kind);
    const std::size_t mark = crash.log.find(CrashReport::kMark);
    CHECK(crash.code == kHandledBefore);
    CHECK(mark != std::string::npos && crash.log.find("second line") < mark); // what was printed before comes first
    CHECK(Has(crash.log, "Reason: ") && Has(crash.log, "Calls:\n") && Has(crash.log, "log_file_test"));
#if !defined(_WIN32) // it does not tell what the exception says
    CHECK(Has(crash.log, "the reason") == (kind == "exception"));
    CHECK(Has(crash.log, "again and again") == (kind == "stack"));
#endif
    if (crash.code != kHandledBefore || mark == std::string::npos)
      std::printf("%s ended with %d:\n%s\n", kind.c_str(), crash.code, crash.log.c_str());
  }

  const Result full = Run(argv[0], root, "long");
  CHECK(full.code == 0 && Has(full.log, "The log is full"));
  CHECK(full.printed.size() > LogFile::kMostBytes);

  { // no folder: nothing happens
    const LogFile none{fs::path()};
    CHECK(none.Path().empty());
  }
  TestTidyUp(root);
  fs::remove_all(root);
  if (failures == 0)
    std::printf("All log tests passed\n");
  return failures != 0;
}
