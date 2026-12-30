#include "app/platform.hpp"

#if defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#include <android/log.h>
#include <jni.h>
#include <unistd.h>

#include <cstdio>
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

std::string NameOfChosenFile(const std::string& path) {
  std::string name;
  auto* const env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  const auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (!env || !activity)
    return name;
  const jclass kind = env->GetObjectClass(activity);
  const jstring uri = env->NewStringUTF(path.c_str());
  if (const jmethodID ask = env->GetMethodID(kind, "nameOfFile", "(Ljava/lang/String;)Ljava/lang/String;"); ask && uri)
    if (const auto answer = static_cast<jstring>(env->CallObjectMethod(activity, ask, uri))) {
      if (const char* const text = env->GetStringUTFChars(answer, nullptr)) {
        name = text;
        env->ReleaseStringUTFChars(answer, text);
      }
      env->DeleteLocalRef(answer);
    }
  env->ExceptionClear();
  env->DeleteLocalRef(uri);
  env->DeleteLocalRef(kind);
  env->DeleteLocalRef(activity);
  return name;
}
#else
void PreparePlatform() {}
std::string NameOfChosenFile(const std::string&) { return {}; }
#endif

} // namespace vexxed
