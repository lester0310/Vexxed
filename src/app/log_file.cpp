#include "app/log_file.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <thread>
#include <vector>

#include <fcntl.h>
#if defined(_WIN32)
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <unistd.h>
#endif

namespace vexxed {
namespace {

namespace fs = std::filesystem;

constexpr char kEnding[] = ".txt";

#if defined(_WIN32)
constexpr int kOut = 1, kError = 2;
int OpenNew(const fs::path& path) {
  int file = -1;
  _wsopen_s(&file, path.c_str(), _O_WRONLY | _O_CREAT | _O_EXCL | _O_APPEND | _O_BINARY | _O_NOINHERIT, _SH_DENYNO, _S_IREAD | _S_IWRITE);
  return file;
}
bool OpenPipe(int (&ends)[2]) { return _pipe(ends, 4096, _O_BINARY | _O_NOINHERIT) == 0; }
int Copy(int file) { return _dup(file); }
void Replace(int with, int file) { _dup2(with, file); }
void Close(int file) { _close(file); }
int Read(int file, char* to, std::size_t size) { return _read(file, to, static_cast<unsigned>(size)); }
int Write(int file, const char* text, std::size_t size) { return _write(file, text, static_cast<unsigned>(size)); }
std::tm LocalTime(std::time_t now) {
  std::tm out{};
  localtime_s(&out, &now);
  return out;
}
#else
constexpr int kOut = STDOUT_FILENO, kError = STDERR_FILENO;
// Programs that this one starts, such as the file picker, get stdout and stderr, but none of the others.
int Own(int file) {
  if (file >= 0)
    fcntl(file, F_SETFD, FD_CLOEXEC);
  return file;
}
int OpenNew(const fs::path& path) { return Own(open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_APPEND, 0644)); }
bool OpenPipe(int (&ends)[2]) {
  if (pipe(ends) != 0)
    return false;
  Own(ends[0]);
  Own(ends[1]);
  return true;
}
int Copy(int file) { return Own(dup(file)); }
void Replace(int with, int file) { dup2(with, file); }
void Close(int file) { close(file); }
int Read(int file, char* to, std::size_t size) { return static_cast<int>(read(file, to, size)); }
int Write(int file, const char* text, std::size_t size) { return static_cast<int>(write(file, text, size)); }
std::tm LocalTime(std::time_t now) {
  std::tm out{};
  localtime_r(&now, &out);
  return out;
}
#endif

void WriteAll(int file, std::string_view text) {
  while (!text.empty()) {
    const int n = Write(file, text.data(), text.size());
    if (n <= 0)
      return;
    text.remove_prefix(static_cast<std::size_t>(n));
  }
}

bool HasCrash(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  const std::string text{std::istreambuf_iterator<char>(file), {}};
  return text.find(CrashReport::kMark) != std::string::npos;
}

// The names hold the date, so their order is that of time. The date must follow at once: "vexxplorer-crash-" is another kind.
std::vector<fs::path> Find(const fs::path& folder, std::string_view beginning) {
  std::vector<fs::path> out;
  std::error_code error;
  for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
    const std::string name = it->path().filename().string();
    if (name.starts_with(beginning) && name.ends_with(kEnding) && name.size() > beginning.size() && name[beginning.size()] >= '0' && name[beginning.size()] <= '9')
      out.push_back(it->path());
  }
  std::sort(out.begin(), out.end());
  return out;
}

void DeleteOldest(const std::vector<fs::path>& files, std::size_t kept) {
  std::error_code unimportant;
  for (std::size_t i = 0; i + kept < files.size(); ++i)
    fs::remove(files[i], unimportant);
}

} // namespace

// A pipe takes the place of stdout or stderr. A thread reads it, and hands the text to the log and to where it went before.
class LogFile::Stream {
public:
  Stream(LogFile& log, std::FILE* stream, int file) : m_stream(stream), m_file(file) {
    int ends[2];
#if defined(_WIN32)
    // A program with a window and no console, as Vexxplorer and the level editor, has no stdout. Then what it prints goes only into the log.
    if (_fileno(stream) < 0 && std::freopen("NUL", "w", stream))
      file = m_file = _fileno(stream);
#endif
    std::fflush(stream);
    if ((m_before = Copy(file)) < 0)
      return;
    if (!OpenPipe(ends)) {
      Close(m_before);
      m_before = -1;
      return;
    }
    Replace(ends[1], file);
    Close(ends[1]);
    // What still waits in the program is lost in a crash. Windows has no buffers for single lines.
#if defined(_WIN32)
    std::setvbuf(stream, nullptr, _IONBF, 0);
#else
    std::setvbuf(stream, nullptr, _IOLBF, BUFSIZ);
#endif
    // It takes no memory from the heap: after a crash that may be locked, and this thread still has to write the last lines.
    m_thread = std::thread([&log, from = ends[0], to = m_before] {
      char part[4096];
      for (int n; (n = Read(from, part, sizeof(part))) > 0;) {
        std::string_view text(part, static_cast<std::size_t>(n));
        const std::size_t end = text.find(kEnd);
        text = text.substr(0, end);
        WriteAll(to, text);
        log.Add(text);
        if (end != std::string_view::npos)
          break;
      }
      Close(from);
    });
  }

  ~Stream() {
    if (m_before < 0)
      return;
    std::fflush(m_stream);
    // Not by closing the pipe: a program that was started from here may still have it open.
    WriteAll(m_file, std::string_view(&kEnd, 1));
    m_thread.join();
    Replace(m_before, m_file);
    Close(m_before);
  }

  Stream(const Stream&) = delete;
  Stream& operator=(const Stream&) = delete;

private:
  static constexpr char kEnd = '\0'; // no text contains it

  std::FILE* m_stream;
  int m_file, m_before = -1;
  std::thread m_thread;
};

void LogFile::TidyUp(const fs::path& folder, const LogProgram& program) {
  std::error_code unimportant;
  for (const fs::path& path : Find(folder, program.log))
    if (HasCrash(path))
      fs::rename(path, folder / (program.crash + path.filename().string().substr(std::string_view(program.log).size())), unimportant);
  DeleteOldest(Find(folder, program.log), kKept - 1);
  DeleteOldest(Find(folder, program.crash), kKept);
}

LogFile::LogFile(const fs::path& folder, const LogProgram& program) {
  if (folder.empty())
    return;
  std::error_code unimportant;
  fs::create_directories(folder, unimportant);
  TidyUp(folder, program);
  const std::tm now = LocalTime(std::time(nullptr));
  char date[32];
  std::strftime(date, sizeof(date), "%Y%m%d-%H%M%S", &now);
  // Two programs may start in the same second.
  for (int i = 1; i < 10 && m_file < 0; ++i) {
    m_path = folder / (std::string(program.log) + date + (i > 1 ? "-" + std::to_string(i) : "") + kEnding);
    m_file = OpenNew(m_path);
  }
  if (m_file < 0) {
    m_path.clear();
    std::fprintf(stderr, "WARNING: There is no log, because %s cannot be written\n", folder.string().c_str());
    return;
  }
  std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", &now);
  WriteAll(m_file, std::string(program.name) + " " + VEXXED_VERSION + ", build " + VEXXED_BUILD + ", " + CrashReport::System() + ", " + date + "\n");
  m_crash.emplace(m_file);
  m_out = std::make_unique<Stream>(*this, stdout, kOut);
  m_error = std::make_unique<Stream>(*this, stderr, kError);
}

LogFile::~LogFile() {
  m_error.reset();
  m_out.reset();
  m_crash.reset();
  if (m_file >= 0)
    Close(m_file);
}

void LogFile::Add(std::string_view text) {
  const std::lock_guard lock(m_mutex);
  while (!text.empty() && m_bytes < kMostBytes) {
    if (m_isNewLine) {
      const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - m_start).count();
      char time[32];
      const int size = std::snprintf(time, sizeof(time), "%5lld.%03lld  ", ms / 1000, ms % 1000);
      WriteAll(m_file, std::string_view(time, static_cast<std::size_t>(size)));
    }
    const std::string_view line = text.substr(0, std::min(text.find('\n'), text.size() - 1) + 1);
    WriteAll(m_file, line);
    m_isNewLine = line.back() == '\n';
    m_bytes += line.size();
    text.remove_prefix(line.size());
    if (m_bytes >= kMostBytes)
      WriteAll(m_file, "\nThe log is full. What comes now was only printed.\n");
  }
}

} // namespace vexxed
