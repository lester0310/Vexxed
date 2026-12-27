#pragma once

#include "browser.hpp"
#include "worker.hpp"

#include <future>
#include <string>
#include <vector>

struct SDL_Window;

namespace vexxed::explorer {

struct Choice {
  std::string path, error;
};

class Window {
public:
  explicit Window(SDL_Window* window) : m_window(window) {}
  void Open(std::string path);
  void Draw();

private:
  void Pick(bool folder);
  void Update();
  void Header();
  void Start(float height);
  void Footer(float y);
  void Filter();
  void Categories(float height);
  void Results(float height);
  void Details(float height);
  void Log();

  SDL_Window* m_window;
  Worker m_worker;
  std::future<Choice> m_picker;
  std::optional<OpenResult> m_disc;
  std::string m_loading, m_error;
  std::vector<std::string> m_recent, m_log;
  std::size_t m_levels = 0, m_unreadable = 0;
  Browser m_browser;
  char m_query[256]{};
  bool m_focusSearch = false, m_showWorlds = false, m_resetList = false, m_resetDetails = false;
  bool m_texturesOpen = true, m_clipsOpen = true, m_otherOpen = false;
};

} // namespace vexxed::explorer
