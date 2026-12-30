#include "window.hpp"

#include "style.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <utility>

namespace vexxed::explorer {
namespace {

void Hint(const char* text) {
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
    ImGui::SetTooltip("%s", text);
}

std::string DefaultUserFolder() {
  if (const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS); docs && *docs)
    return docs;
  if (const char* home = SDL_GetUserFolder(SDL_FOLDER_HOME); home && *home)
    return home;
#if defined(_WIN32)
  if (const char* profile = std::getenv("USERPROFILE"); profile && *profile)
    return profile;
#else
  if (const char* home = std::getenv("HOME"); home && *home)
    return home;
#endif
  return {};
}

enum class Existing { Cancel, Skip, Replace };

// Asks what to do with files that an export would replace. Closing the question cancels the export.
Existing AskAboutExisting(SDL_Window* window, const std::string& text, bool canSkip) {
  std::vector<SDL_MessageBoxButtonData> buttons = {
      {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, static_cast<int>(Existing::Cancel), "Cancel"},
      {0, static_cast<int>(Existing::Replace), "Replace"}};
  if (canSkip)
    buttons.insert(buttons.begin() + 1, {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, static_cast<int>(Existing::Skip), "Keep existing"});
  const SDL_MessageBoxData box{SDL_MESSAGEBOX_WARNING, window, "Replace files?", text.c_str(),
                               static_cast<int>(buttons.size()), buttons.data(), nullptr};
  int answer = 0;
  if (!SDL_ShowMessageBox(&box, &answer) || answer < 0)
    return Existing::Cancel;
  return static_cast<Existing>(answer);
}

} // namespace

void SDLCALL Chosen(void* context, const char* const* paths, int) {
  std::unique_ptr<std::promise<Choice>> promise(static_cast<std::promise<Choice>*>(context));
  promise->set_value({paths && paths[0] ? paths[0] : "", paths ? "" : SDL_GetError()});
}

Window::Window(SDL_Window* window, ExplorerSettings settings, std::filesystem::path settingsPath)
    : m_window(window), m_settings(std::move(settings)), m_settingsPath(std::move(settingsPath)) {
  if (char* folder = SDL_GetPrefPath("Vexxed", "Vexxed")) { // that of the game, see SaveFolder
    m_mods = Utf8Path(folder) / "mods";
    SDL_free(folder);
  }
}

void Window::SaveSettings() {
  if (!m_settingsPath.empty())
    m_settings.Save(m_settingsPath);
}

void Window::SaveWindowSize(int width, int height) {
  if (width >= 960 && height >= 600) {
    m_settings.windowWidth = width;
    m_settings.windowHeight = height;
    SaveSettings();
  }
}

void Window::Pick(bool folder) {
  if (m_picker.valid())
    return;
  auto choice = std::make_unique<std::promise<Choice>>();
  m_picker = choice->get_future();
  const auto startDir = ResolveFolder(m_settings.lastOpenFolder, DefaultUserFolder());
  const char* location = startDir.empty() ? nullptr : startDir.c_str();
  if (folder) {
    SDL_ShowOpenFolderDialog(Chosen, choice.release(), m_window, location, false);
  } else {
    // GameDisc checks the contents, including images without a familiar extension.
    SDL_ShowOpenFileDialog(Chosen, choice.release(), m_window, nullptr, 0, location, false);
  }
}

void Window::PickExport() {
  if (!m_disc || !m_browser.selected || m_exportPicker.valid() || m_batchPicker.valid() || !m_exportingPath.empty())
    return;
  const auto& item = m_disc->catalog.items[*m_browser.selected];
  if (!Browser::CanExport(item))
    return;
  m_exportStatus.clear();
  m_exportError.clear();
  m_pendingExportItem = item.name;
  m_pendingExportClips = item.bones ? m_exportClips : std::set<std::string>{};
  auto choice = std::make_unique<std::promise<Choice>>();
  m_exportPicker = choice->get_future();
  static const SDL_DialogFileFilter kFilter{"glTF Binary (*.glb)", "glb"};
  const std::string suggested =
      ResolveSavePath(m_settings.lastExportFolder, DefaultUserFolder(), DefaultExportName(item));
  SDL_ShowSaveFileDialog(Chosen, choice.release(), m_window, &kFilter, 1, suggested.c_str());
}

void Window::PickBatchExport() {
  if (!m_disc || m_exportPicker.valid() || m_batchPicker.valid() || !m_exportingPath.empty())
    return;
  auto indices = m_browser.MarkedItems(m_disc->catalog);
  if (indices.empty())
    return;
  m_exportStatus.clear();
  m_exportError.clear();
  m_pendingBatchIndices = std::move(indices);
  auto choice = std::make_unique<std::promise<Choice>>();
  m_batchPicker = choice->get_future();
  const auto startDir = ResolveFolder(m_settings.lastExportFolder, DefaultUserFolder());
  SDL_ShowOpenFolderDialog(Chosen, choice.release(), m_window, startDir.empty() ? nullptr : startDir.c_str(), false);
}

void Window::Open(std::string path) {
  if (path.empty())
    return;
  m_error.clear();
  m_loading = std::move(path);
  m_browser = {};
  m_query[0] = 0;
  m_focusSearch = false;
  m_frame.reset();
  m_preview.reset();
  m_requested.reset();
  StopClip();
  m_exportItemIndex.reset();
  m_exportClips.clear();
  m_exportingPath.clear();
  m_importing.clear();
  m_exportStatus.clear();
  m_exportError.clear();
  m_disc.reset();
  m_log.clear();
  if (m_window)
    SDL_SetWindowTitle(m_window, "Vexxplorer");
  m_worker.Open(m_loading);
}

void Window::Update() {
  using namespace std::chrono_literals;
  UpdateImport();
  if (m_picker.valid() && m_picker.wait_for(0s) == std::future_status::ready) {
    auto choice = m_picker.get();
    if (!choice.error.empty()) {
      m_error = std::move(choice.error);
      if (m_disc)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Vexxplorer", m_error.c_str(), m_window);
    } else {
      Open(std::move(choice.path));
    }
  }
  if (m_exportPicker.valid() && m_exportPicker.wait_for(0s) == std::future_status::ready) {
    auto choice = m_exportPicker.get();
    if (!choice.error.empty()) {
      m_exportError = std::move(choice.error);
    } else if (!choice.path.empty() && m_disc) {
      // The system asked about the name it returned, not about a name that gets its ending here.
      auto output = EnsureGlbExtension(choice.path);
      if (output != choice.path && FileExists(output) &&
          AskAboutExisting(m_window, FileName(output) + " already exists. Do you want to replace it?", false) != Existing::Replace)
        return;
      if (const auto parent = ParentFolderOf(output); !parent.empty()) {
        m_settings.lastExportFolder = parent;
        SaveSettings();
      }
      m_exportingPath = output;
      m_exportStatus.clear();
      m_exportError.clear();
      m_worker.Export(m_pendingExportItem, m_pendingExportClips, std::move(output));
    }
  }
  if (m_batchPicker.valid() && m_batchPicker.wait_for(0s) == std::future_status::ready) {
    auto choice = m_batchPicker.get();
    if (!choice.error.empty()) {
      m_exportError = std::move(choice.error);
    } else if (!choice.path.empty() && m_disc) {
      m_settings.lastExportFolder = choice.path;
      SaveSettings();
      const auto& catalog = m_disc->catalog;
      const auto plan = PlanBatchExport(catalog, m_pendingBatchIndices);
      std::vector<ExportItem> jobs;
      jobs.reserve(plan.size());
      for (const auto& entry : plan) {
        const auto& item = catalog.items[entry.index];
        std::set<std::string> clips;
        if (item.bones) {
          if (m_browser.selected && *m_browser.selected == entry.index) {
            clips = m_exportClips;
          } else {
            for (const auto clipIdx : catalog.AnimationsFor(item).preferred) {
              if (catalog.animations[clipIdx].error.empty())
                clips.insert(catalog.animations[clipIdx].name);
            }
          }
        }
        const auto outPath = PathToUtf8(Utf8Path(choice.path) / Utf8Path(entry.filename));
        jobs.push_back(ExportItem{item.name, item.label, outPath, std::move(clips)});
      }
      const auto exists = [](const ExportItem& job) { return FileExists(job.outputPath); };
      if (const auto count = static_cast<std::size_t>(std::count_if(jobs.begin(), jobs.end(), exists))) {
        const auto text = Count(count) + " of " + Count(jobs.size()) + (jobs.size() == 1 ? " file" : " files") + (count == 1 ? " already exists" : " already exist") +
                          " in the folder \"" + FileName(choice.path) + "\". Do you want to replace " + (count == 1 ? "it?" : "them?");
        const auto answer = AskAboutExisting(m_window, text, count < jobs.size());
        if (answer == Existing::Cancel)
          jobs.clear();
        else if (answer == Existing::Skip)
          std::erase_if(jobs, exists);
      }
      if (!jobs.empty()) {
        const auto destination = jobs.size() == 1 ? jobs.front().outputPath : choice.path;
        m_exportingPath = destination;
        m_exportStatus.clear();
        m_exportError.clear();
        m_worker.ExportBatch(std::move(jobs), destination);
      }
    }
  }
  if (auto exported = m_worker.TakeExport()) {
    m_exportingPath.clear();
    for (const auto& warning : exported->warnings) {
      if (std::find(m_log.begin(), m_log.end(), warning) == m_log.end())
        m_log.push_back(warning);
    }
    if (exported->cancelled) {
      m_exportStatus = exported->succeeded > 0
                           ? "Export cancelled (" + Count(exported->succeeded) + " saved)"
                           : "Export cancelled";
      m_exportError.clear();
    } else if (exported->total > 1) {
      if (exported->failed > 0 && exported->succeeded == 0) {
        m_exportError = "Export failed: " + exported->error;
        m_exportStatus.clear();
      } else if (exported->failed > 0) {
        m_exportStatus = "Exported " + Count(exported->succeeded) + " of " + Count(exported->total) + " (" +
                         Count(exported->failed) + " failed)";
        m_exportError.clear();
      } else {
        m_exportStatus = "Exported " + Count(exported->succeeded) + " files to " + FileName(exported->path);
        m_exportError.clear();
        m_browser.ClearMarked();
      }
    } else if (!exported->error.empty()) {
      m_exportError = std::move(exported->error);
      m_exportStatus.clear();
    } else {
      m_exportStatus = "Exported " + FileName(exported->path);
      m_exportError.clear();
    }
  }
  if (m_loading.empty())
    return;
  if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
    m_worker.Cancel();
    m_loading.clear();
    return;
  }
  auto result = m_worker.Take();
  if (!result)
    return;
  m_loading.clear();
  if (!result->error.empty()) {
    m_error = std::move(result->error);
    return;
  }
  m_disc = std::move(result);
  if (m_window) {
    const std::string title = "Vexxplorer — " + FileName(m_disc->path) + " [" + m_disc->metadata.badge + "]";
    SDL_SetWindowTitle(m_window, title.c_str());
  }
  m_settings.AddRecent(m_disc->path);
  SaveSettings();
  const auto& catalog = m_disc->catalog;
  m_log = catalog.warnings;
  m_levels = m_unreadable = 0;
  for (const auto& item : catalog.items) {
    if (item.name.ends_with(".atr")) {
      ++m_levels;
      m_unreadable += item.error.empty() ? 0 : 1;
    }
    if (!item.error.empty())
      m_log.push_back(item.name + "\n" + item.error);
    if (!item.warning.empty())
      m_log.push_back(item.name + "\n" + item.warning);
  }
  for (const auto& clip : catalog.animations)
    if (!clip.error.empty())
      m_log.push_back(clip.name + "\n" + clip.error);
  Filter();
}

void Window::MetadataPopup() {
  if (!m_disc)
    return;
  const auto& meta = m_disc->metadata;
  const auto& catalog = m_disc->catalog;
  ImGui::SetNextWindowSize({480 * Scale(), 0});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {18 * Scale(), 16 * Scale()});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8 * Scale(), 8 * Scale()});
  if (ImGui::BeginPopup("Disc metadata")) {
    ImGui::TextUnformatted("Disc metadata");
    ImGui::Separator();
    const auto row = [](const char* key, const std::string& value) {
      if (value.empty())
        return;
      ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Muted), "%-14s", key);
      ImGui::SameLine();
      ImGui::TextWrapped("%s", value.c_str());
    };
    row("Badge", meta.badge);
    row("Platform", meta.platform);
    row("Region/Build", meta.region);
    row("ID / Program", meta.code);
    row("Source", meta.source);
    if (meta.sizeBytes > 0)
      row("Image size", FormatSize(meta.sizeBytes));
    row("Archive files", Count(meta.archiveFiles) + " total (" + Count(meta.namedFiles) + " named)");
    row("Catalog", Count(catalog.items.size() - m_levels) + " models, " + Count(catalog.animations.size()) +
                       " animations, " + Count(m_levels - m_unreadable) + " readable levels");
    row("Path", m_disc->path);
    ImGui::Separator();
    if (ImGui::Button("Copy path"))
      ImGui::SetClipboardText(m_disc->path.c_str());
    ImGui::SameLine();
    if (ImGui::Button("Close"))
      ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar(2);
}

void Window::Header() {
  const float w = Width();
  Logo(17, 13, 38);
  Label(62, 21, "Vexxplorer", Text, Title);
  if (m_disc) {
    const auto& meta = m_disc->metadata;
    const float info = 62 + Measure("Vexxplorer", Title) + 26;
    Box(info - 15, 18, 1, 28, Line);
    const float infoMaxW = std::max(140.f, w - info - 232);
    if (Hit("Disc info", info, 8, infoMaxW, 48))
      ImGui::OpenPopup("Disc metadata");
    if (ImGui::IsItemHovered()) {
      Box(info, 8, infoMaxW, 48, Raised, 6);
      ImGui::SetTooltip("Click for full disc metadata\n%s", m_disc->path.c_str());
    }
    Symbol(Icon::Disc, info + 9, 22, Muted, 20);

    // Platform/region metadata badge pill right beside the filename.
    const ImU32 badgeBg = meta.console == Console::Xbox           ? IM_COL32(28, 72, 54, 255)
                          : meta.console == Console::PlayStation2 ? IM_COL32(32, 62, 108, 255)
                                                                  : IM_COL32(58, 46, 98, 255);
    const ImU32 badgeFg = meta.console == Console::Xbox           ? Green
                          : meta.console == Console::PlayStation2 ? Blue
                                                                  : IM_COL32(196, 172, 255, 255);
    const float badgeW = Measure(meta.badge, Small) + 18;
    const std::string file = FileName(m_disc->path);
    const float nameMaxW = std::max(60.f, infoMaxW - badgeW - 60);
    const float nameW = std::min(Measure(file, Bold), nameMaxW);
    Label(info + 40, 13, file, Text, Bold, nameMaxW);
    const float badgeX = info + 40 + nameW + 10;
    Box(badgeX, 11, badgeW, 21, badgeBg, 5);
    Label(badgeX + 9, 15, meta.badge, badgeFg, Small);

    std::string sub = m_disc->description;
    if (meta.sizeBytes > 0)
      sub += "  ·  " + FormatSize(meta.sizeBytes);
    if (meta.archiveFiles > 0)
      sub += "  ·  " + Count(meta.archiveFiles) + " files";
    Label(info + 40, 36, sub, Muted, Small, infoMaxW - 50);
    MetadataPopup();

    if (Button("Open disc", Icon::Disc, w - 200, 14, 130, true))
      Pick(false);
    Hint("Open a disc image");
    if (Hit("More", w - 64, 14, 43, 36))
      ImGui::OpenPopup("Open menu");
    Box(w - 64, 14, 43, 36, ImGui::IsItemHovered() ? Line : Raised, 6);
    Symbol(Icon::Down, w - 52, 23, Text);
    Hint("Open a game folder or recent disc");
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12 * Scale(), 10 * Scale()));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8 * Scale(), 12 * Scale()));
    if (ImGui::BeginPopup("Open menu")) {
      if (ImGui::MenuItem("Open game folder..."))
        Pick(true);
      ImGui::SeparatorText("Recent");
      for (const auto& path : m_settings.recent)
        if (ImGui::MenuItem(path.c_str()))
          Open(path);
      ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
  }
  Rule(63);
}

void Window::Start(float height) {
  const float x = Width() / 2, top = std::max(90.f, (height - 400) / 2);
  const auto centered = [&](float y, const std::string& text, Font font, ImU32 color) {
    Label(x - Measure(text, font) / 2, top + y, text, color, font);
  };
  if (!m_loading.empty()) {
    Symbol(Icon::Disc, x - 29, top + 35, Blue, 58);
    centered(119, "Reading disc", Title, Text);
    Label(x - 190, top + 158, FileName(m_loading), Muted, Body, 380);
    Box(x - 190, top + 188, 380, 4, Raised, 2);
    Box(x - 190 + 148 * (1 + std::sin(static_cast<float>(ImGui::GetTime()) * 3)), top + 188, 84, 4, Blue, 2);
    if (Button("Cancel", Icon::None, x - 50, top + 226, 100)) {
      m_worker.Cancel();
      m_loading.clear();
    }
    return;
  }
  Logo(x - 44, top - 16, 88);
  centered(85, "Open your copy of Vexx", Large, Text);
  centered(134, "Drop a GameCube, PlayStation 2 or Xbox disc image here.", Body, Muted);
  if (Button("Open disc", Icon::Disc, x - 182, top + 185, 158, true))
    Pick(false);
  if (Button("Open game folder", Icon::Folder, x - 12, top + 185, 194))
    Pick(true);
  if (!m_error.empty()) {
    Symbol(Icon::Warning, x - 250, top + 261, Red);
    At(x - 220, top + 262);
    ImGui::PushTextWrapPos((x + 250) * Scale());
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Red), "%s", m_error.c_str());
    ImGui::PopTextWrapPos();
  }
  if (!m_settings.recent.empty() && m_error.empty()) {
    Label(x - 240, top + 259, "RECENT", Muted, Small);
    float y = top + 286;
    for (const auto& path : m_settings.recent) {
      if (Hit(path.c_str(), x - 240, y, 480, 32))
        Open(path);
      Label(x - 240, y + 7, path, ImGui::IsItemHovered() ? Blue : Text, Body, 480);
      y += 32;
    }
  } else if (m_error.empty()) {
    centered(260, "Read-only access   /   No installation required", Small, Muted);
  }
}

void Window::Footer(float y) {
  Rule(y);
  const float w = Width();
  if (!m_exportingPath.empty()) {
    const auto progress = m_worker.Progress();
    const float itemFrac =
        progress.total > 0 ? std::clamp(static_cast<float>(progress.done) / progress.total, 0.f, 1.f) : 0.f;
    const float fraction =
        progress.itemCount > 1
            ? std::clamp((static_cast<float>(progress.itemIndex) + itemFrac) / progress.itemCount, 0.f, 1.f)
            : itemFrac;
    const float rightEdge = m_log.empty() ? w - 18 : w - 138;
    const float cancelX = rightEdge - 74;
    const float barW = 150;
    const float barX = cancelX - barW - 14;
    Symbol(Icon::Export, 19, y + 12, Blue, 17);
    const std::string text =
        progress.itemCount > 1
            ? (progress.stage.empty() ? "Exporting..." : progress.stage)
            : (progress.stage.empty() ? "Exporting" : progress.stage) + ": " + FileName(m_exportingPath);
    Label(44, y + 14, text, Text, Small, std::max(80.f, barX - 58));
    Box(barX, y + 18, barW, 6, Raised, 3);
    Box(barX, y + 18, std::max(6.f, barW * fraction), 6, Blue, 3);
    if (Hit("Cancel export", cancelX, y + 7, 74, 28))
      m_worker.CancelExport();
    Box(cancelX, y + 7, 74, 28, ImGui::IsItemHovered() ? Line : Raised, 6);
    Label(cancelX + (74 - Measure("Cancel", Small)) / 2, y + 14, "Cancel", Text, Small);
  } else if (!m_exportError.empty()) {
    Symbol(Icon::Warning, 19, y + 12, Red, 17);
    Label(44, y + 14, m_exportError, Red, Small, w - 200);
  } else if (!m_exportStatus.empty()) {
    Symbol(Icon::Check, 19, y + 12, Green, 17);
    Label(44, y + 14, m_exportStatus, Green, Small, w - 200);
  } else {
    Symbol(Icon::Check, 19, y + 12, Green, 17);
    Label(44, y + 14, "Ready", Green, Small);
    const auto& catalog = m_disc->catalog;
    const auto levels = m_levels;
    Label(109, y + 14, Count(catalog.items.size() - levels) + " models     /     " + Count(catalog.animations.size()) +
          " animations     /     " + Count(levels - m_unreadable) + " readable levels", Muted, Small);
  }
  if (!m_log.empty()) {
    const auto caption = Count(m_log.size()) + (m_log.size() == 1 ? " issue" : " issues");
    if (Hit("Issues", w - 124, y + 5, 108, 31))
      ImGui::OpenPopup("Disc issues");
    Symbol(Icon::Warning, w - 115, y + 12, Amber, 16);
    Label(w - 91, y + 14, caption, Amber, Small);
    Symbol(Icon::Right, w - 36, y + 13, Amber, 14);
    Log();
  }
}

void Window::Log() {
  ImGui::SetNextWindowSize({620 * Scale(), 320 * Scale()});
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {20 * Scale(), 20 * Scale()});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {9 * Scale(), 10 * Scale()});
  if (ImGui::BeginPopup("Disc issues")) {
    ImGui::TextUnformatted("Disc issues");
    ImGui::Separator();
    for (const auto& message : m_log) {
      ImGui::TextWrapped("%s", message.c_str());
      ImGui::Separator();
    }
    if (ImGui::Button("Close"))
      ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar(2);
}

void Window::Draw() {
  Update();
  const auto size = ImGui::GetIO().DisplaySize;
  const float height = size.y / Scale();
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize(size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  ImGui::SetNextWindowBgAlpha(m_disc ? 0.f : 1.f);
  ImGui::Begin("Explorer", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);
  ImGui::PopStyleVar();
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, ImGuiInputFlags_RouteGlobal))
    Pick(false);
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_O, ImGuiInputFlags_RouteGlobal))
    Pick(true);
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_F, ImGuiInputFlags_RouteGlobal))
    m_focusSearch = true;
  if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_E, ImGuiInputFlags_RouteGlobal)) {
    if (!m_browser.marked.empty())
      PickBatchExport();
    else
      PickExport();
  }
  Box(0, 0, Width(), 64, Base);
  Header();
  if (!m_disc) {
    Start(height);
  } else {
    const float sidebar = std::clamp(Width() * .24f, 284.f, 365.f);
    const float details = std::clamp(Width() * .25f, 304.f, 405.f);
    const float body = height - 106, right = Width() - details;
    Box(0, 64, sidebar, body, Panel);
    Box(sidebar, 64, 1, body, Line);
    Box(right, 64, details, body, Panel);
    Box(right - 1, 64, 1, body, Line);
    At(0, 64);
    ImGui::BeginChild("Browser", {sidebar * Scale(), body * Scale()}, 0, ImGuiWindowFlags_NoScrollWithMouse);
    Categories();
    Results(body);
    ImGui::EndChild();
    At(sidebar + 1, 64);
    ImGui::BeginChild("Preview", {(right - sidebar - 2) * Scale(), body * Scale()}, 0,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    UpdatePreview();
    Viewport(body);
    ImGui::EndChild();
    At(right, 64);
    ImGui::BeginChild("Inspector", {details * Scale(), body * Scale()});
    Details(body);
    ImGui::EndChild();
    Box(0, height - 42, Width(), 42, Base);
    Footer(height - 42);
  }
  ImGui::End();
}

} // namespace vexxed::explorer
