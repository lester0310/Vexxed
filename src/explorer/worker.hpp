// One owner for the disc and the archives. Only completed catalogs and previews cross to the UI.
#pragma once

#include "preview.hpp"
#include "tools/catalog.hpp"

#include <condition_variable>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

namespace vexxed::explorer {

struct OpenResult {
  std::string path, description, error;
  Catalog catalog;
};

class Worker {
public:
  Worker();
  ~Worker();
  void Open(std::string path);
  void LoadPreview(std::string name);
  void Cancel();
  std::optional<OpenResult> Take();
  std::optional<Preview> TakePreview();

private:
  void Run();
  void Request(std::string path, bool preview);

  std::mutex m_mutex;
  std::condition_variable m_ready;
  bool m_quit = false;
  bool m_preview = false;
  std::string m_path;
  std::optional<Preview> m_loaded;
  std::stop_source m_stop;
  std::optional<OpenResult> m_result;
  std::thread m_thread;
};

} // namespace vexxed::explorer
