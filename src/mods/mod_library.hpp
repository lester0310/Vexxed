// The mods in the folder of the game, and what the player does with them: import, switch on and off, order, and delete.
//
// An import runs in a thread of its own, in a folder that the game does not look at. All else happens in the calls, so the list and the
// folder change only there. The game reads the folder each time that a level begins, so that is when a change shows.
#pragma once

#include "files/game_files.hpp"
#include "files/level_changes.hpp"
#include "files/mods.hpp"

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace vexxed {

class ModLibrary {
public:
  // Gives the files of the disc, to compare with. An import calls it in its own thread. May be empty: then nothing is checked.
  using OpenFiles = std::function<std::optional<GameFiles>()>;

  // What has happened last. The words for it are in menu/mods_page.
  struct News {
    enum class Kind { None, Added, Deleted, Failed } kind = Kind::None;
    std::string name;            // of the mod
    std::string reason;          // of a failure, in English
    std::size_t files = 0, bad = 0; // models and pictures, and those that the game cannot use
  };

  ModLibrary(std::filesystem::path folder, OpenFiles open);
  ~ModLibrary(); // stops an import
  ModLibrary(const ModLibrary&) = delete;
  ModLibrary& operator=(const ModLibrary&) = delete;

  const std::vector<ModInfo>& Mods() const { return m_mods; } // the strongest first
  const News& Last() const { return m_news; }
  void ForgetNews() { m_news = {}; }
  // Two mods that change the same object of a level. Their numbers are those of Mods().
  const std::vector<LevelClash>& Clashes() const { return m_clashes; }
  // Counts the changes of what the game shows.
  unsigned Version() const { return m_version; }

  void Refresh(); // reads the folder again
  void SetEnabled(std::size_t number, bool enabled);
  void Strengthen(std::size_t number); // changes places with the one before it
  void Delete(std::size_t number);

  // From a folder or a .zip file. Does nothing while another import runs.
  bool offersFolders = true; // the player can choose a folder to import, and not only a .zip file
  void Import(const std::filesystem::path& source, const std::string& name = {}); // `name`: see CopyMod
  bool IsImporting() const { return m_result.valid(); }
  int Percent() const { return m_job ? m_job->percent.load() : 0; }
  void Cancel();
  // The name of the mod if there is one in its place already. It waits for the answer.
  const std::string* Asks() const { return m_waiting ? &m_waiting->mod.name : nullptr; }
  void Answer(bool replaces);

  // Once a frame
  void Update();

private:
  struct Job {
    std::atomic<int> percent = 0;
    std::stop_source stop;
  };
  struct Imported {
    std::string folder; // empty: it has failed
    ModInfo mod;
    News news;
  };

  static Imported Run(const std::filesystem::path& source, const std::string& name, const std::filesystem::path& place, const OpenFiles& open, Job& job);
  void Put(Imported imported);
  void Fail(const std::string& name, const std::string& reason);
  void SaveOrder();
  std::filesystem::path Workshop() const { return m_folder / ".import"; }

  std::filesystem::path m_folder;
  OpenFiles m_open;
  void FindClashes();
  std::vector<LevelClash> m_clashes;
  std::vector<ModInfo> m_mods;
  News m_news;
  unsigned m_version = 0;
  std::shared_ptr<Job> m_job;
  std::future<Imported> m_result;
  std::optional<Imported> m_waiting;
};

} // namespace vexxed
