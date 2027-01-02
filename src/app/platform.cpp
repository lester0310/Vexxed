#include "app/platform.hpp"

#include "files/mods.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_stdinc.h>

#include <cstdio>
#include <string_view>
#include <utility>

#if defined(__ANDROID__)
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_system.h>
#include <android/log.h>
#include <jni.h>
#include <unistd.h>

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

std::string ReadWebPage(const std::string& address) {
  std::string page;
  auto* const env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv()); // it also tells Java about this thread
  const auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (!env || !activity)
    return page;
  const jclass kind = env->GetObjectClass(activity);
  const jstring from = env->NewStringUTF(address.c_str());
  if (const jmethodID ask = env->GetMethodID(kind, "readWebPage", "(Ljava/lang/String;)[B"); ask && from)
    if (const auto answer = static_cast<jbyteArray>(env->CallObjectMethod(activity, ask, from)); answer && !env->ExceptionCheck()) {
      page.resize(static_cast<std::size_t>(env->GetArrayLength(answer)));
      env->GetByteArrayRegion(answer, 0, static_cast<jsize>(page.size()), reinterpret_cast<jbyte*>(page.data()));
      env->DeleteLocalRef(answer);
    }
  env->ExceptionClear();
  env->DeleteLocalRef(from);
  env->DeleteLocalRef(kind);
  env->DeleteLocalRef(activity);
  return page;
}

void OpenFolder(const std::filesystem::path&) {}

bool ShareText(const std::string& name, const std::string& text) {
  auto* const env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  const auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (!env || !activity)
    return false;
  bool isDone = false;
  const jclass kind = env->GetObjectClass(activity);
  const jstring file = env->NewStringUTF(name.c_str());
  const jbyteArray bytes = env->NewByteArray(static_cast<jsize>(text.size())); // not a string: logs can have any letters
  if (const jmethodID share = env->GetMethodID(kind, "shareText", "(Ljava/lang/String;[B)Z"); share && file && bytes) {
    env->SetByteArrayRegion(bytes, 0, static_cast<jsize>(text.size()), reinterpret_cast<const jbyte*>(text.data()));
    isDone = env->CallBooleanMethod(activity, share, file, bytes) == JNI_TRUE && !env->ExceptionCheck();
  }
  env->ExceptionClear();
  env->DeleteLocalRef(bytes);
  env->DeleteLocalRef(file);
  env->DeleteLocalRef(kind);
  env->DeleteLocalRef(activity);
  return isDone;
}
#else
// With the program curl, which is part of Windows, macOS and nearly every Linux. So Vexxed needs no library for it.
std::string ReadWebPage(const std::string& address) {
  std::string page, program = "curl";
#if defined(_WIN32)
  if (const char* const windows = SDL_getenv("SystemRoot"))
    program = std::string(windows) + "\\System32\\curl.exe";
#elif defined(__APPLE__)
  program = "/usr/bin/curl";
#endif
  const char* const arguments[] = {program.c_str(), "--silent", "--fail", "--location", "--proto", "=https", "--max-time", "10", "--max-filesize", "4000000",
                                   "--user-agent", "Vexxed", address.c_str(), nullptr};
  SDL_Environment* const environment = SDL_CreateEnvironment(true);
  if (!environment)
    return page;
  SDL_UnsetEnvironmentVariable(environment, "LD_LIBRARY_PATH"); // that of the AppImage is for Vexxed only
  const SDL_PropertiesID wanted = SDL_CreateProperties();
  SDL_SetPointerProperty(wanted, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char**>(arguments));
  SDL_SetPointerProperty(wanted, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, environment);
  SDL_SetNumberProperty(wanted, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
  SDL_SetNumberProperty(wanted, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
  SDL_SetNumberProperty(wanted, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
  SDL_SetBooleanProperty(wanted, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true); // or else Windows shows an empty window
  if (SDL_Process* const process = SDL_CreateProcessWithProperties(wanted)) {
    std::size_t size = 0;
    if (void* const data = SDL_ReadProcess(process, &size, nullptr)) {
      page.assign(static_cast<const char*>(data), size);
      SDL_free(data);
    }
    SDL_DestroyProcess(process);
  }
  SDL_DestroyProperties(wanted);
  SDL_DestroyEnvironment(environment);
  return page;
}

void OpenFolder(const std::filesystem::path& folder) {
  std::string path = PathToText(folder), address = "file://";
  for (char& c : path)
    if (c == '\\')
      c = '/';
  if (!path.starts_with('/'))
    address += '/'; // C:/...
  for (const char c : path) {
    constexpr std::string_view kSimple = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.~/:";
    char code[4];
    std::snprintf(code, sizeof(code), "%%%02X", static_cast<unsigned>(static_cast<unsigned char>(c)));
    address += kSimple.find(c) != std::string_view::npos ? std::string(1, c) : code;
  }
  if (!SDL_OpenURL(address.c_str()))
    std::fprintf(stderr, "WARNING: The folder cannot be opened: %s\n", SDL_GetError());
}

bool ShareText(const std::string&, const std::string&) { return false; }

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
