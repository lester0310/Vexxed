#include "menu_screen.hpp"

#include "video/picture.hpp"
#include "video/text.hpp"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>
#include <string_view>

namespace vexxed {
namespace {

constexpr char kUsualFont[] = "data\\fonts\\jinx24font.fnt";
// The folders of the languages, see LevelLinks::Language
constexpr const char* kLanguages[] = {"", "", "", "french", "german", "japanese", "spanish", "italian"};

Vector ToVector(const Widget::Color& color) {
  return {static_cast<float>(color[0]) / 255, static_cast<float>(color[1]) / 255, static_cast<float>(color[2]) / 255};
}
Color ToColor(const Widget::Color& color, float opacity) {
  return {color[0], color[1], color[2], static_cast<std::uint8_t>(std::clamp(opacity, 0.0f, 1.0f) * 255.99f)};
}

// "data\text\menu.txm" becomes "data\text\german\menu.txm".
std::string Translate(const std::string& file, int language) {
  const std::size_t slash = file.rfind('\\');
  const std::string folder = kLanguages[std::clamp(language, 0, 7)];
  return folder.empty() || slash == std::string::npos ? file : file.substr(0, slash + 1) + folder + file.substr(slash);
}

// Puts numbers in the place of codes like %2i.
std::string FillIn(const std::string& text, int number) {
  const std::size_t start = text.find('%');
  if (start == std::string::npos)
    return text;
  std::size_t end = start + 1;
  while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end])))
    ++end;
  if (end >= text.size() || (text[end] != 'i' && text[end] != 'd'))
    return text;
  const int width = std::clamp(std::atoi(text.c_str() + start + 1), 0, 20);
  char digits[32];
  std::snprintf(digits, sizeof(digits), text[start + 1] == '0' ? "%0*d" : "%*d", width, number);
  return text.substr(0, start) + digits + text.substr(end + 1);
}

} // namespace

std::unique_ptr<MenuScreen> MenuScreen::Load(const std::string& name, GameFiles& files, const ParticleEffects::Files& effectFiles, SoundPlayer* sounds,
                                             LevelLinks::SavedValues saved, int language, Host host, std::string& error) {
  std::unique_ptr<MenuScreen> screen(new MenuScreen(name, files, std::move(host)));
  screen->m_level = LinkedLevel::Load(name, [&](const std::string& file, std::string& message) { return files.Read(file, message); }, error);
  if (!screen->m_level)
    return nullptr;
  MenuScreen& self = *screen;
  self.m_widgets.emplace(*self.m_level, [&self](const Widget& widget) { return self.Write(widget); });
  static const std::vector<Matrix> kNoBones;
  self.m_reactions = std::make_unique<LevelReactions>(LevelReactions::Scene{
      *self.m_level, self.m_models, self.m_characters, self.m_solids, self.m_effects, self.m_flashes,
      [](std::size_t) -> const std::vector<Matrix>& { return kNoBones; }, [](std::size_t, const LinkedLevel::Mode&) {},
      [](const std::string&, const std::string&) {}, std::move(saved), [](std::size_t, const LinkEvent&, const Matrix&) {}, {}, {}, {}, &self});
  self.Links().SetLanguage(language);
  self.m_reactions->LoadEffects(effectFiles);
  if (sounds) {
    self.m_sounds.emplace(*sounds, true);
    for (const int number : self.m_reactions->SoundNumbers())
      if (sounds->CategoryOf(number) != SoundInfo::Category::Music)
        sounds->Load(number);
    self.m_reactions->SetSounds(&*self.m_sounds);
  }
  self.LoadPictures();
  return screen;
}

void MenuScreen::Update(float seconds, const LevelLinks::Buttons& buttons) {
  Links().SetButtons(buttons);
  m_reactions->Update(seconds, nullptr, 0.5f);
  if (m_sounds)
    m_reactions->UpdateSounds({{0, 0, 0}, {1, 0, 0}});
  m_flashes.Update(seconds);
}

void MenuScreen::EndSounds() {
  if (m_sounds)
    m_sounds->EndLevel();
}

// -- What the links ask for ------------------------------------------------------------------------------------------------

bool MenuScreen::ChangeLevels(const LevelLinks::LevelChange& change) {
  m_host.changeLevels(*this, change);
  return true;
}
void MenuScreen::ChangeWidget(std::size_t object, const LinkEvent& event) { m_widgets->Change(object, event.parameters); }
std::size_t MenuScreen::FindFocus(std::size_t object, LevelLinks::FocusWay way, float tolerance, bool goesAround) {
  return m_widgets->FindFocus(object, way, tolerance, goesAround, Links());
}
void MenuScreen::PlayMovie(std::size_t, const std::string& name, float volume) { m_host.playMovie(*this, name, volume); }
void MenuScreen::UseMemoryCard(std::size_t, const LinkEvent& event) { m_host.useMemoryCard(*this, event); }

// -- Files -----------------------------------------------------------------------------------------------------------------

// Everything that a link can show later is read now, so that the menu does not stop for a moment.
void MenuScreen::LoadPictures() {
  for (const Widget& widget : m_widgets->All()) {
    GetPicture(widget);
    GetLetters(widget.font);
  }
  for (const LinkedLevel::Object& object : m_level->objects)
    for (const LinkSet* links : {&object.links, &object.type->links.links})
      for (const Link& link : links->All())
        for (const LinkEvent& event : link.events)
          if (event.kind == EventKind::Widget && !event.parameters.Text("w_bm").empty()) {
            Widget changed;
            LinkParameters only;
            only.values.push_back({"w_bm", event.parameters.Text("w_bm"), 0});
            const std::string clean = CleanFileName(event.parameters.Text("w_bm"));
            changed.picture = clean.substr(std::min(clean.find("data\\"), clean.size()));
            GetPicture(changed);
          }
}

const Texture* MenuScreen::GetPicture(const Widget& widget) {
  if (widget.picture.empty())
    return nullptr;
  const auto load = [&](const std::string& name) -> const Texture* {
    const auto [place, isNew] = m_pictures.try_emplace(name);
    if (isNew && m_files.Has(name + "x")) { // .tga became .tgax on the disc
      std::string error;
      const auto file = m_files.Read(name + "x", error);
      if (auto texture = file ? Texture::Parse(*file, error) : std::nullopt)
        place->second = std::make_unique<Texture>(std::move(*texture));
      else
        std::fprintf(stderr, "WARNING: The picture %s is missing: %s\n", name.c_str(), error.c_str());
    }
    return place->second.get();
  };
  if (widget.isTranslated)
    if (const Texture* translated = load(Translate(widget.picture, m_reactions->Links().Language())))
      return translated;
  return load(widget.picture);
}

const MenuScreen::Letters* MenuScreen::GetLetters(const std::string& wanted) {
  const std::string name = wanted.empty() ? kUsualFont : wanted;
  const auto [place, isNew] = m_letters.try_emplace(name);
  if (isNew) {
    std::string error;
    const auto file = m_files.Read(name, error);
    auto font = file ? Font::Parse(*file, error) : std::nullopt;
    const auto picture = font ? m_files.Read(font->textureName, error) : std::nullopt;
    auto texture = picture ? Texture::Parse(*picture, error) : std::nullopt;
    if (texture)
      place->second = std::make_unique<Letters>(Letters{std::move(*font), std::move(*texture)});
    else
      std::fprintf(stderr, "WARNING: The font %s is missing: %s\n", name.c_str(), error.c_str());
  }
  return place->second.get();
}

const std::string& MenuScreen::GetText(const std::string& file, int number) {
  static const std::string kNothing;
  if (file.empty())
    return kNothing;
  const auto find = [&](const std::string& name) -> const std::string* {
    const auto [place, isNew] = m_texts.try_emplace(name);
    if (isNew && m_files.Has(name)) {
      std::string error;
      const auto contents = m_files.Read(name, error);
      if (auto texts = contents ? ParseTexts(*contents, error) : std::nullopt)
        place->second = std::move(*texts);
      else
        std::fprintf(stderr, "WARNING: The texts %s cannot be read: %s\n", name.c_str(), error.c_str());
    }
    const auto found = place->second.find(number);
    return found == place->second.end() ? nullptr : &found->second;
  };
  const std::string* text = find(Translate(file, m_reactions->Links().Language()));
  if (!text)
    text = find(file);
  return text ? *text : kNothing;
}

// CWidget::FinalText
Widgets::Writing MenuScreen::Write(const Widget& widget) {
  Widgets::Writing out;
  const LevelLinks& links = m_reactions->Links();
  out.text = widget.text.empty() ? GetText(widget.textFile, widget.textNumber + (widget.valueNumber ? links.Saved(widget.valueFile, widget.valueNumber) : 0))
                                 : TranslateEscapeSequences(widget.text);
  if (widget.insertNumber)
    out.text = FillIn(out.text, links.Saved(widget.insertFile, widget.insertNumber));
  if (const Letters* letters = out.text.empty() ? nullptr : GetLetters(widget.font))
    out.font = &letters->font;
  return out;
}

// -- Drawing ---------------------------------------------------------------------------------------------------------------

void MenuScreen::Draw(float seconds, bool everything) {
  std::vector<std::size_t> order = m_widgets->Order(Links());
  std::erase_if(order, [&](std::size_t i) { return !Links().Get(m_widgets->All()[i].object).IsDrawn(); });
  for (const std::size_t i : order)
    DrawPicture(m_widgets->All()[i]);
  // CFont::PrintString only collects the texts. They are drawn after all the pictures, so none ever covers a text.
  for (const std::size_t i : order)
    DrawText(m_widgets->All()[i]);

  // The effects are in the space of the level, of which the screen shows 64 x 48 units.
  constexpr float kHalfWidth = 32, kHalfHeight = 24, kFar = 200;
  Mtx44 projection;
  const float half = kHalfHeight * PictureShape(), side = std::max(half, kHalfWidth);
  C_MTXOrtho(projection, kHalfHeight, -kHalfHeight, -side, side, 1, 2 * kFar);
  GXSetProjection(projection, GX_ORTHOGRAPHIC);
  GXSetViewport(0, 0, kScreenWidth, kScreenHeight, 0, 1);
  GXSetScissor(0, 0, static_cast<u32>(kScreenWidth), static_cast<u32>(kScreenHeight));
  Mtx view = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, -kFar}};
  m_effects.Update(seconds, view);
  m_effects.Draw(view, 0, everything);
  for (const ScreenFlash& flash : m_flashes.Get())
    DrawColor(flash.color, flash.StrengthFrom({}));
}

// CWidget::Render
void MenuScreen::DrawPicture(const Widget& widget) {
  const LevelLinks::State& state = Links().Get(widget.object);
  const Widget::Box box = m_widgets->Place(widget, Links());
  if (widget.backgroundOpacity > 0)
    DrawBox(ToVector(widget.background), widget.backgroundOpacity * state.opacity, {box.left, box.top, box.left + box.width, box.top + box.height});
  if (const Texture* picture = GetPicture(widget)) { // CWidget::RenderSprite
    // With the number of a text, even one that does not exist, it always fills its place.
    const bool fills = !widget.text.empty() || widget.textNumber != 0 || !widget.textFile.empty();
    const auto align = [&](int how, float start, float room, float size) {
      const int wanted = fills ? 0 : how;
      if (wanted == 0)
        return std::array{start, start + room};
      const float first = start + (how == 1 ? (room - size) / 2 : how == 3 ? room - size : 0);
      return std::array{first, first + size};
    };
    const auto [left, right] = align(widget.alignX, box.left, box.width, static_cast<float>(picture->width) * state.scale[0]);
    const auto [top, bottom] = align(widget.alignY, box.top, box.height, static_cast<float>(picture->height) * state.scale[1]);
    const auto& cut = widget.cut;
    vexxed::DrawPicture(*picture, {left, top, right, bottom}, cut[0] != cut[2] ? Rectangle{cut[0], cut[1], cut[2], cut[3]} : Rectangle{0, 0, 1, 1}, state.opacity);
  }
}

// CWidget::RenderText
void MenuScreen::DrawText(const Widget& widget) {
  const Widgets::Writing writing = Write(widget);
  if (!writing.font)
    return;
  const Widget::Box box = m_widgets->Place(widget, Links());
  const float opacity = Links().Get(widget.object).opacity;
  const Letters* letters = GetLetters(widget.font);
  const auto [width, height] = Widgets::LetterSize(widget, Links());
  constexpr Widget::Color kWhite{255, 255, 255}, kUnset{};
  // Without a color below, the original takes white for all of it.
  const bool hasLower = widget.lower != kUnset;
  const Widget::Color upper = hasLower && widget.upper != kUnset ? widget.upper : kWhite;
  const float step = letters->font.LineHeight() * height;
  const auto lines = static_cast<float>(1 + std::count(writing.text.begin(), writing.text.end(), '\n'));
  const auto draw = [&](float moveX, float moveY, const Color& above, const Color& below) {
    float y = box.top + moveY;
    if (widget.alignY == 1 || widget.alignY == 3)
      y += (box.height - lines * step) / (widget.alignY == 1 ? 2.0f : 1.0f);
    std::string_view rest = writing.text;
    while (true) {
      const std::size_t end = rest.find('\n');
      const std::string_view line = rest.substr(0, end);
      float x = box.left + moveX;
      if (widget.alignX == 1 || widget.alignX == 3)
        x += (box.width - letters->font.Width(line) * width) / (widget.alignX == 1 ? 2.0f : 1.0f);
      PrintText(letters->font, letters->texture, line, x, y, {width, above, below, height});
      if (end == std::string_view::npos)
        break;
      rest.remove_prefix(end + 1);
      y += step;
    }
  };
  if (widget.shadowX != 0 || widget.shadowY != 0) {
    const Color shadow = ToColor(widget.shadow, opacity);
    draw(widget.shadowX * width, widget.shadowY * height, shadow, shadow);
  }
  draw(0, 0, ToColor(upper, opacity), ToColor(hasLower ? widget.lower : upper, opacity));
}

} // namespace vexxed
