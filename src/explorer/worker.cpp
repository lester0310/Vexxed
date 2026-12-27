#include "worker.hpp"

#include "files/game_disc.hpp"
#include "tools/save_gltf.hpp"

#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <utility>

namespace vexxed::explorer {
namespace {

std::filesystem::path Utf8Path(const std::string& path) {
  const auto* begin = reinterpret_cast<const char8_t*>(path.data());
  return std::filesystem::path(begin, begin + path.size());
}

std::string WriteFileAtomically(const std::string& path, const std::vector<std::uint8_t>& bytes) {
  namespace fs = std::filesystem;
  const fs::path target = Utf8Path(path);
  const fs::path temp = Utf8Path(path + ".tmp");
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out)
      return "Could not create " + path;
    if (!bytes.empty())
      out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    out.flush();
    if (!out) {
      std::error_code ignored;
      fs::remove(temp, ignored);
      return "Could not write " + path;
    }
  }
  std::error_code ec;
  fs::rename(temp, target, ec);
  if (ec) {
    // On Windows rename fails if the destination exists; retry after removing target.
    std::error_code removeErr;
    fs::remove(target, removeErr);
    ec.clear();
    fs::rename(temp, target, ec);
    if (ec) {
      std::error_code ignored;
      fs::remove(temp, ignored);
      return "Could not save " + path + ": " + ec.message();
    }
  }
  return {};
}

} // namespace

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

void Worker::Open(std::string path) {
  {
    const std::lock_guard lock(m_mutex);
    m_stop.request_stop();
    m_openReq = std::move(path);
    m_exportReq.reset();
    m_previewReq.reset();
    m_clipReq.reset();
    m_result.reset();
    m_loaded.reset();
    m_clip.reset();
    m_exported.reset();
    m_progress = {};
  }
  m_ready.notify_one();
}

void Worker::LoadPreview(std::string name) {
  {
    const std::lock_guard lock(m_mutex);
    if (m_running == Job::Preview || m_running == Job::Clip)
      m_stop.request_stop();
    m_previewReq = std::move(name);
    m_clipReq.reset();
    m_loaded.reset();
    m_clip.reset();
  }
  m_ready.notify_one();
}

void Worker::LoadClip(std::string model, std::string animation, ExpressionNames expressions) {
  {
    const std::lock_guard lock(m_mutex);
    if (m_running == Job::Clip)
      m_stop.request_stop();
    m_clipReq = ClipRequest{std::move(model), std::move(animation), std::move(expressions)};
    m_clip.reset();
  }
  m_ready.notify_one();
}

void Worker::Export(std::string item, std::set<std::string> animations, std::string outputPath) {
  {
    const std::lock_guard lock(m_mutex);
    if (m_running == Job::Preview || m_running == Job::Clip)
      m_stop.request_stop();
    m_exportReq = ExportRequest{std::move(item), std::move(outputPath), std::move(animations)};
    m_exported.reset();
    m_progress = {"Starting export", 0, 1};
  }
  m_ready.notify_one();
}

void Worker::Cancel() {
  const std::lock_guard lock(m_mutex);
  if (m_running == Job::Open || m_running == Job::Preview || m_running == Job::Clip)
    m_stop.request_stop();
  m_openReq.reset();
  m_previewReq.reset();
  m_clipReq.reset();
  m_result.reset();
  m_loaded.reset();
  m_clip.reset();
}

void Worker::CancelExport() {
  const std::lock_guard lock(m_mutex);
  if (m_running == Job::Export)
    m_stop.request_stop();
  m_exportReq.reset();
}

std::optional<OpenResult> Worker::Take() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_result, std::nullopt);
}

std::optional<Preview> Worker::TakePreview() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_loaded, std::nullopt);
}

std::optional<Clip> Worker::TakeClip() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_clip, std::nullopt);
}

std::optional<ExportResult> Worker::TakeExport() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_exported, std::nullopt);
}

ExportProgress Worker::Progress() {
  const std::lock_guard lock(m_mutex);
  return m_progress;
}

void Worker::Run() {
  std::unique_ptr<GameDisc> disc;
  std::optional<GameFiles> files; // release before disc, also when changing discs
  std::string cachedModel;
  std::optional<ExpressionTargets> cachedTargets;

  for (;;) {
    Job job = Job::None;
    std::string openPath, previewName;
    ClipRequest clipReq;
    ExportRequest exportReq;
    std::stop_token stop;
    {
      std::unique_lock lock(m_mutex);
      m_running = Job::None;
      m_ready.wait(lock, [&] { return m_quit || m_openReq || m_exportReq || m_previewReq || m_clipReq; });
      if (m_quit)
        return;
      m_stop = std::stop_source{};
      stop = m_stop.get_token();
      if (m_openReq) {
        job = Job::Open;
        openPath = std::exchange(m_openReq, std::nullopt).value();
      } else if (m_exportReq) {
        job = Job::Export;
        exportReq = std::exchange(m_exportReq, std::nullopt).value();
      } else if (m_previewReq) {
        job = Job::Preview;
        previewName = std::exchange(m_previewReq, std::nullopt).value();
      } else if (m_clipReq) {
        job = Job::Clip;
        clipReq = std::exchange(m_clipReq, std::nullopt).value();
      }
      m_running = job;
    }

    if (job == Job::Open) {
      files.reset();
      disc.reset();
      cachedModel.clear();
      cachedTargets.reset();
      OpenResult result{openPath, {}, {}, {}};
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
      if (!stop.stop_requested() && !m_openReq)
        m_result.emplace(std::move(result));
      continue;
    }

    if (job == Job::Preview) {
      Preview loaded;
      try {
        if (files)
          loaded = Preview::Read(*files, previewName, stop);
        else
          loaded.error = "Open a disc first.";
      } catch (const std::exception& e) {
        loaded.error = std::string("Could not load the model: ") + e.what();
      }
      if (!stop.stop_requested()) {
        cachedModel = previewName;
        cachedTargets = loaded.targets;
      }
      const std::lock_guard lock(m_mutex);
      if (!stop.stop_requested() && !m_previewReq && !m_openReq)
        m_loaded.emplace(std::move(loaded));
      continue;
    }

    if (job == Job::Clip) {
      Clip loaded{clipReq.model, clipReq.animation, {}, {}, std::nullopt, {}};
      try {
        if (files) {
          const ExpressionTargets* targets = (cachedModel == clipReq.model && cachedTargets) ? &*cachedTargets : nullptr;
          loaded = Clip::Read(*files, clipReq.model, clipReq.animation, targets, clipReq.expressions, stop);
        } else {
          loaded.error = "Open a disc first.";
        }
      } catch (const std::exception& e) {
        loaded.error = std::string("Could not load the animation: ") + e.what();
      }
      const std::lock_guard lock(m_mutex);
      if (!stop.stop_requested() && !m_clipReq && !m_previewReq && !m_openReq)
        m_clip.emplace(std::move(loaded));
      continue;
    }

    if (job == Job::Export) {
      ExportResult out{exportReq.item, exportReq.outputPath, {}, false, {}, {}};
      try {
        if (!files) {
          out.error = "Open a disc first.";
        } else {
          GltfCallbacks callbacks;
          callbacks.progress = [&](const char* stage, std::size_t done, std::size_t total) {
            if (stop.stop_requested())
              return false;
            const std::lock_guard lock(m_mutex);
            m_progress = {stage ? stage : "", done, total};
            return true;
          };
          callbacks.warning = [&](const std::string& message) { out.warnings.push_back(message); };
          callbacks.info = [&](const std::string& message) { out.info.push_back(message); };
          auto built = ExportGltf(*files, exportReq.item, exportReq.animations, callbacks);
          out.cancelled = built.cancelled || stop.stop_requested();
          out.error = std::move(built.error);
          if (!out.cancelled && out.error.empty()) {
            {
              const std::lock_guard lock(m_mutex);
              m_progress = {"Saving file", 1, 1};
            }
            out.error = WriteFileAtomically(exportReq.outputPath, built.bytes);
          }
        }
      } catch (const std::exception& e) {
        out.error = std::string("Export failed: ") + e.what();
      }
      const std::lock_guard lock(m_mutex);
      m_progress = {};
      if (!m_openReq)
        m_exported.emplace(std::move(out));
    }
  }
}

} // namespace vexxed::explorer
