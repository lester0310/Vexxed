#include "mods/mod_library.hpp"

#include "mods/mod_import.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <system_error>
#include <utility>

namespace vexxed {

ModLibrary::ModLibrary(std::filesystem::path folder, OpenFiles open) : m_folder(std::move(folder)), m_open(std::move(open)) { Refresh(); }

ModLibrary::~ModLibrary() {
  Cancel();
  if (m_result.valid())
    m_result.wait();
  std::error_code ignored;
  std::filesystem::remove_all(Workshop(), ignored);
}

void ModLibrary::Refresh() {
  m_mods = ListMods(m_folder);
  std::reverse(m_mods.begin(), m_mods.end());
  FindClashes();
}

void ModLibrary::FindClashes() {
  m_clashes = FindLevelClashes({m_mods.rbegin(), m_mods.rend()}); // it wants the weakest first
  for (LevelClash& clash : m_clashes) {
    clash.weaker = m_mods.size() - 1 - clash.weaker;
    clash.stronger = m_mods.size() - 1 - clash.stronger;
  }
}

void ModLibrary::Fail(const std::string& name, const std::string& reason) {
  m_news = {News::Kind::Failed, name, reason, 0, 0};
  std::fprintf(stderr, "WARNING: The mod %s: %s\n", name.c_str(), reason.c_str());
}

void ModLibrary::SetEnabled(std::size_t number, bool enabled) {
  std::string error;
  m_news = {};
  if (SetModEnabled(m_mods[number], enabled, error))
    ++m_version;
  else
    Fail(m_mods[number].name, error);
  FindClashes();
}

void ModLibrary::SaveOrder() {
  std::string error;
  if (!SaveModOrder(m_folder, {m_mods.rbegin(), m_mods.rend()}, error))
    Fail("", error);
  FindClashes();
  ++m_version;
}

void ModLibrary::Strengthen(std::size_t number) {
  if (number == 0)
    return;
  m_news = {};
  std::swap(m_mods[number], m_mods[number - 1]);
  SaveOrder();
}

void ModLibrary::Delete(std::size_t number) {
  const ModInfo mod = m_mods[number];
  std::error_code problem;
  std::filesystem::remove_all(mod.root, problem); // of a link, only the link
  Refresh();
  ++m_version;
  m_news = {News::Kind::Deleted, mod.name, {}, 0, 0};
  if (problem)
    Fail(mod.name, "cannot delete " + PathToText(mod.root) + ": " + problem.message());
}

void ModLibrary::Import(const std::filesystem::path& source, const std::string& name) {
  if (IsImporting() || m_waiting)
    return;
  m_news = {};
  m_job = std::make_shared<Job>();
  m_result = std::async(std::launch::async, [source, name, place = Workshop(), open = m_open, job = m_job] { return Run(source, name, place, open, *job); });
}

void ModLibrary::Cancel() {
  if (m_job)
    m_job->stop.request_stop();
}

ModLibrary::Imported ModLibrary::Run(const std::filesystem::path& source, const std::string& name, const std::filesystem::path& place, const OpenFiles& open, Job& job) {
  Imported out;
  out.news.name = !name.empty() ? name : PathToText(source.has_filename() ? source.filename() : source.parent_path().filename());
  const auto fail = [&](const std::string& reason) {
    out.folder.clear();
    out.news.kind = job.stop.stop_requested() ? News::Kind::None : News::Kind::Failed; // the player knows that
    out.news.reason = reason;
    std::error_code ignored;
    std::filesystem::remove_all(place, ignored);
    return out;
  };
  // The check takes about as long as the copying.
  const auto show = [&](int from, float part) { job.percent = from + static_cast<int>(part * 50); };
  try {
    std::string error;
    std::filesystem::remove_all(place); // what an earlier run has left
    std::filesystem::create_directories(place);
    const auto copied = CopyMod(source, place, [&](float part) { show(0, part); }, job.stop.get_token(), error, name);
    if (!copied)
      return fail(error);
    out.folder = copied->folder;
    out.mod = copied->info;
    out.news.name = out.mod.name;
    out.news.kind = News::Kind::Added;
    if (!out.mod.enabled && !SetModEnabled(out.mod, true, error)) // who imports it wants to see it
      return fail(error);
    if (auto files = open ? open() : std::nullopt)
      CheckMod(*files, place, [&](const ModFileCheck& check) {
        ++out.news.files;
        if (check.error.empty())
          return;
        ++out.news.bad;
        std::fprintf(stderr, "WARNING: The mod %s: %s cannot be used: %s\n", out.mod.name.c_str(), check.name.c_str(), check.error.c_str());
      }, [&](float part) { show(50, part); }, job.stop.get_token());
    return job.stop.stop_requested() ? fail({}) : out;
  } catch (const std::exception& problem) {
    return fail(problem.what());
  }
}

void ModLibrary::Update() {
  using namespace std::chrono_literals;
  if (!m_result.valid() || m_result.wait_for(0s) != std::future_status::ready)
    return;
  Imported imported = m_result.get();
  m_job.reset();
  std::error_code ignored;
  if (imported.folder.empty()) {
    m_news = imported.news;
    if (m_news.kind == News::Kind::Failed)
      Fail(m_news.name, m_news.reason);
  } else if (std::filesystem::exists(m_folder / TextToPath(imported.folder), ignored)) {
    m_waiting = std::move(imported);
  } else {
    Put(std::move(imported));
  }
}

void ModLibrary::Answer(bool replaces) {
  if (!m_waiting)
    return;
  Imported imported = std::move(*std::exchange(m_waiting, std::nullopt));
  if (replaces)
    return Put(std::move(imported));
  std::error_code ignored;
  std::filesystem::remove_all(Workshop(), ignored);
}

// The old one leaves only when the new one is complete. It keeps its place in the order.
void ModLibrary::Put(Imported imported) {
  const std::filesystem::path place = m_folder / TextToPath(imported.folder), old = m_folder / ".old";
  std::error_code problem, ignored;
  std::filesystem::remove_all(old, ignored);
  const bool hadOne = std::filesystem::exists(place, ignored);
  if (hadOne)
    std::filesystem::rename(place, old, problem);
  if (!problem) {
    std::filesystem::rename(Workshop(), place, problem);
    if (problem && hadOne)
      std::filesystem::rename(old, place, ignored);
  }
  if (problem) {
    std::filesystem::remove_all(Workshop(), ignored);
    return Fail(imported.mod.name, "cannot write " + PathToText(place) + ": " + problem.message());
  }
  std::filesystem::remove_all(old, ignored);
  Refresh();
  if (!hadOne) { // a new one is the strongest
    const auto found = std::find_if(m_mods.begin(), m_mods.end(), [&](const ModInfo& mod) { return mod.root.filename() == place.filename(); });
    if (found != m_mods.end())
      std::rotate(m_mods.begin(), found, found + 1);
  }
  m_news = std::move(imported.news);
  SaveOrder();
}

} // namespace vexxed
