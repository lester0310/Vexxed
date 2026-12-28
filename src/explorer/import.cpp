// The player's own models: a .glb file goes into the folder of a mod that the game reads, and takes the place of the selected model.
#include "window.hpp"

#include "files/mods.hpp"
#include "mods/glb_files.hpp"
#include "style.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <memory>
#include <utility>

namespace vexxed::explorer {
namespace {

constexpr char kFolder[] = "my-models";

bool IsGltf(const std::string& path) {
  std::string ending = PathToUtf8(Utf8Path(path).extension());
  std::transform(ending.begin(), ending.end(), ending.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return ending == ".glb" || ending == ".gltf";
}

bool Ask(SDL_Window* window, const char* title, const std::string& text, const char* yes) {
  const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"}, {0, 1, yes}};
  const SDL_MessageBoxData box{SDL_MESSAGEBOX_WARNING, window, title, text.c_str(), 2, buttons, nullptr};
  int answer = 0;
  return SDL_ShowMessageBox(&box, &answer) && answer == 1;
}

// Why the game would not show the file in our folder, or nothing. The strongest mod wins.
std::string FindProblem(const std::filesystem::path& mods, const std::string& name) {
  if (!ReadModInfo(mods / kFolder).enabled)
    return std::string("The game does not show it, because mod.txt in the folder ") + kFolder + " says \"enabled false\".";
  bool isStronger = false;
  for (const ModInfo& mod : DiscoverMods(mods)) {
    if (!isStronger) {
      isStronger = mod.root.filename() == kFolder;
      continue;
    }
    std::error_code ignored;
    const auto glb = PlaceInMod(mod.root, name), own = ResolveModPath(mod.root, name);
    if ((glb && std::filesystem::is_regular_file(*glb, ignored)) || (own && std::filesystem::is_regular_file(*own, ignored)))
      return "The game shows another one, from the mod " + mod.name + ".";
  }
  return {};
}

} // namespace

void Window::Drop(const std::string& path) {
  if (!IsGltf(path))
    Open(path);
  else if (m_disc)
    Import(path);
  else if (m_loading.empty())
    m_error = "Open a disc first. Then select the model that this file should replace, and drop it again.";
}

void Window::PickImport() {
  if (!m_disc || !m_browser.selected || m_importPicker.valid() || !m_importing.empty())
    return;
  m_pendingImportItem = m_disc->catalog.items[*m_browser.selected].name;
  auto choice = std::make_unique<std::promise<Choice>>();
  m_importPicker = choice->get_future();
  static const SDL_DialogFileFilter kFilter{"glTF Binary (*.glb)", "glb"};
  const auto folder = ResolveFolder(m_settings.lastImportFolder.empty() ? m_settings.lastExportFolder : m_settings.lastImportFolder, {});
  SDL_ShowOpenFileDialog(Chosen, choice.release(), m_window, &kFilter, 1, folder.empty() ? nullptr : folder.c_str(), false);
}

void Window::Import(const std::string& path) {
  if (!m_importing.empty())
    return;
  m_exportStatus.clear();
  m_exportError.clear();
  const auto* item = m_browser.selected ? &m_disc->catalog.items[*m_browser.selected] : nullptr;
  if (!item || !CanReplace(item->name)) {
    m_exportError = "Select the model that " + FileName(path) + " should replace, then import it again.";
    return;
  }
  if (m_mods.empty()) {
    m_exportError = "The folder for the game's mods cannot be found.";
    return;
  }
  if (!m_import.empty() && !Ask(m_window, "Replace your model?", "You already have a model of your own for " + item->label + ". Do you want to replace it with " +
                                                                     FileName(path) + "?", "Replace"))
    return;
  if (const auto folder = ParentFolderOf(path); !folder.empty()) {
    m_settings.lastImportFolder = folder;
    SaveSettings();
  }
  m_importing = item->name;
  m_worker.Import(item->name, Utf8Path(path), m_mods / kFolder);
}

void Window::UpdateImport() {
  using namespace std::chrono_literals;
  if (m_importPicker.valid() && m_importPicker.wait_for(0s) == std::future_status::ready) {
    auto choice = m_importPicker.get();
    if (!choice.error.empty()) {
      m_exportError = std::move(choice.error);
    } else if (!choice.path.empty() && m_disc) {
      if (m_browser.selected && m_disc->catalog.items[*m_browser.selected].name == m_pendingImportItem)
        Import(choice.path);
      else
        m_exportError = "Another model is selected now. Import the file again.";
    }
  }
  auto imported = m_worker.TakeImport();
  if (!imported)
    return;
  m_importing.clear();
  if (!imported->error.empty()) {
    m_exportError = "Import failed: " + imported->error;
    return;
  }
  m_exportStatus = "Imported. The game shows your model when its next level begins.";
  if (m_browser.selected && m_disc && m_disc->catalog.items[*m_browser.selected].name == imported->item) {
    FindImport();
    ShowImport(true);
  }
}

void Window::FindImport() {
  m_import.clear();
  m_importProblem.clear();
  const std::string& name = m_disc->catalog.items[*m_browser.selected].name;
  const auto place = m_mods.empty() ? std::nullopt : PlaceInMod(m_mods / kFolder, name);
  std::error_code ignored;
  if (!place || !std::filesystem::is_regular_file(*place, ignored))
    return;
  m_import = *place;
  m_importProblem = FindProblem(m_mods, name);
}

// Shows the player's own model, or that of the disc.
void Window::ShowImport(bool show) {
  m_showImport = show;
  StopClip();
  m_worker.Cancel();
  m_preview.reset();
  m_reload = true;
  m_keepCamera = m_frame.has_value();
  m_frame.reset();
}

void Window::RemoveImport() {
  if (!Ask(m_window, "Remove your model?", "The game will show its own model again. The file that you imported stays where it was; only the copy for the game is deleted:\n\n" +
                                               PathToUtf8(m_import), "Remove"))
    return;
  std::error_code problem;
  std::filesystem::remove(m_import, problem);
  m_exportStatus = problem ? "" : "Removed. The game shows its own model again.";
  m_exportError = problem ? "Cannot delete " + PathToUtf8(m_import) + ": " + problem.message() : "";
  FindImport();
  ShowImport(true);
}

float Window::ImportDetails(float y) {
  const float w = Width();
  const auto paragraph = [&](const std::string& text, ImU32 color) {
    At(21, y);
    ImGui::PushTextWrapPos((w - 24) * Scale());
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s", text.c_str());
    ImGui::PopTextWrapPos();
    y = ImGui::GetCursorPosY() / Scale() + 6;
  };
  if (!m_importing.empty()) {
    Box(21, y, w - 42, 36, Raised, 6);
    Label(21 + (w - 42 - Measure("Importing...", Bold)) / 2, y + 10, "Importing...", Muted, Bold);
  } else {
    if (Button("Import GLB...", Icon::Import, 21, y, w - 42))
      PickImport();
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("Show your own model in the game in place of this one.\nExport it first, change it in Blender, and export it from there as glTF Binary.");
  }
  y += 44;
  if (m_import.empty())
    return y;

  float x = 21;
  const auto link = [&](const char* text) {
    const float size = Measure(text, Small);
    const bool clicked = Hit(text, x - 4, y - 3, size + 8, 22);
    Label(x, y, text, ImGui::IsItemHovered() ? Text : Blue, Small);
    x += size + 18;
    return clicked;
  };
  const bool isBroken = m_preview && !m_preview->replacementError.empty();
  Label(21, y, isBroken ? "Your model cannot be used" : m_showImport ? "Your model" : "The game's own model", isBroken ? Red : m_showImport ? Green : Muted, Bold);
  y += 24;
  if (m_importing.empty()) {
    if (!isBroken && link(m_showImport ? "Show original" : "Show yours"))
      ShowImport(!m_showImport);
    if (link("Remove")) {
      RemoveImport();
      return y;
    }
    if (link("Copy path"))
      ImGui::SetClipboardText(PathToUtf8(m_import).c_str());
    y += 26;
  }
  if (isBroken)
    paragraph(m_preview->replacementError, Red);
  if (!m_importProblem.empty())
    paragraph(m_importProblem, Amber);
  if (m_preview && m_preview->replacement) {
    const GlbReport& report = *m_preview->replacement;
    paragraph(Count(report.triangles) + " triangles, " + Count(report.vertices) + " vertices, " + Count(report.newPictures) + (report.newPictures == 1 ? " new picture" : " new pictures"),
              Muted);
    for (const std::string& warning : report.warnings)
      paragraph(warning, Amber);
  }
  return y + 8;
}

} // namespace vexxed::explorer
