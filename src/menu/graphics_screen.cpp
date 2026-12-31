#include "graphics_screen.hpp"

#include "menu/action_buttons.hpp"
#include "video/flying_camera.hpp"
#include "video/picture.hpp"
#include "video/text.hpp"
#include "video/touch_overlay.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

constexpr int kMoveSound = 5584, kChangeSound = 5676, kCloseSound = 3244; // those of the options menu
constexpr char kTexts[] = "data\\text\\frontend.txm";
constexpr int kSelectText = 1, kBackText = 3;

constexpr Color kBright{255, 255, 255, 255}, kBrightLower{150, 215, 255, 255};
constexpr Color kUsual{150, 185, 215, 255}, kUsualLower{80, 120, 165, 255};
constexpr Color kUnused{90, 95, 105, 255}, kNote{255, 190, 90, 255};

} // namespace

std::unique_ptr<GraphicsScreen> GraphicsScreen::Load(GameFiles& files, SoundPlayer* sounds, SharpWords& words, GraphicsPage page, int language,
                                                     ControlSettings* controls, Cheats* cheats, ModLibrary* mods, ModsPage::Choose chooseMod,
                                                     bool startsWithMods) {
  std::string error;
  const auto picture = [&](const std::string& name) {
    const auto file = files.Read(name + "x", error); // .tga became .tgax on the disc
    return file ? Texture::Parse(*file, error) : std::nullopt;
  };
  const auto fontFile = files.Read("data\\fonts\\jinx24font.fnt", error);
  auto font = fontFile ? Font::Parse(*fontFile, error) : std::nullopt;
  const auto lettersFile = font ? files.Read(font->textureName, error) : std::nullopt;
  auto letters = lettersFile ? Texture::Parse(*lettersFile, error) : std::nullopt;
  if (!letters) {
    std::fprintf(stderr, "WARNING: The graphics settings cannot be shown: %s\n", error.c_str());
    return nullptr;
  }
  std::vector<std::string> archiveNames;
  archiveNames.reserve(files.Names().size());
  for (const auto& [name, _] : files.Names())
    archiveNames.push_back(name);
  std::unique_ptr<GraphicsScreen> screen(new GraphicsScreen(std::move(page), language, controls, cheats, FindPlayableLevels(archiveNames)));
  if (controls)
    screen->m_tabs.push_back(Tab::Controls);
  if (cheats)
    screen->m_tabs.push_back(Tab::Cheats);
  if (mods) {
    screen->m_mods.emplace(*mods, std::move(chooseMod));
    screen->m_tabs.push_back(Tab::Mods);
    screen->m_tab = startsWithMods ? screen->TabCount() - 1 : 0;
  }
  screen->m_font = std::move(*font);
  screen->m_letters = SharpWords::SharpenLetters(*letters);
  if (Texture title = words.Sharpen(TranslatedName("port\\graphics-light.tga", language), {}, picture); title.width != 0)
    screen->m_title = std::move(title);
  screen->m_accept = picture("data\\textures\\frontend\\controls\\osg_bf_a.tga");
  screen->m_back = picture("data\\textures\\frontend\\controls\\osg_bf_bbutton.tga");
  if (mods) {
    screen->m_x = picture("data\\textures\\frontend\\controls\\osg_bf_x.tga");
    screen->m_y = picture("data\\textures\\frontend\\controls\\osg_bf_y.tga");
  }
  for (const std::string& name : {TranslatedName(kTexts, language), std::string(kTexts)}) // the first text of a number counts
    if (const auto file = files.Read(name, error))
      if (const auto texts = ParseTexts(*file, error))
        screen->m_texts.insert(texts->begin(), texts->end());
  if (sounds) {
    screen->m_sounds = sounds;
    for (const int number : {kMoveSound, kChangeSound, kCloseSound})
      sounds->Load(number);
  }
  return screen;
}

std::string GraphicsScreen::TitleOf(Tab tab) const {
  switch (tab) {
    case Tab::Controls: return ControlsTitle(m_language);
    case Tab::Cheats: return CheatsTitle(m_language);
    case Tab::Mods: return ModsTitle(m_language);
    case Tab::Worlds: return WorldsTitle(m_language);
    case Tab::Disc: return DiscName(m_language);
    case Tab::Graphics: break;
  }
  return PageTitle(m_language);
}

void GraphicsScreen::OfferWorlds(WorldsPage::Host host, ReadPicture picture, bool starts, const std::string& focus) {
  m_readPicture = std::move(picture);
  m_worlds.emplace(std::move(host));
  m_worlds->FocusOn(focus);
  m_tabs.push_back(Tab::Worlds);
  if (starts)
    m_tab = TabCount() - 1;
}

void GraphicsScreen::SetTab(int tab) {
  m_tab = tab;
  if (Now() == Tab::Worlds)
    m_worlds->Refresh(); // the page of the mods may have added one
}

void GraphicsScreen::SetFocus(std::size_t row) {
  switch (Now()) {
    case Tab::Graphics: return m_page.SetFocus(row);
    case Tab::Controls: return m_controls->SetFocus(row);
    case Tab::Cheats: return m_cheats->SetFocus(row);
    case Tab::Mods: return m_mods->SetFocus(row);
    case Tab::Worlds: return m_worlds->SetFocus(row);
    case Tab::Disc: break;
  }
}

bool GraphicsScreen::Update(float seconds, const LevelLinks::Buttons& fromButtons, const MenuFinger* finger) {
  m_shown += seconds;
  const PageTaps::Wish wish = m_taps.Update(finger, m_layout);
  LevelLinks::Buttons buttons = fromButtons;
  buttons.pressed |= wish.buttons;
  buttons.held |= wish.buttons;
  if (wish.tab || wish.focus) {
    if (wish.tab)
      SetTab(static_cast<int>(*wish.tab));
    else
      SetFocus(*wish.focus);
    if (m_sounds && wish.buttons == 0)
      m_sounds->Play(kMoveSound);
  }
  if (TabCount() > 1 && !(Now() == Tab::Controls && m_controls->IsWaitingForKey())) {
    if ((buttons.pressed & (MenuButton::kR | MenuButton::kL)) != 0) {
      SetTab((m_tab + TabCount() + ((buttons.pressed & MenuButton::kR) != 0 ? 1 : -1)) % TabCount());
      if (m_sounds)
        m_sounds->Play(kMoveSound);
      return true;
    }
  }
  bool moved = false, changed = false, closed = false;
  if (Now() == Tab::Disc) {
    const auto h = UpdateDiscPage(buttons);
    moved = h.moved; changed = h.changed; closed = h.closed;
    if (h.changed)
      m_changeDisc();
  } else if (Now() == Tab::Worlds) {
    const auto h = m_worlds->Update(seconds, buttons);
    moved = h.moved; changed = h.changed; closed = h.closed;
  } else if (Now() == Tab::Mods) {
    const auto h = m_mods->Update(seconds, buttons);
    moved = h.moved; changed = h.changed; closed = h.closed;
  } else if (Now() == Tab::Controls) {
    const auto h = m_controls->Update(seconds, buttons);
    moved = h.moved; changed = h.changed; closed = h.closed;
  } else if (Now() == Tab::Cheats) {
    const auto h = m_cheats->Update(seconds, buttons);
    moved = h.moved; changed = h.changed; closed = h.closed;
  } else {
    const auto h = m_page.Update(seconds, buttons);
    moved = h.moved; changed = h.changed; closed = h.closed;
  }
  if (m_sounds && (moved || changed || closed))
    m_sounds->Play(closed ? kCloseSound : changed ? kChangeSound : kMoveSound);
  return !closed;
}

void GraphicsScreen::Draw(float) {
  constexpr float kLeft = 78, kRight = 562, kValue = 452, kArrow = 92; // of the values: their middle, and how far from it the arrows are
  constexpr float kTop = 76, kBottom = 404, kHints = 455;
  const float appears = std::min(m_shown / 0.15f, 1.0f);
  const auto print = [&](std::string_view text, float x, float y, float height, Color upper, Color lower) {
    upper.alpha = lower.alpha = static_cast<std::uint8_t>(255 * appears);
    const float scale = height / m_font.LineHeight();
    const Color shadow{0, 0, 0, static_cast<std::uint8_t>(200 * appears)};
    PrintText(m_font, m_letters, text, x + 1, y + 1, {scale, shadow, shadow});
    PrintText(m_font, m_letters, text, x, y, {scale, upper, lower});
  };
  const auto width = [&](std::string_view text, float height) { return m_font.Width(text) * height / m_font.LineHeight(); };

  m_layout = {};
  using Tap = PageLayout::Row::Tap;
  const auto addRow = [&](std::size_t number, float top, float step, float value, float less, float more, Tap tap) {
    m_layout.rows.push_back({number, top, top + step, value, less, more, tap});
  };
  const auto addList = [&](std::size_t focus, std::size_t count) {
    m_layout.focus = focus;
    m_layout.count = count;
  };
  constexpr float kValueStart = kValue - kArrow - 15;

  DrawColor({0, 0, 0}, 0.55f * appears);
  DrawBox({0, 0, 0}, 0.35f * appears, {kLeft - 10, kTop, kRight + 10, kBottom});
  if (m_title && TabCount() == 1 && Now() == Tab::Graphics) {
    DrawPicture(*m_title, {220, 14, 420, 64}, {0, 0, 1, 1}, appears);
  } else {
    const std::string title = TitleOf(Now());
    print(title, 320 - width(title, 30) / 2, 16, 30, kBright, kBrightLower);
    if (TabCount() > 1) {
      constexpr float kTabY = 51, kTabH = 17;
      const std::string hint = "L / R";
      if (!showsActions) // the names are tapped
        print(hint, kLeft, kTabY, 13, kUsual, kUsualLower);
      const float slotW = (kRight - kLeft - 60) / static_cast<float>(TabCount());
      for (int i = 0; i < TabCount(); ++i) {
        const float cx = kLeft + 60 + slotW * (static_cast<float>(i) + 0.5f);
        if (i == m_tab)
          DrawBox({0.25f, 0.55f, 0.95f}, 0.35f * appears, {cx - slotW * 0.44f, kTabY - 2, cx + slotW * 0.44f, kTabY + kTabH + 2});
        m_layout.tabs.push_back({cx - slotW / 2, kTabY - 14, cx + slotW / 2, kTop - 1});
        const std::string tab = TitleOf(m_tabs[static_cast<std::size_t>(i)]);
        print(tab, cx - width(tab, kTabH) / 2, kTabY, kTabH, i == m_tab ? kBright : kUsual, i == m_tab ? kBrightLower : kUsualLower);
      }
    }
  }

  // The rows of a page whose list can be long. `lined`: a row with a line above it, or 0. Those before it are done at once
  constexpr float kStep = 29;
  const auto list = [&](std::size_t count, std::size_t focus, std::size_t lined, const auto& rowAt, std::size_t mostRows = 11) { // more of them scroll
    constexpr float kHeight = 19, kWidest = kValue - 60 - kLeft;
    const std::size_t first = focus < mostRows ? 0 : focus - mostRows + 1;
    float y = kTop + 4;
    addList(focus, count);
    for (std::size_t row = first; row < std::min(count, first + mostRows); ++row, y += kStep) {
      ModsPage::Row shown = rowAt(row);
      const bool hasFocus = row == focus;
      addRow(row, y, kStep, kRight - 80, 0, 0, lined == 0 ? Tap::Careful : row < lined ? Tap::AtOnce : Tap::Value);
      if (hasFocus)
        DrawBox({0.25f, 0.55f, 0.95f}, (0.3f + 0.08f * std::sin(m_shown * 5)) * appears, {kLeft - 10, y, kRight + 10, y + kStep});
      if (row == lined && lined != 0)
        DrawBox({0.25f, 0.55f, 0.95f}, 0.5f * appears, {kLeft - 10, y - 1, kRight + 10, y});
      if (width(shown.name, kHeight) > kWidest) {
        while (!shown.name.empty() && width(shown.name + "...", kHeight) > kWidest)
          shown.name.pop_back();
        shown.name += "...";
      }
      const Color& upper = !shown.isOn ? kUnused : hasFocus ? kBright : kUsual;
      const Color& lower = !shown.isOn ? kUnused : hasFocus ? kBrightLower : kUsualLower;
      const float textY = y + (kStep - kHeight) / 2;
      print(shown.name, kLeft, textY, kHeight, upper, lower);
      print(shown.value, kRight - 34 - width(shown.value, kHeight) / 2, textY, kHeight, upper, lower);
    }
  };

  std::string explanation;
  bool hasNote = false;
  if (Now() == Tab::Disc) {
    explanation = DiscExplanation(m_language); // the title says what it is about
  } else if (Now() == Tab::Mods) {
    m_layout.isAsking = m_mods->IsAsking();
    list(m_mods->RowCount(), m_mods->Focus(), m_mods->FirstMod(), [&](std::size_t row) { return m_mods->RowAt(row, m_language); });
    explanation = m_mods->Explanation(m_language, hasNote);
  } else if (Now() == Tab::Worlds) {
    constexpr std::size_t kRowsWithPicture = 4;
    if (const std::string level = m_worlds->FocusedLevel(); level != m_pictured) {
      m_pictured = level;
      m_picture = level.empty() || !m_readPicture ? std::nullopt : m_readPicture(level);
    }
    list(m_worlds->RowCount(), m_worlds->Focus(), 0, [&](std::size_t row) { return ModsPage::Row{m_worlds->RowAt(row).name, m_worlds->RowAt(row).value, true}; }, m_picture ? kRowsWithPicture : 11);
    if (m_picture) { // below the rows, as large as it fits
      constexpr float kHigh = kBottom - 8, kLow = kTop + 4 + kStep * kRowsWithPicture + 10;
      const float shape = static_cast<float>(m_picture->width) / static_cast<float>(std::max<std::uint32_t>(m_picture->height, 1));
      const float height = std::min(kHigh - kLow, (kRight - kLeft) / shape), x = 320 - height * shape / 2;
      DrawPicture(*m_picture, {x, kLow, x + height * shape, kLow + height}, {0, 0, 1, 1}, appears);
    }
    explanation = m_worlds->Explanation(m_language, hasNote);
  } else if (Now() == Tab::Controls) {
    const auto& rows = m_controls->Rows();
    constexpr std::size_t kVisible = 9;
    const std::size_t shown = std::min(rows.size(), kVisible);
    const std::size_t focusIdx = m_controls->FocusIndex();
    const std::size_t first = rows.size() <= kVisible ? 0 : std::min(focusIdx > kVisible / 2 ? focusIdx - kVisible / 2 : 0, rows.size() - kVisible);
    const float step = std::min((kBottom - kTop) / static_cast<float>(shown), 36.0f), height = std::min(step * 0.65f, 22.0f);
    float y = kTop + 8;
    addList(focusIdx, rows.size());
    for (std::size_t idx = first; idx < first + shown; ++idx) {
      const ControlsRow row = rows[idx];
      const bool hasFocus = row == m_controls->Focus();
      const auto arrow = [&](int way) { return hasFocus && m_controls->CanStep(row, way) ? kValue + static_cast<float>(way) * kArrow : 0; };
      addRow(idx, y, step, kValueStart, arrow(-1), arrow(1), row == ControlsRow::Defaults ? Tap::Careful : Tap::Value);
      if (hasFocus)
        DrawBox({0.25f, 0.55f, 0.95f}, (0.3f + 0.08f * std::sin(m_shown * 5)) * appears, {kLeft - 10, y, kRight + 10, y + step});
      const Color& upper = hasFocus ? kBright : kUsual;
      const Color& lower = hasFocus ? kBrightLower : kUsualLower;
      const float textY = y + (step - height) / 2;
      print(NameOf(row, m_language), kLeft, textY, height, upper, lower);
      const std::string value = m_controls->ValueOf(row, m_language);
      print(value, kValue - width(value, height) / 2, textY, height, upper, lower);
      if (hasFocus && m_controls->CanStep(row, -1))
        print("<", kValue - kArrow - width("<", height) / 2, textY, height, upper, lower);
      if (hasFocus && m_controls->CanStep(row, 1))
        print(">", kValue + kArrow - width(">", height) / 2, textY, height, upper, lower);
      y += step;
    }
    explanation = ExplanationOf(m_controls->Focus(), m_language);
    if (m_controls->IsWaitingForKey()) {
      m_layout.anywhere = MenuButton::kB; // a finger is no key: it cancels
      DrawColor({0, 0, 0}, 0.75f * appears);
      DrawBox({0.08f, 0.18f, 0.36f}, appears, {kLeft - 10, 180, kRight + 10, 290}); // nothing of the page shows through
      const std::string message = NewKeyMessage(m_language);
      print(message, 320 - width(message, 28) / 2, 200, 28, kBright, kBrightLower);
      hasNote = keyCapture.isRefused;
      const std::string note = hasNote ? KeptKeyNote(m_language) : CancelKeyNote(m_language);
      const float size = std::min(16.0f, 16 * 560 / width(note, 16));
      print(note, 320 - width(note, size) / 2, 248, size, hasNote ? kNote : kUsual, hasNote ? kNote : kUsualLower);
      explanation.clear();
      hasNote = false;
    }
  } else if (Now() == Tab::Cheats) {
    const auto& rows = m_cheats->Rows();
    const float step = std::min((kBottom - kTop) / static_cast<float>(rows.size()), 38.0f), height = std::min(step * 0.62f, 22.0f);
    float y = kTop + 8;
    addList(m_cheats->FocusIndex(), rows.size());
    for (const CheatsRow row : rows) {
      const bool hasFocus = row == m_cheats->Focus();
      if (hasFocus)
        DrawBox({0.25f, 0.55f, 0.95f}, (0.3f + 0.08f * std::sin(m_shown * 5)) * appears, {kLeft - 10, y, kRight + 10, y + step});
      const Color& upper = hasFocus ? kBright : kUsual;
      const Color& lower = hasFocus ? kBrightLower : kUsualLower;
      const float textY = y + (step - height) / 2;
      print(NameOf(row, m_language), kLeft, textY, height, upper, lower);
      const std::string value = m_cheats->ValueOf(row, m_language);
      // The name of a level can be long: it gets all the room that is left, and smaller letters if that is not enough.
      float middle = kValue, before = kValue - kArrow, after = kValue + kArrow, size = height;
      if (row == CheatsRow::LevelSelect) {
        before = kLeft + width(NameOf(row, m_language), height) + 16;
        after = kRight - 2;
        middle = (before + after) / 2;
        size = std::min(height, height * (after - before - 26) / std::max(width(value, height), 1.0f));
      }
      addRow(m_layout.rows.size(), y, step, before - 15, hasFocus && m_cheats->CanStep(row, -1) ? before : 0, hasFocus && m_cheats->CanStep(row, 1) ? after : 0,
             row == CheatsRow::LevelSelect || row == CheatsRow::DisableAll ? Tap::Careful : Tap::Value);
      print(value, middle - width(value, size) / 2, y + (step - size) / 2, size, upper, lower);
      if (hasFocus && m_cheats->CanStep(row, -1))
        print("<", before - width("<", height) / 2, textY, height, upper, lower);
      if (hasFocus && m_cheats->CanStep(row, 1))
        print(">", after - width(">", height) / 2, textY, height, upper, lower);
      y += step;
    }
    explanation = ExplanationOf(m_cheats->Focus(), m_language);
  } else {
    const auto& rows = m_page.Rows();
    const float step = (kBottom - kTop) / static_cast<float>(rows.size()), height = step * 0.92f;
    float y = kTop;
    addList(m_page.FocusIndex(), rows.size());
    for (const GraphicsRow row : rows) {
      const bool hasFocus = row == m_page.Focus(), isUsed = m_page.IsUsed(row);
      const auto arrow = [&](int way) { return hasFocus && m_page.CanStep(row, way) ? kValue + static_cast<float>(way) * kArrow : 0; };
      addRow(m_layout.rows.size(), y, step, kValueStart, arrow(-1), arrow(1), row == GraphicsRow::Defaults ? Tap::Careful : Tap::Value);
      if (hasFocus)
        DrawBox({0.25f, 0.55f, 0.95f}, (0.3f + 0.08f * std::sin(m_shown * 5)) * appears, {kLeft - 10, y, kRight + 10, y + step});
      const Color& upper = !isUsed ? kUnused : hasFocus ? kBright : kUsual;
      const Color& lower = !isUsed ? kUnused : hasFocus ? kBrightLower : kUsualLower;
      const float textY = y + (step - height) / 2;
      print(NameOf(row, m_language), kLeft, textY, height, upper, lower);
      const std::string value = m_page.ValueOf(row, m_language);
      const bool isNote = m_page.NeedsNewStart(row);
      print(value, kValue - width(value, height) / 2, textY, height, isNote ? kNote : upper, isNote ? kNote : lower);
      if (hasFocus && m_page.CanStep(row, -1))
        print("<", kValue - kArrow - width("<", height) / 2, textY, height, upper, lower);
      if (hasFocus && m_page.CanStep(row, 1))
        print(">", kValue + kArrow - width(">", height) / 2, textY, height, upper, lower);
      y += step;
    }
    hasNote = m_page.NeedsNewStart(m_page.Focus());
    explanation = hasNote ? NewStartNote(m_language) : ExplanationOf(m_page.Focus(), m_language);
  }

  constexpr float kSmall = 15;
  const std::string wrapped = m_font.Wrap(explanation, 560 * m_font.LineHeight() / kSmall);
  float lineY = kBottom + 9;
  for (std::string_view rest = wrapped; !rest.empty(); lineY += kSmall) {
    const std::string_view line = rest.substr(0, rest.find('\n'));
    print(line, 320 - width(line, kSmall) / 2, lineY, kSmall, hasNote ? kNote : kUsual, hasNote ? kNote : kUsual);
    rest.remove_prefix(std::min(line.size() + 1, rest.size()));
  }

  constexpr float kButton = 20;
  const auto text = [&](int number) {
    const auto found = m_texts.find(number);
    return found == m_texts.end() ? std::string() : found->second;
  };
  const auto addHint = [&](float left, float right, std::uint32_t button) { m_layout.hints.push_back({left - 8, kHints - 7, right + 8, kHints + kButton + 5, button}); };
  const auto drawButton = [&](const std::optional<Texture>& picture, std::uint32_t button, float x) {
    if (showsActions)
      DrawTouchPicture(ActionInMenu(button), x + kButton / 2, kHints + kButton / 2, 13, appears);
    else if (picture)
      DrawPicture(*picture, {x, kHints, x + kButton, kHints + kButton}, {0, 0, 1, 1}, appears);
  };
  if (!showsActions) { // in the app, a row is tapped, and Back is that of the system
    addHint(kLeft - 10, kLeft + 16 + width(text(kSelectText), 17), MenuButton::kA | MenuButton::kStart);
    addHint(kRight - 16 - width(text(kBackText), 17), kRight + 10, MenuButton::kB);
    drawButton(m_accept, MenuButton::kA, kLeft - 10);
    print(text(kSelectText), kLeft + 16, kHints + 1, 17, kUsual, kUsualLower);
    drawButton(m_back, MenuButton::kB, kRight + 10 - kButton);
    print(text(kBackText), kRight - 16 - width(text(kBackText), 17), kHints + 1, 17, kUsual, kUsualLower);
  }
  if (Now() == Tab::Mods && m_mods->IsOnMod()) {
    float x = 225;
    for (const auto& [button, hint] : {std::pair(&m_y, StrongerHint(m_language)), std::pair(&m_x, DeleteHint(m_language))}) {
      drawButton(*button, button == &m_y ? MenuButton::kY : MenuButton::kX, x);
      print(hint, x + 26, kHints + 1, 17, kUsual, kUsualLower);
      addHint(x, x + 26 + width(hint, 17), button == &m_y ? MenuButton::kY : MenuButton::kX);
      x += 46 + width(hint, 17);
    }
  }
  if (Now() == Tab::Worlds && m_worlds->RowCount() != 0) {
    drawButton(m_x, MenuButton::kX, 225);
    print(EraseHint(m_language), 251, kHints + 1, 17, kUsual, kUsualLower);
    addHint(225, 251 + width(EraseHint(m_language), 17), MenuButton::kX);
  }
}

} // namespace vexxed
