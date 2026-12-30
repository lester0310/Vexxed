// Reads a file at any place, from any thread. SDL opens it, so on Android it can also be what the player has chosen in the picker of the
// system: that has no path, but a name such as content://...
#pragma once

#include <SDL3/SDL_iostream.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace vexxed {

class FileStream {
public:
  // `name` in UTF-8. Null if the file cannot be opened, or cannot be read from any place.
  static std::unique_ptr<FileStream> Open(const std::string& name) {
    std::unique_ptr<FileStream> file(new FileStream(SDL_IOFromFile(name.c_str(), "rb")));
    if (!file->m_stream || (file->m_size = SDL_GetIOSize(file->m_stream.get())) < 0)
      return nullptr;
    return file;
  }

  std::uint64_t Size() const { return static_cast<std::uint64_t>(m_size); }

  // Less than `size` only at the end of the file, or after an error
  std::size_t ReadSome(std::uint64_t offset, void* out, std::size_t size) {
    const std::lock_guard lock(m_mutex);
    if (offset > Size() || SDL_SeekIO(m_stream.get(), static_cast<Sint64>(offset), SDL_IO_SEEK_SET) < 0)
      return 0;
    std::size_t done = 0;
    while (done < size) {
      const std::size_t part = SDL_ReadIO(m_stream.get(), static_cast<char*>(out) + done, size - done);
      if (part == 0)
        break;
      done += part;
    }
    return done;
  }
  bool Read(std::uint64_t offset, void* out, std::size_t size) { return ReadSome(offset, out, size) == size; }

private:
  struct Close {
    void operator()(SDL_IOStream* stream) const { SDL_CloseIO(stream); }
  };
  explicit FileStream(SDL_IOStream* stream) : m_stream(stream) {}

  std::unique_ptr<SDL_IOStream, Close> m_stream;
  Sint64 m_size = 0;
  std::mutex m_mutex;
};

} // namespace vexxed
