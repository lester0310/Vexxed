#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE // dladdr, and the registers in ucontext.h
#endif

#include "app/crash_report.hpp"

#include <array>
#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <iterator>
#include <string_view>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <io.h>
#else
#include <dlfcn.h>
#include <sys/ucontext.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include <unwind.h>
#endif

namespace vexxed {
namespace {

std::atomic<int> reportFile = -1;
std::atomic<bool> isReported = false; // several threads may crash at once
std::terminate_handler terminateBefore = nullptr;
constexpr int kMostCalls = 64;

void Put(std::string_view text) {
#if defined(_WIN32)
  _write(reportFile, text.data(), static_cast<unsigned>(text.size()));
#else
  [[maybe_unused]] const ssize_t unimportant = write(reportFile, text.data(), text.size());
#endif
}

void PutHex(std::uintptr_t value) {
  char digits[2 + 2 * sizeof(value)];
  char* first = std::end(digits);
  do
    *--first = "0123456789abcdef"[value & 15];
  while (value >>= 4);
  *--first = 'x';
  *--first = '0';
  Put({first, static_cast<std::size_t>(std::end(digits) - first)});
}

// "vexxed+0x1234": the place in the file of the program, which stays the same wherever the system puts it in memory
void PutPlace(std::uintptr_t address) {
  const char* path = nullptr;
  const char* symbol = nullptr;
  std::uintptr_t base = 0;
#if defined(_WIN32)
  char name[MAX_PATH] = {};
  HMODULE module = nullptr;
  if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         reinterpret_cast<const char*>(address), &module) &&
      GetModuleFileNameA(module, name, MAX_PATH - 1) != 0) {
    path = name;
    base = reinterpret_cast<std::uintptr_t>(module);
  }
#else
  Dl_info info{};
  if (dladdr(reinterpret_cast<const void*>(address), &info) != 0) {
    path = info.dli_fname;
    symbol = info.dli_sname;
    base = reinterpret_cast<std::uintptr_t>(info.dli_fbase);
  }
#endif
  Put("  ");
  if (path) {
    const std::string_view whole(path);
    Put(whole.substr(whole.find_last_of("/\\") + 1)); // the folders may hold the name of the player
    Put("+");
  }
  PutHex(address - base);
  if (symbol) {
    Put("  ");
    Put(symbol);
  }
  Put("\n");
}

// False: another thread is already writing a report.
bool Begin(std::string_view reason) {
  if (reportFile < 0 || isReported.exchange(true))
    return false;
  // The threads of LogFile still write the last lines that were printed.
#if defined(_WIN32)
  Sleep(100);
#else
  const timespec moment{0, 100'000'000};
  nanosleep(&moment, nullptr);
#endif
  Put("\n");
  Put(CrashReport::kMark);
  Put("\nReason: ");
  Put(reason);
  Put("\n");
  return true;
}

// Nobody catches this exception. The reason goes to stderr, and so into the log; abort() then makes the report.
[[noreturn]] void Terminate() {
  if (const std::exception_ptr thrown = std::current_exception()) {
    try {
      std::rethrow_exception(thrown);
    } catch (const std::exception& error) {
      std::fprintf(stderr, "ERROR: Nobody catches this exception: %s\n", error.what());
    } catch (...) {
      std::fprintf(stderr, "ERROR: Nobody catches an exception of an unknown kind\n");
    }
    std::fflush(stderr);
  }
  std::abort();
}

#if defined(_WIN32)

LPTOP_LEVEL_EXCEPTION_FILTER filterBefore = nullptr;
void (*abortBefore)(int) = SIG_DFL;

void PutCalls() {
  Put("Calls:\n");
  void* calls[kMostCalls];
  const int count = CaptureStackBackTrace(0, kMostCalls, calls, nullptr);
  for (int i = 0; i < count; ++i)
    PutPlace(reinterpret_cast<std::uintptr_t>(calls[i]));
}

std::string_view NameOf(DWORD code) {
  switch (code) {
  case EXCEPTION_ACCESS_VIOLATION: return "access violation (memory that is not there)";
  case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
  case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
  case EXCEPTION_INT_DIVIDE_BY_ZERO: return "division by zero";
  case 0xE06D7363: return "a C++ exception that nobody catches"; // the number that Visual C++ gives all of them
  default: return "exception";
  }
}

LONG WINAPI OnException(EXCEPTION_POINTERS* what) {
  const EXCEPTION_RECORD& record = *what->ExceptionRecord;
  if (Begin(NameOf(record.ExceptionCode))) {
    Put("Code: ");
    PutHex(record.ExceptionCode);
    if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2) {
      Put("\nMemory: ");
      PutHex(record.ExceptionInformation[1]);
    }
    Put("\nAt:\n");
    PutPlace(reinterpret_cast<std::uintptr_t>(record.ExceptionAddress));
    PutCalls();
  }
  return filterBefore ? filterBefore(what) : EXCEPTION_CONTINUE_SEARCH;
}

void OnAbort(int number) {
  if (Begin("abort"))
    PutCalls();
  std::signal(SIGABRT, abortBefore);
  if (abortBefore != SIG_DFL && abortBefore != SIG_IGN)
    abortBefore(number);
}

void Install() {
  ULONG reserve = 64 * 1024; // so that there is room to report a stack overflow
  SetThreadStackGuarantee(&reserve);
  filterBefore = SetUnhandledExceptionFilter(OnException);
  abortBefore = std::signal(SIGABRT, OnAbort);
}

void Remove() {
  SetUnhandledExceptionFilter(filterBefore);
  std::signal(SIGABRT, abortBefore);
}

#else

struct Signal {
  int number;
  std::string_view name;
  struct sigaction before;
};
Signal signals[] = {
    {SIGSEGV, "SIGSEGV (memory that is not there)", {}},
    {SIGBUS, "SIGBUS (memory that is not there)", {}},
    {SIGILL, "SIGILL (illegal instruction)", {}},
    {SIGFPE, "SIGFPE (impossible calculation)", {}},
    {SIGTRAP, "SIGTRAP (the program stopped itself)", {}},
    {SIGABRT, "SIGABRT (abort)", {}},
};
alignas(16) std::array<char, 128 * 1024> ownStack; // a handler has no room on a stack that has overflowed
stack_t stackBefore{};

std::uintptr_t PlaceOf(const void* context) {
  const auto* const state = static_cast<const ucontext_t*>(context);
#if defined(__APPLE__) && defined(__aarch64__)
  return static_cast<std::uintptr_t>(__darwin_arm_thread_state64_get_pc(state->uc_mcontext->__ss));
#elif defined(__APPLE__) && defined(__x86_64__)
  return static_cast<std::uintptr_t>(state->uc_mcontext->__ss.__rip);
#elif defined(__linux__) && defined(__aarch64__)
  return static_cast<std::uintptr_t>(state->uc_mcontext.pc);
#elif defined(__linux__) && defined(__x86_64__)
  return static_cast<std::uintptr_t>(state->uc_mcontext.gregs[REG_RIP]);
#else
  (void)state;
  return 0;
#endif
}

struct Calls {
  std::uintptr_t last = 0;
  int shown = 0, all = 0;
  bool isRepeated = false;
};

// A function that calls itself without end is shown once, so that the one that began it still fits.
_Unwind_Reason_Code PutCall(_Unwind_Context* context, void* data) {
  Calls& calls = *static_cast<Calls*>(data);
  const std::uintptr_t address = _Unwind_GetIP(context);
  if (address != 0 && address != calls.last) {
    PutPlace(address);
    ++calls.shown;
    calls.isRepeated = false;
  } else if (address != 0 && !calls.isRepeated) {
    Put("  ... again and again\n");
    calls.isRepeated = true;
  }
  calls.last = address;
  return calls.shown < kMostCalls && ++calls.all < 500'000 ? _URC_NO_REASON : _URC_END_OF_STACK;
}

void OnSignal(int number, siginfo_t* info, void* context) {
  // First, so that a second crash in here ends the program.
  std::string_view name = "signal";
  for (const Signal& one : signals) {
    sigaction(one.number, &one.before, nullptr);
    if (one.number == number)
      name = one.name;
  }
  if (Begin(name)) {
    // If the report hangs, the system ends the program after this.
    std::signal(SIGALRM, SIG_DFL);
    alarm(5);
    if (number == SIGSEGV || number == SIGBUS) {
      Put("Memory: ");
      PutHex(reinterpret_cast<std::uintptr_t>(info->si_addr));
      Put("\n");
    }
    if (const std::uintptr_t place = PlaceOf(context)) {
      Put("At:\n");
      PutPlace(place);
    }
    Put("Calls:\n");
    Calls calls;
    _Unwind_Backtrace(PutCall, &calls);
    alarm(0);
  }
  raise(number); // comes when this returns, for whoever handled it before
}

void Install() {
  stack_t own{};
  own.ss_sp = ownStack.data();
  own.ss_size = ownStack.size();
  sigaltstack(&own, &stackBefore);
  struct sigaction action{};
  action.sa_sigaction = OnSignal;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigemptyset(&action.sa_mask);
  for (Signal& one : signals)
    sigaction(one.number, &action, &one.before);
}

void Remove() {
  for (const Signal& one : signals)
    sigaction(one.number, &one.before, nullptr);
  sigaltstack(&stackBefore, nullptr);
}

#endif

} // namespace

CrashReport::CrashReport(int file) {
  reportFile = file;
  isReported = false;
  Install();
  terminateBefore = std::set_terminate(Terminate);
}

CrashReport::~CrashReport() {
  std::set_terminate(terminateBefore);
  Remove();
  reportFile = -1;
}

std::string CrashReport::System() {
#if defined(_WIN32)
#if defined(_M_ARM64)
  return "Windows arm64";
#else
  return "Windows x64";
#endif
#else
  utsname system{};
  uname(&system);
  return std::string(system.sysname) + " " + system.release + " " + system.machine;
#endif
}

} // namespace vexxed
