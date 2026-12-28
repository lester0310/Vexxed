#pragma once

#include "browser.hpp"
#include "playback.hpp"
#include "settings.hpp"
#include "worker.hpp"

#include <SDL3/SDL_video.h>

#include <filesystem>
#include <future>
#include <set>
#include <string>
#include <vector>


namespace vexxed::explorer {

struct Choice {
  std::string path, error;
};
// Gives the answer of a file dialog to the std::promise<Choice> in `context`, and deletes that.
void SDLCALL Chosen(void* context, const char* const* paths, int filter);

class Window {
public:
  Window(SDL_Window* window, ExplorerSettings settings = {}, std::filesystem::path settingsPath = {});
  void Open(std::string path);
  // Opens a disc, or imports a .glb file for the selected model.
  void Drop(const std::string& path);
  void Draw();
  void SaveWindowSize(int width, int height);

private:
  void Pick(bool folder);
  void PickExport();
  void PickBatchExport();
  void PickImport();
  void UpdateImport();
  void Import(const std::string& path);
  void RemoveImport();
  void FindImport();
  void ShowImport(bool show);
  float ImportDetails(float y);
  void SaveSettings();
  void Update();
  void Header();
  void MetadataPopup();
  void Start(float height);
  void Footer(float y);
  void Filter();
  void Categories();
  void Viewport(float height);
  void PlaybackBar(float w, float y);
  void UpdatePreview();
  void PlayClip(const std::string& animation);
  void StopClip();
  void ResetExportClips();
  void Results(float height);
  void Details(float height);
  void Log();

  SDL_Window* m_window;
  ExplorerSettings m_settings;
  std::filesystem::path m_settingsPath;
  Worker m_worker;
  std::future<Choice> m_picker;
  std::future<Choice> m_exportPicker;
  std::future<Choice> m_batchPicker;
  std::future<Choice> m_importPicker;
  std::string m_pendingExportItem, m_pendingImportItem;
  std::set<std::string> m_pendingExportClips;
  std::vector<std::size_t> m_pendingBatchIndices;
  std::optional<OpenResult> m_disc;
  std::string m_loading, m_error;
  std::vector<std::string> m_log;
  std::size_t m_levels = 0, m_unreadable = 0;
  Browser m_browser;
  char m_query[256]{};
  bool m_focusSearch = false, m_resetList = false, m_resetDetails = false;
  std::optional<std::size_t> m_requested;
  std::optional<Preview> m_preview;
  std::optional<Framing> m_frame;
  Orbit m_camera;
  Vector m_background{0.14f, 0.18f, 0.24f};
  bool m_textured = true, m_wire = false, m_bones = false;
  bool m_texturesOpen = true, m_clipsOpen = true, m_otherOpen = false;

  // Animation playback state for the currently previewed character.
  std::string m_loadingClip, m_clipError;
  Playback m_playback;

  // GLB export selection and status.
  std::optional<std::size_t> m_exportItemIndex;
  std::set<std::string> m_exportClips;
  std::string m_exportingPath, m_exportStatus, m_exportError;

  // The player's own models, in the folder that the game reads. `m_import`: the file for the selected model, empty without one.
  std::filesystem::path m_mods, m_import;
  std::string m_importProblem; // why the game does not show it
  std::string m_importing;     // the model that gets a new file now
  bool m_showImport = true;
  bool m_reload = false, m_keepCamera = false; // the same model again, because its file has changed
};

} // namespace vexxed::explorer
