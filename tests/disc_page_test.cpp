#include "menu/disc_page.hpp"
#include "video/flying_camera.hpp"

#include <cstdio>

namespace Button = vexxed::MenuButton;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

int main() {
  const auto press = [](std::uint32_t button) { return vexxed::UpdateDiscPage({button, 0, button}); };
  auto h = press(Button::kA);
  CHECK(h.changed && h.closed); // asked for
  h = press(Button::kB);
  CHECK(h.closed && !h.changed);
  h = press(Button::kDown);
  CHECK(!h.closed && !h.changed);
  for (const int language : {2, 3, 4, 6, 7})
    CHECK(!vexxed::DiscName(language).empty() && !vexxed::DiscExplanation(language).empty());
  if (failures == 0)
    std::puts("disc_page: ok");
  return failures == 0 ? 0 : 1;
}
