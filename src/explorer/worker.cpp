#include "worker.hpp"

#include "files/game_disc.hpp"

#include <exception>
#include <memory>
#include <utility>

namespace vexxed::explorer {

Worker::Worker() : m_thread(&Worker::Run, this) {}

Worker::~Worker() {
  {
    const std::lock_guard lock(m_mutex);
    m_quit = true;
    m_stop.request_stop();
  }
  m_ready.notify_one();
  m_thread.join();
}

void Worker::Open(std::string path) { Request(std::move(path), false); }
void Worker::LoadPreview(std::string name) { Request(std::move(name), true); }

void Worker::Request(std::string path, bool preview) {
  {
    const std::lock_guard lock(m_mutex);
    m_stop.request_stop();
    m_stop = std::stop_source{};
    m_result.reset();
    m_loaded.reset();
    m_preview = preview;
    m_path = std::move(path);
  }
  m_ready.notify_one();
}

void Worker::Cancel() {
  const std::lock_guard lock(m_mutex);
  m_stop.request_stop();
  m_result.reset();
  m_loaded.reset();
  m_path.clear();
}

std::optional<OpenResult> Worker::Take() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_result, std::nullopt);
}

std::optional<Preview> Worker::TakePreview() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_loaded, std::nullopt);
}

void Worker::Run() {
  std::unique_ptr<GameDisc> disc;
  std::optional<GameFiles> files; // release before disc, also when changing discs
  for (;;) {
    OpenResult result;
    bool preview;
    std::stop_token stop;
    {
      std::unique_lock lock(m_mutex);
      m_ready.wait(lock, [&] { return m_quit || !m_path.empty(); });
      if (m_quit)
        return;
      result.path = std::exchange(m_path, {});
      stop = m_stop.get_token();
      preview = m_preview;
    }
    if (preview) {
      Preview loaded;
      try {
        if (files)
          loaded = Preview::Read(*files, result.path, stop);
        else
          loaded.error = "Open a disc first.";
      } catch (const std::exception& e) {
        loaded.error = std::string("Could not load the model: ") + e.what();
      }
      const std::lock_guard lock(m_mutex);
      if (!stop.stop_requested())
        m_loaded.emplace(std::move(loaded));
      continue;
    }
    files.reset();
    disc.reset();
    try {
      disc = GameDisc::Open(result.path, result.error);
      if (disc && !stop.stop_requested()) {
        if (auto archive = disc->OpenArchive(result.error)) {
          result.description = disc->Description();
          files.emplace(std::move(*archive));
          result.catalog = Catalog::Read(*files, stop);
        }
      }
    } catch (const std::exception& e) {
      result.error = std::string("Could not load the disc: ") + e.what();
    }
    if (!result.error.empty() || stop.stop_requested()) {
      files.reset();
      disc.reset();
    }
    const std::lock_guard lock(m_mutex);
    if (!stop.stop_requested())
      m_result.emplace(std::move(result));
  }
}

} // namespace vexxed::explorer
