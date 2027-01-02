// The logs of Vexxplorer and the level editor: their own names, their own first line, a report after a crash, and their own limit.
// Started with the name of the tool. The test starts itself again as a program that writes a log and may crash.
#include "app/log_export.hpp"
#include "app/log_file.hpp"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;
using vexxed::CrashReport;
using vexxed::LogFile;
using vexxed::LogProgram;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

constexpr int kHandledBefore = 86; // how the program ends if what handled crashes before still gets them

#if defined(_WIN32)
static LONG WINAPI Before(EXCEPTION_POINTERS*) { std::_Exit(kHandledBefore); }
#endif
static void BeforeSignal(int) { std::_Exit(kHandledBefore); }

static volatile int* volatile nowhere = nullptr;

static const LogProgram* Find(const std::string& tool) {
  if (tool == "vexxplorer")
    return &vexxed::kExplorerLog;
  return tool == "editor" ? &vexxed::kEditorLog : nullptr;
}

static int Child(const LogProgram& program, const std::string& kind, const fs::path& folder) {
#if defined(_WIN32)
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  SetUnhandledExceptionFilter(Before);
#else
  struct sigaction before{};
  before.sa_handler = BeforeSignal;
  for (const int number : {SIGSEGV, SIGBUS})
    sigaction(number, &before, nullptr);
#endif
  const LogFile log(folder, program);
  std::fprintf(stderr, "WARNING: a line of the tool\n");
  if (kind == "crash")
    *nowhere = 1;
  return 0;
}

static std::string ReadFile(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

static bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

static std::vector<std::string> Names(const fs::path& folder) {
  std::vector<std::string> out;
  for (const auto& entry : fs::directory_iterator(folder))
    out.push_back(entry.path().filename().string());
  return out;
}

static std::size_t Count(const fs::path& folder, const std::string& beginning) {
  std::size_t n = 0;
  for (const std::string& name : Names(folder))
    n += name.starts_with(beginning);
  return n;
}

static int Run(const std::string& program, const std::string& tool, const std::string& kind, const fs::path& folder) {
  std::string command = "\"" + program + "\" " + tool + " " + kind + " \"" + folder.string() + "\" > \"" + folder.string() + ".out\" 2>&1";
#if defined(_WIN32)
  command = "\"" + command + "\"";
  return std::system(command.c_str());
#else
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

// The first line says which program, which build and which system.
static void TestStart(const std::string& self, const std::string& tool, const LogProgram& program, const fs::path& folder) {
  CHECK(Run(self, tool, "fine", folder) == 0);
  const std::vector<std::string> names = Names(folder);
  CHECK(names.size() == 1);
  if (names.size() != 1)
    return;
  CHECK(names[0].starts_with(program.log) && names[0].ends_with(".txt") && !Has(names[0], "crash"));
  const std::string log = ReadFile(folder / names[0]);
  CHECK(log.starts_with(std::string(program.name) + " " + VEXXED_VERSION + ", build "));
  CHECK(Has(log.substr(0, log.find('\n')), ", " + CrashReport::System() + ", "));
  CHECK(Has(log, "WARNING: a line of the tool") && !Has(log, CrashReport::kMark));
}

// A crash leaves a report, and at the next start the log has the name of a crash of this tool.
static void TestCrash(const std::string& self, const std::string& tool, const LogProgram& program, const fs::path& folder) {
  CHECK(Run(self, tool, "crash", folder) == kHandledBefore);
  const std::vector<std::string> names = Names(folder);
  CHECK(names.size() == 1);
  if (names.size() != 1)
    return;
  const std::string log = ReadFile(folder / names[0]);
  const std::size_t mark = log.find(CrashReport::kMark);
  CHECK(log.starts_with(std::string(program.name) + " "));
  CHECK(mark != std::string::npos && log.find("a line of the tool") < mark);
  CHECK(Has(log, "Reason: ") && Has(log, "Calls:\n") && Has(log, "tool_logs_test"));
  if (mark == std::string::npos)
    std::printf("The log of the crash:\n%s\n", log.c_str());
  CHECK(Run(self, tool, "fine", folder) == 0);
  const std::string renamed = program.crash + names[0].substr(std::string(program.log).size());
  CHECK(Has(ReadFile(folder / renamed), CrashReport::kMark));
  // The new log may have the name that the old one had, if both began in the same second.
  CHECK(Names(folder).size() == 2 && Count(folder, program.crash) == 1);
  for (const std::string& name : Names(folder))
    CHECK(name == renamed || (name.starts_with(program.log) && !Has(ReadFile(folder / name), CrashReport::kMark)));
}

// The three programs share the folder. Each deletes only its own old logs.
static void TestLimit(const LogProgram& program, const fs::path& folder) {
  fs::create_directories(folder);
  const auto write = [&](const std::string& name, const std::string& text) { std::ofstream(folder / name) << text; };
  for (const LogProgram* one : vexxed::kLogPrograms)
    for (int i = 0; i < 9; ++i) {
      write(one->log + ("2026010" + std::to_string(i)) + "-120000.txt", "fine\n");
      write(one->crash + ("2025010" + std::to_string(i)) + "-120000.txt", std::string(CrashReport::kMark) + "\n");
    }
  const auto count = [&](const std::string& beginning) { // of one kind: the date follows at once
    std::size_t n = 0;
    for (const std::string& name : Names(folder))
      n += name.starts_with(beginning) && name[beginning.size()] == '2';
    return n;
  };
  LogFile::TidyUp(folder, program);
  for (const LogProgram* one : vexxed::kLogPrograms) {
    CHECK(count(one->log) == (one == &program ? LogFile::kKept - 1 : 9));
    CHECK(count(one->crash) == (one == &program ? LogFile::kKept : 9));
  }
  CHECK(fs::exists(folder / (program.log + std::string("20260108-120000.txt"))) && !fs::exists(folder / (program.log + std::string("20260104-120000.txt"))));
  LogFile::TidyUp(folder); // the game leaves those of the tools
  CHECK(count(program.log) == LogFile::kKept - 1 && count(program.crash) == LogFile::kKept);
  CHECK(count(vexxed::kGameLog.log) == LogFile::kKept - 1 && count(vexxed::kGameLog.crash) == LogFile::kKept);
  // "Save logs" of the game takes them along.
  const std::string joined = vexxed::JoinLogs(folder, "");
  CHECK(Has(joined, program.log + std::string("20260108-120000.txt")) && Has(joined, program.crash + std::string("20250108-120000.txt")));
}

int main(int argc, char* argv[]) {
  const LogProgram* const program = argc > 1 ? Find(argv[1]) : nullptr;
  if (!program) {
    std::printf("Usage: tool_logs_test vexxplorer|editor\n");
    return 2;
  }
  if (argc == 4)
    return Child(*program, argv[2], argv[3]);
  const std::string tool = argv[1];
  CHECK(program != &vexxed::kGameLog && std::string(program->log) != vexxed::kGameLog.log && !std::string(program->crash).starts_with(vexxed::kGameLog.crash));
  const fs::path root = fs::temp_directory_path() / ("vexxed " + tool + " log test");
  fs::remove_all(root);
  fs::create_directories(root);
  TestStart(argv[0], tool, *program, root / "start");
  TestCrash(argv[0], tool, *program, root / "crash");
  TestLimit(*program, root / "limit");
  fs::remove_all(root);
  if (failures == 0)
    std::printf("All log tests of %s passed\n", program->name);
  return failures != 0;
}
