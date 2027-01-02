#include "graphics_screen.hpp"

#include "menu/action_buttons.hpp"
#include "video/flying_camera.hpp"
#include "video/picture.hpp"
#include "video/text.hpp"
#include "video/touch_overlay.hpp"
#include "files/text_corrections.hpp"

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

constexpr float kBottom = 404; // of the rows. GCC and Visual Studio take no local name as a default argument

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
    if (const auto texts = ReadTexts(files, name, error))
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
    case Tab::Controls: return ControlsTitle(m_controls->Kind(), m_language);
    case Tab::Cheats: return CheatsTitle(m_language);
    case Tab::Mods: return ModsTitle(m_language);
    case Tab::Worlds: return WorldsTitle(m_language);
    case Tab::Help: return HelpTitle(m_language);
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
  m_taps.Restart();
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
    case Tab::Help: return m_help->SetFocus(row);
    case Tab::Disc: break;
  }
}

bool GraphicsScreen::Update(float seconds, const LevelLinks::Buttons& fromButtons, const MenuFinger* finger) {
  m_shown += seconds;
  if (m_controls && m_controls->Show(ControlsKindNow()) && Now() == Tab::Controls) {
    m_taps.Restart();
    return true; // what is pressed now was meant for the other page
  }
  const PageTaps::Wish wish = m_taps.Update(finger, m_layout, seconds);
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
  } else if (Now() == Tab::Help) {
    const auto h = m_help->Update(seconds, buttons);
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
  constexpr float kTop = 76, kHints = 455;
  // While fingers play, the rows are as high as a fingertip and scroll. 50 is about 7 mm on a phone.
  const bool isLarge = showsActions;
  constexpr float kLargeStep = 50, kLargeText = 25;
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
  m_layout.left = kLeft - 24, m_layout.right = kRight + 24; // with the bar that shows where the list is
  using Tap = PageLayout::Row::Tap;
  const auto addRow = [&](std::size_t number, float top, float step, float value, float less, float more, Tap tap) {
    m_layout.rows.push_back({number, top, top + step, value, less, more, tap});
  };
  DrawColor({0, 0, 0}, 0.55f * appears);
  DrawBox({0, 0, 0}, 0.35f * appears, {kLeft - 10, kTop, kRight + 10, kBottom});
  if (m_title && TabCount() == 1 && Now() == Tab::Graphics) {
    DrawPicture(*m_title, {220, 14, 420, 64}, {0, 0, 1, 1}, appears);
  } else {
    const bool hasTitle = !isLarge || TabCount() == 1; // else the large names of the pages are enough
    const std::string title = TitleOf(Now());
    if (hasTitle)
      print(title, 320 - width(title, 30) / 2, 16, 30, kBright, kBrightLower);
    if (TabCount() > 1) {
      const float tabY = hasTitle ? 51 : 34, most = hasTitle ? 17 : 24, above = hasTitle ? 2 : 14;
      const bool hasHint = !tapsMenus; // the names are tapped
      const std::string hint = NamesKeys() ? "Q / E" : "L / R";
      if (hasHint)
        print(hint, kLeft, tabY + (most - 13) / 2, 13, kUsual, kUsualLower);
      const float start = kLeft + (hasHint ? 60 : -10), slotW = (kRight + (hasHint ? 0 : 10) - start) / static_cast<float>(TabCount());
      for (int i = 0; i < TabCount(); ++i) {
        const float cx = start + slotW * (static_cast<float>(i) + 0.5f);
        if (i == m_tab || !hasTitle)
          DrawBox({0.25f, 0.55f, 0.95f}, (i == m_tab ? 0.35f : 0.12f) * appears, {cx - slotW * 0.47f, tabY - above, cx + slotW * 0.47f, tabY + most + above});
        m_layout.tabs.push_back({cx - slotW / 2, hasTitle ? tabY - 14 : 0, cx + slotW / 2, kTop - 1});
        const std::string tab = TitleOf(m_tabs[static_cast<std::size_t>(i)]);
        const float height = std::min(most, most * slotW * 0.88f / width(tab, most));
        print(tab, cx - width(tab, height) / 2, tabY + (most - height) / 2, height, i == m_tab ? kBright : kUsual, i == m_tab ? kBrightLower : kUsualLower);
      }
    }
  }

  // Calls `draw` for each row that is seen, with its upper edge. The list starts at `top` with row `first`, or where the finger has moved it.
  const auto forRows = [&](std::size_t count, std::size_t focus, std::size_t first, std::size_t most, float top, float step, float bottom, const auto& draw) {
    m_layout.focus = focus;
    m_layout.count = count;
    if (!isLarge) {
      for (std::size_t row = first; row < std::min(count, first + most); ++row, top += step)
        draw(row, top);
      return;
    }
    m_layout.viewTop = kTop;
    m_layout.viewBottom = bottom;
    m_layout.step = step;
    m_layout.height = static_cast<float>(count) * step;
    ClipFlatDrawing(kTop, bottom);
    for (std::size_t row = 0; row < count; ++row)
      if (const float y = kTop + static_cast<float>(row) * step - m_taps.Scroll(); y + step > kTop && y < bottom)
        draw(row, y);
    ClipFlatDrawing(0, kScreenHeight);
    if (const float view = bottom - kTop; m_layout.height > view) { // where it is
      const float part = view / m_layout.height, start = kTop + m_taps.Scroll() * part;
      DrawBox({0.6f, 0.8f, 1}, 0.55f * appears, {kRight + 12, start, kRight + 16, start + view * part});
    }
  };
  const auto drawFocus = [&](float y, float step) {
    DrawBox({0.25f, 0.55f, 0.95f}, (0.3f + 0.08f * std::sin(m_shown * 5)) * appears, {kLeft - 10, y, kRight + 10, y + step});
  };

  // The rows of a page whose list can be long. `lined`: a row with a line above it, or 0. Those before it are done at once
  const float listStep = isLarge ? kLargeStep : 29;
  const auto list = [&](std::size_t count, std::size_t focus, std::size_t lined, const auto& rowAt, std::size_t mostRows = 11, float bottom = kBottom) { // more of them scroll
    const float height = isLarge ? kLargeText : 19;
    constexpr float kWidest = kValue - 60 - kLeft;
    forRows(count, focus, focus < mostRows ? 0 : focus - mostRows + 1, mostRows, kTop + 4, listStep, bottom, [&](std::size_t row, float y) {
      ModsPage::Row shown = rowAt(row);
      const bool hasFocus = row == focus;
      addRow(row, y, listStep, kRight - 80, 0, 0, lined == 0 ? Tap::Careful : row < lined ? Tap::AtOnce : Tap::Value);
      if (hasFocus)
        drawFocus(y, listStep);
      if (row == lined && lined != 0)
        DrawBox({0.25f, 0.55f, 0.95f}, 0.5f * appears, {kLeft - 10, y - 1, kRight + 10, y});
      if (width(shown.name, height) > kWidest) {
        while (!shown.name.empty() && width(shown.name + "...", height) > kWidest)
          shown.name.pop_back();
        shown.name += "...";
      }
      const Color& upper = !shown.isOn ? kUnused : hasFocus ? kBright : kUsual;
      const Color& lower = !shown.isOn ? kUnused : hasFocus ? kBrightLower : kUsualLower;
      const float textY = y + (listStep - height) / 2;
      print(shown.name, kLeft, textY, height, upper, lower);
      print(shown.value, kRight - 34 - width(shown.value, height) / 2, textY, height, upper, lower);
    });
  };

  // The rows of the settings: a name, and a value between two arrows. Fingers find the arrows of all rows, others only those of the chosen one.
  struct Setting {
    std::string name, value;
    bool canStepDown = false, canStepUp = false;
    Tap tap = Tap::Value;
    bool isUsed = true, isNote = false;
    bool isWide = false; // the value gets all the room that is left, and smaller letters if that is not enough
  };
  const auto settings = [&](std::size_t count, std::size_t focus, std::size_t first, std::size_t most, float top, float usualStep, float usualHeight, const auto& rowAt) {
    const float step = isLarge ? kLargeStep : usualStep, height = isLarge ? kLargeText : usualHeight;
    forRows(count, focus, first, most, top, step, kBottom, [&](std::size_t number, float y) {
      const Setting row = rowAt(number);
      const bool hasFocus = number == focus;
      if (hasFocus)
        drawFocus(y, step);
      const Color& upper = !row.isUsed ? kUnused : hasFocus ? kBright : kUsual;
      const Color& lower = !row.isUsed ? kUnused : hasFocus ? kBrightLower : kUsualLower;
      const float textY = y + (step - height) / 2;
      float middle = kValue, before = kValue - kArrow, after = kValue + kArrow, size = height;
      if (row.isWide) {
        before = kLeft + width(row.name, height) + 16;
        after = kRight - 2;
        middle = (before + after) / 2;
      }
      if (row.isWide || isLarge)
        size = std::min(height, height * (after - before - 26) / std::max(width(row.value, height), 1.0f));
      const float nameHeight = std::min(height, height * (before - 15 - kLeft) / std::max(width(row.name, height), 1.0f));
      print(row.name, kLeft, y + (step - nameHeight) / 2, nameHeight, upper, lower);
      print(row.value, middle - width(row.value, size) / 2, y + (step - size) / 2, size, row.isNote ? kNote : upper, row.isNote ? kNote : lower);
      const bool hasArrows = hasFocus || isLarge, hasLess = hasArrows && row.canStepDown, hasMore = hasArrows && row.canStepUp;
      addRow(number, y, step, before - 15, hasLess ? before : 0, hasMore ? after : 0, row.tap);
      if (hasLess)
        print("<", before - width("<", height) / 2, textY, height, upper, lower);
      if (hasMore)
        print(">", after - width(">", height) / 2, textY, height, upper, lower);
    });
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
    const float rowsEnd = kTop + 4 + (isLarge ? listStep * 3.4f : listStep * kRowsWithPicture); // half a row says that there are more
    if (const std::string level = m_worlds->FocusedLevel(); level != m_pictured) {
      m_pictured = level;
      m_picture = level.empty() || !m_readPicture ? std::nullopt : m_readPicture(level);
    }
    list(m_worlds->RowCount(), m_worlds->Focus(), 0, [&](std::size_t row) { return ModsPage::Row{m_worlds->RowAt(row).name, m_worlds->RowAt(row).value, true}; }, m_picture ? kRowsWithPicture : 11, m_picture ? rowsEnd : kBottom);
    if (m_picture) { // below the rows, as large as it fits
      const float high = kBottom - 8, low = rowsEnd + 10;
      const float shape = static_cast<float>(m_picture->width) / static_cast<float>(std::max<std::uint32_t>(m_picture->height, 1));
      const float height = std::min(high - low, (kRight - kLeft) / shape), x = 320 - height * shape / 2;
      DrawPicture(*m_picture, {x, low, x + height * shape, low + height}, {0, 0, 1, 1}, appears);
    }
    explanation = m_worlds->Explanation(m_language, hasNote);
  } else if (Now() == Tab::Controls) {
    const auto& rows = m_controls->Rows();
    constexpr std::size_t kVisible = 9;
    const std::size_t shown = std::min(rows.size(), kVisible);
    const std::size_t focusIdx = m_controls->FocusIndex();
    const std::size_t first = rows.size() <= kVisible ? 0 : std::min(focusIdx > kVisible / 2 ? focusIdx - kVisible / 2 : 0, rows.size() - kVisible);
    const float step = std::min((kBottom - kTop) / static_cast<float>(shown), 36.0f), height = std::min(step * 0.65f, 22.0f);
    settings(rows.size(), focusIdx, first, shown, kTop + 8, step, height, [&](std::size_t number) {
      const ControlsRow row = rows[number];
      return Setting{NameOf(row, m_language), m_controls->ValueOf(row, m_language), m_controls->CanStep(row, -1), m_controls->CanStep(row, 1),
                     row == ControlsRow::Defaults ? Tap::Careful : Tap::Value};
    });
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
    const KeyCode flyKey = m_controlSettings ? m_controlSettings->keyFly : KeyCode::N;
    const float step = std::min((kBottom - kTop) / static_cast<float>(rows.size()), 38.0f), height = std::min(step * 0.62f, 22.0f);
    settings(rows.size(), m_cheats->FocusIndex(), 0, rows.size(), kTop + 8, step, height, [&](std::size_t number) {
      const CheatsRow row = rows[number];
      const bool isLevel = row == CheatsRow::LevelSelect; // its name can be long
      return Setting{NameOf(row, m_language, flyKey), m_cheats->ValueOf(row, m_language), m_cheats->CanStep(row, -1), m_cheats->CanStep(row, 1),
                     isLevel || row == CheatsRow::DisableAll ? Tap::Careful : Tap::Value, true, false, isLevel};
    });
    explanation = ExplanationOf(m_cheats->Focus(), m_language, flyKey);
  } else if (Now() == Tab::Help) {
    const auto& rows = m_help->Rows();
    settings(rows.size(), m_help->FocusIndex(), 0, rows.size(), kTop + 8, 38, 22, [&](std::size_t number) {
      const HelpRow row = rows[number];
      const bool isSwitch = m_help->CanStep(row);
      return Setting{m_help->NameOf(row, m_language), m_help->ValueOf(row, m_language), isSwitch, isSwitch, isSwitch ? Tap::Value : Tap::Careful};
    });
    explanation = m_help->Explanation(m_language, hasNote);
  } else {
    const auto& rows = m_page.Rows();
    const float step = (kBottom - kTop) / static_cast<float>(rows.size()), height = step * 0.92f;
    settings(rows.size(), m_page.FocusIndex(), 0, rows.size(), kTop, step, height, [&](std::size_t number) {
      const GraphicsRow row = rows[number];
      return Setting{NameOf(row, m_language), m_page.ValueOf(row, m_language), m_page.CanStep(row, -1), m_page.CanStep(row, 1),
                     row == GraphicsRow::Defaults ? Tap::Careful : Tap::Value, m_page.IsUsed(row), m_page.NeedsNewStart(row)};
    });
    hasNote = m_page.NeedsNewStart(m_page.Focus());
    explanation = hasNote ? NewStartNote(m_language) : ExplanationOf(m_page.Focus(), m_language);
  }

  const float small = isLarge && tapsMenus ? 20 : 15; // without hints there is room for large letters
  const std::string wrapped = m_font.Wrap(explanation, 560 * m_font.LineHeight() / small);
  float lineY = kBottom + 9;
  for (std::string_view rest = wrapped; !rest.empty(); lineY += small) {
    const std::string_view line = rest.substr(0, rest.find('\n'));
    print(line, 320 - width(line, small) / 2, lineY, small, hasNote ? kNote : kUsual, hasNote ? kNote : kUsual);
    rest.remove_prefix(std::min(line.size() + 1, rest.size()));
  }

  constexpr float kButton = 20;
  const auto text = [&](int number) {
    const auto found = m_texts.find(number);
    return found == m_texts.end() ? std::string() : found->second;
  };
  const auto addHint = [&](float left, float right, std::uint32_t button) { m_layout.hints.push_back({left - 8, kHints - 7, right + 8, kHints + kButton + 5, button}); };
  const auto drawButton = [&](const std::optional<Texture>& picture, std::uint32_t button, float x) {
    if (tapsMenus)
      DrawTouchPicture(ActionInMenu(button), x + kButton / 2, kHints + kButton / 2, 13, appears);
    else if (picture)
      DrawPicture(*picture, {x, kHints, x + kButton, kHints + kButton}, {0, 0, 1, 1}, appears);
  };
  if (!tapsMenus) { // in the app, a row is tapped, and Back is that of the system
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
