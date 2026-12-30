#include "app/platform.hpp"

#if defined(__ANDROID__)
#include <android/log.h>
#include <unistd.h>

#include <cstdio>
#include <string>
#include <thread>
#endif

namespace vexxed {

#if defined(__ANDROID__)
void PreparePlatform() {
  static bool isDone = false; // Android may run the program again in the same process
  int ends[2];
  if (isDone || pipe(ends) != 0)
    return;
  isDone = true;
  std::setvbuf(stdout, nullptr, _IOLBF, BUFSIZ);
  std::setvbuf(stderr, nullptr, _IOLBF, BUFSIZ);
  dup2(ends[1], STDOUT_FILENO);
  dup2(ends[1], STDERR_FILENO);
  close(ends[1]);
  // It runs until the process ends.
  std::thread([from = ends[0]] {
    std::string line;
    char part[512];
    for (ssize_t n; (n = read(from, part, sizeof(part))) > 0;)
      for (ssize_t i = 0; i < n; ++i)
        if (part[i] != '\n') {
          line += part[i];
        } else {
          __android_log_write(ANDROID_LOG_INFO, "Vexxed", line.c_str());
          line.clear();
        }
  }).detach();
}
#else
void PreparePlatform() {}
#endif

} // namespace vexxed
