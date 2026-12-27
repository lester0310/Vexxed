// One owner for the disc and the archives. Only completed catalogs cross to the UI.
#pragma once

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
  void Cancel();
  std::optional<OpenResult> Take();

private:
  void Run();

  std::mutex m_mutex;
  std::condition_variable m_ready;
  bool m_quit = false;
  std::string m_path;
  std::stop_source m_stop;
  std::optional<OpenResult> m_result;
  std::thread m_thread;
};

} // namespace vexxed::explorer
