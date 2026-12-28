// One owner for the disc and the archives. Only completed catalogs, previews, clips and exports cross to the UI.
#pragma once

#include "browser.hpp"
#include "preview.hpp"
#include "tools/catalog.hpp"

#include <condition_variable>
#include <cstddef>
#include <filesystem>
#include <mutex>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace vexxed::explorer {

struct OpenResult {
  std::string path, description, error;
  DiscMetadata metadata;
  Catalog catalog;
};

struct ExportItem {
  std::string item;
  std::string label;
  std::string outputPath;
  std::set<std::string> animations;
};

struct ExportProgress {
  std::string stage;
  std::size_t done = 0, total = 0;
  std::size_t itemIndex = 0, itemCount = 0;
};

struct ExportResult {
  std::string item, path, error;
  std::size_t succeeded = 0, failed = 0, total = 0;
  bool cancelled = false;
  std::vector<std::string> warnings, info;
};

struct ImportResult {
  std::string item, path, error; // `path`: the file in the folder of the mod
  GlbReport report;
};

class Worker {
public:
  Worker();
  ~Worker();
  void Open(std::string path);
  // `glb`: a file to show in place of the model, or empty.
  void LoadPreview(std::string name, std::filesystem::path glb = {});
  void LoadClip(std::string model, std::string animation, ExpressionNames expressions);
  void Export(std::string item, std::set<std::string> animations, std::string outputPath);
  void ExportBatch(std::vector<ExportItem> items, std::string destinationFolder);
  // Checks a .glb file and copies it into the folder of a mod, where it takes the place of a model.
  void Import(std::string item, std::filesystem::path source, std::filesystem::path mod);
  void Cancel();
  void CancelExport();
  std::optional<OpenResult> Take();
  std::optional<Preview> TakePreview();
  std::optional<Clip> TakeClip();
  std::optional<ExportResult> TakeExport();
  std::optional<ImportResult> TakeImport();
  ExportProgress Progress();

private:
  enum class Job { None, Open, Export, Import, Preview, Clip };
  struct PreviewRequest {
    std::string name;
    std::filesystem::path glb;
  };
  struct ImportRequest {
    std::string item;
    std::filesystem::path source, mod;
  };
  struct ClipRequest {
    std::string model, animation;
    ExpressionNames expressions;
  };
  struct ExportRequest {
    std::vector<ExportItem> items;
    std::string destination;
  };

  void Run();

  std::mutex m_mutex;
  std::condition_variable m_ready;
  bool m_quit = false;
  Job m_running = Job::None;
  std::stop_source m_stop;
  std::optional<std::string> m_openReq;
  std::optional<ExportRequest> m_exportReq;
  std::optional<ImportRequest> m_importReq;
  std::optional<PreviewRequest> m_previewReq;
  std::optional<ClipRequest> m_clipReq;
  std::optional<OpenResult> m_result;
  std::optional<Preview> m_loaded;
  std::optional<Clip> m_clip;
  std::optional<ExportResult> m_exported;
  std::optional<ImportResult> m_imported;
  ExportProgress m_progress;
  std::thread m_thread;
};

} // namespace vexxed::explorer
