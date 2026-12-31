#include "app/platform.hpp"

#include <SDL3/SDL_events.h>

#include <utility>

#if defined(__ANDROID__)
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_system.h>
#include <android/log.h>
#include <jni.h>
#include <unistd.h>

#include <cstdio>
#include <optional>
#include <thread>
#endif

namespace vexxed {

#if defined(__ANDROID__)
void PreparePlatform() {
  SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1"); // otherwise Back closes the app, and the game does not see it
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

GraphicsSettings UsualGraphics() {
  // Careful, as phones differ a lot, and get hot.
  GraphicsSettings out;
  SetQuality(out, 1); // low
  out.mostFrames = 60;
  out.isFullscreen = true;
  return out;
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

void SetBackAtOnce(bool isAtOnce) {
  static std::optional<bool> last;
  if (last == isAtOnce)
    return;
  auto* const env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  const auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (!env || !activity)
    return;
  last = isAtOnce;
  const jclass kind = env->GetObjectClass(activity);
  if (const jmethodID set = env->GetMethodID(kind, "setBackAtOnce", "(Z)V"))
    env->CallVoidMethod(activity, set, static_cast<jboolean>(isAtOnce));
  env->ExceptionClear();
  env->DeleteLocalRef(kind);
  env->DeleteLocalRef(activity);
}
#else
void PreparePlatform() {}
GraphicsSettings UsualGraphics() { return {}; }
std::string NameOfChosenFile(const std::string&) { return {}; }
void SetBackAtOnce(bool) {}
#endif

static bool SDLCALL Watch(void* leave, SDL_Event* event) {
  if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND)
    (*static_cast<std::function<void()>*>(leave))();
  return true;
}

BackgroundWatch::BackgroundWatch(std::function<void()> leave) : m_leave(std::move(leave)) { SDL_AddEventWatch(Watch, &m_leave); }
BackgroundWatch::~BackgroundWatch() { SDL_RemoveEventWatch(Watch, &m_leave); }

} // namespace vexxed
