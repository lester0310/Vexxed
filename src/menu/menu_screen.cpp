#include "menu_screen.hpp"

#include "menu/action_buttons.hpp"
#include "menu/touch_texts.hpp"
#include "menu/made_words.hpp"
#include "mods/load_model.hpp"
#include "video/picture.hpp"
#include "video/lights.hpp"
#include "video/text.hpp"
#include "video/touch_overlay.hpp"
#include "files/text_corrections.hpp"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include <string_view>

namespace vexxed {
namespace {

constexpr float kLessonRadius = 13; // of the pictures for fingers in the box of a lesson
constexpr char kUsualFont[] = "data\\fonts\\jinx24font.fnt", kAstaranFont[] = "data\\fonts\\astaran24font.fnt";

Vector ToVector(const Widget::Color& color) {
  return {static_cast<float>(color[0]) / 255, static_cast<float>(color[1]) / 255, static_cast<float>(color[2]) / 255};
}
Color ToColor(const Widget::Color& color, float opacity) {
  return {color[0], color[1], color[2], static_cast<std::uint8_t>(std::clamp(opacity, 0.0f, 1.0f) * 255.99f)};
}

// CTextSubstitution::Apply: puts numbers in the place of a named marker (w_subm) or printf codes like %2i.
std::string FillIn(const std::string& text, int number, const std::string& marker) {
  if (!marker.empty()) {
    const std::size_t at = text.find(marker);
    if (at == std::string::npos)
      return text;
    return text.substr(0, at) + std::to_string(number) + text.substr(at + marker.size());
  }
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
                                             LevelLinks::SavedValues saved, int language, Host host, const Prepare& prepare, std::string& error) {
  std::unique_ptr<MenuScreen> screen(new MenuScreen(name, files, std::move(host)));
  screen->m_level = LinkedLevel::Load(name, [&](const std::string& file, std::string& message) { return files.Read(file, message); }, error);
  if (!screen->m_level)
    return nullptr;
  if (prepare)
    prepare(*screen->m_level);
  MenuScreen& self = *screen;
  self.m_widgets.emplace(*self.m_level, [&self](const Widget& widget) { return self.Write(widget); });
  self.LoadModels();
  self.m_reactions = std::make_unique<LevelReactions>(LevelReactions::Scene{
      *self.m_level, self.m_models, self.m_characters, self.m_solids, self.m_effects, self.m_flashes,
      [&self](std::size_t character) -> const std::vector<Matrix>& { return self.m_movements[character].bones; },
      [&self](std::size_t character, const LinkedLevel::Mode& mode) { self.ChangeMode(character, mode); },
      [](const std::string&, const std::string&) {}, std::move(saved), [](std::size_t, const LinkEvent&, const Matrix&) {}, {}, {}, {}, {}, &self});
  self.m_shown = {&*self.m_level, self.m_reactions.get()};
  self.Links().SetLanguage(language);
  for (std::size_t i = 0; i < self.m_characterObjects.size(); ++i)
    self.m_reactions->AddCharacters(i, self.m_characterObjects[i]);
  self.m_reactions->LoadEffects(effectFiles);
  if (sounds) {
    self.m_sounds.emplace(*sounds, true);
    sounds->SetLanguage(language);
    for (const int number : self.m_reactions->SoundNumbers())
      if (sounds->CategoryOf(number) != SoundInfo::Category::Music)
        sounds->Load(number);
    self.m_reactions->SetSounds(&*self.m_sounds);
  }
  self.LoadPictures();
  for (std::size_t i = 0; i < self.m_level->objects.size(); ++i) {
    const LinkedLevel::Object& object = self.m_level->objects[i];
    if (!TextIterator::IsOne(object.type->code) || !object.type->widget)
      continue;
    TextIterator& iterator = self.m_iterators[i];
    if (const TextPart* settings = object.type->widget->Find("actor_variables"))
      iterator.Apply(*settings);
    if (object.widget)
      iterator.Apply(*object.widget);
    iterator.Start([&self](const std::string& file) { return self.NumbersOf(file); });
  }
  return screen;
}

std::unique_ptr<MenuScreen> MenuScreen::ForLevel(const LinkedLevel& level, LevelReactions& reactions, GameFiles& files) {
  const auto isScreen = [](const LinkedLevel::Object& object) { return SameName(object.type->code, "Widget: screen proxy"); };
  if (std::none_of(level.objects.begin(), level.objects.end(), isScreen))
    return nullptr;
  std::unique_ptr<MenuScreen> screen(new MenuScreen("", files, {}));
  MenuScreen& self = *screen;
  self.m_shown = {&level, &reactions};
  self.m_widgets.emplace(level, [&self](const Widget& widget) { return self.Write(widget); });
  if (self.m_widgets->All().empty())
    return nullptr;
  self.LoadPictures();
  self.m_files = nullptr; // they are only open while the level is loaded
  return screen;
}

std::uint32_t MenuScreen::Feel(const MenuFinger* finger) { return m_taps.Update(finger, *m_widgets, Links(), m_reactions->ForLinks()); }

LevelLinks::Buttons MenuScreen::Adapt(const LevelLinks::Buttons& buttons) {
  return WithBackThatKeeps(WithoutNeedlessStart(buttons, Links()), *m_widgets, Links());
}

void MenuScreen::Update(float seconds, const LevelLinks::Buttons& buttons) {
  Links().SetButtons(buttons);
  m_reactions->Update(seconds, nullptr, 0.5f);
  if (m_sounds)
    m_reactions->UpdateSounds({{0, 0, 0}, {1, 0, 0}});
  m_flashes.Update(seconds);
  MoveCharacters(seconds);
  ChangeLetters(seconds);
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
std::string MenuScreen::AskIterator(std::size_t object, std::size_t from, std::string_view name) {
  const auto found = m_iterators.find(object);
  if (found == m_iterators.end())
    return {};
  const TextIterator::Answer answer = found->second.Hear(name, [this](const std::string& file) { return NumbersOf(file); });
  if (answer.text != 0)
    m_widgets->SetText(from, found->second.File(), answer.text);
  return std::string(answer.tell);
}

// AdjustCreditTextTimer
float MenuScreen::ReadingTime(std::size_t widget) {
  constexpr float kLettersPerSecond = 20;
  const Widget* const found = m_widgets->Find(widget);
  return found ? static_cast<float>(Write(*found).text.size()) / kLettersPerSecond : 0;
}

void MenuScreen::PlayMovie(std::size_t, const std::string& name, float volume) { m_host.playMovie(*this, name, volume); }
void MenuScreen::PauseMovie(bool paused) {
  if (m_host.pauseMovie)
    m_host.pauseMovie(paused);
}
void MenuScreen::SetSoundMode(int mode) {
  if (m_host.setSoundMode)
    m_host.setSoundMode(mode);
}
void MenuScreen::UseMemoryCard(std::size_t, const LinkEvent& event) { m_host.useMemoryCard(*this, event); }

// -- Files -----------------------------------------------------------------------------------------------------------------

// Everything that a link can show later is read now, so that the menu does not stop for a moment.
void MenuScreen::LoadPictures() {
  for (const Widget& widget : m_widgets->All()) {
    GetPicture(widget);
    GetText(widget.textFile, 0);
    GetLetters(widget.font);
    if (widget.isAstaran)
      GetLetters(kAstaranFont);
  }
  const auto nameOf = [](const std::string& text) {
    const std::string clean = CleanFileName(text);
    return clean.substr(std::min(clean.find("data\\"), clean.size()));
  };
  for (const LinkedLevel::Object& object : m_shown.level->objects)
    for (const LinkSet* links : {&object.links, &object.type->links.links})
      for (const Link& link : links->All())
        for (const LinkEvent& event : link.events) {
          if (event.kind != EventKind::Widget)
            continue;
          Widget changed;
          changed.picture = nameOf(event.parameters.Text("w_bm"));
          GetPicture(changed);
          if (const std::string file = nameOf(event.parameters.Text("w_tmf")); !file.empty())
            GetText(file, 0);
          if (const std::string font = nameOf(event.parameters.Text("w_fon")); !font.empty())
            GetLetters(font);
        }
}

// Only the hearts of the menus where the player chooses one, and Darby's head, are more than widgets. All hearts look the same and
// beat together.
void MenuScreen::LoadModels() {
  std::map<std::string, std::size_t> numbers;
  for (std::size_t i = 1; i < m_level->objects.size(); ++i) {
    const LinkedLevel::Object& object = m_level->objects[i];
    if (!object.type->isCharacter || object.type->widget)
      continue;
    const std::string& name = object.type->model;
    const auto [place, isNew] = numbers.try_emplace(name, m_characters.size());
    if (isNew) {
      std::string error;
      TextureCache textures;
      auto loaded = LoadSkinnedModel(*m_files, name, textures, error);
      if (!loaded) {
        std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
        numbers.erase(place);
        continue;
      }
      PlacedCharacter placed;
      placed.character = std::move(loaded->character);
      placed.textures = std::move(loaded->textures);
      placed.Rest();
      Movement movement;
      if (loaded->targets)
        movement.face.emplace(std::move(*loaded->targets));
      m_characters.push_back(std::move(placed));
      m_movements.push_back(std::move(movement));
      if (!object.type->modes.empty())
        ChangeMode(m_characters.size() - 1, object.type->modes[0]);
      m_characterObjects.emplace_back();
    }
    m_characterObjects[place->second].push_back(i);
  }
}

void MenuScreen::ChangeMode(std::size_t character, const LinkedLevel::Mode& mode) {
  Movement& movement = m_movements[character];
  std::string error;
  const auto file = m_files->Read(mode.animation, error);
  auto animation = file ? Animation::Parse(*file, error) : std::nullopt;
  if (!animation || animation->bones != m_characters[character].character.bones.size())
    return;
  movement.animation = std::move(animation);
  movement.speed = mode.speed;
  movement.repeats = mode.repeats;
  movement.time = 0;
  if (movement.face)
    movement.clip = FaceClip::Load({mode.expressions, {}}, movement.face->Targets(), [this](const std::string& name, std::string& message) { return m_files->Read(name, message); },
                                   [](const std::string& message) { std::fprintf(stderr, "WARNING: an expression is missing: %s\n", message.c_str()); });
}

void MenuScreen::MoveCharacters(float seconds) {
  for (std::size_t i = 0; i < m_characters.size(); ++i) {
    Movement& movement = m_movements[i];
    if (!movement.animation)
      continue;
    const float length = movement.animation->Length(), before = movement.time, after = before + seconds * movement.speed;
    movement.time = movement.repeats ? std::fmod(after, length) : std::min(after, length);
    if (movement.face)
      movement.face->Update(movement.clip, before, movement.time, length, seconds);
    movement.bones = PoseBones(m_characters[i].character, *movement.animation, movement.time);
    m_characters[i].Move(movement.bones, movement.face ? &*movement.face : nullptr);
  }
}

// CAstaniTranslatingText::Update and Render
void MenuScreen::ChangeLetters(float seconds) {
  constexpr float kDuration = 0.77f;
  for (const Widget& widget : m_widgets->All()) {
    if (!widget.isAstaran)
      continue;
    Translation& translation = m_translations[widget.object];
    translation.progress = std::min(translation.progress + seconds / kDuration, 1.0f);
    if (std::string text = Write(widget).text; text != translation.text)
      translation = {std::move(text), 0};
  }
}

const Texture* MenuScreen::GetPicture(const Widget& widget) {
  if (widget.picture.empty())
    return nullptr;
  const auto load = [&](const std::string& name) -> const Texture* {
    const auto [place, isNew] = m_pictures.try_emplace(name);
    const auto read = [&](const std::string& other) {
      std::string error;
      const auto file = m_files->Read(other + "x", error);
      return file ? Texture::Parse(*file, error) : std::nullopt;
    };
    if (isNew && m_files && m_host.words && IsMadeWord(name) && !m_files->IsFromMod(name + "x"))
      if (Texture word = m_host.words->Sharpen(name, {}, read); word.width != 0)
        place->second = std::make_unique<Texture>(std::move(word));
    if (isNew && !place->second && m_files && m_files->Has(name + "x")) { // .tga became .tgax on the disc
      std::string error;
      const auto file = m_files->Read(name + "x", error);
      if (auto texture = file ? Texture::Parse(*file, error) : std::nullopt)
        place->second = std::make_unique<Texture>(m_host.words && SharpWords::IsWord(name, *texture) ? m_host.words->Sharpen(name, *texture, read) : std::move(*texture));
      else
        std::fprintf(stderr, "WARNING: The picture %s is missing: %s\n", name.c_str(), error.c_str());
    }
    return place->second.get();
  };
  if (widget.isTranslated)
    if (const Texture* translated = load(TranslatedName(widget.picture, m_shown.reactions->Links().Language())))
      return translated;
  return load(widget.picture);
}

const MenuScreen::Letters* MenuScreen::GetLetters(const std::string& wanted) {
  const std::string name = wanted.empty() ? kUsualFont : wanted;
  const auto [place, isNew] = m_letters.try_emplace(name);
  if (isNew && m_files) {
    std::string error;
    const auto file = m_files->Read(name, error);
    auto font = file ? Font::Parse(*file, error) : std::nullopt;
    const auto picture = font ? m_files->Read(font->textureName, error) : std::nullopt;
    auto texture = picture ? Texture::Parse(*picture, error) : std::nullopt;
    if (texture)
      place->second = std::make_unique<Letters>(Letters{std::move(*font), SharpWords::SharpenLetters(*texture)});
    else
      std::fprintf(stderr, "WARNING: The font %s is missing: %s\n", name.c_str(), error.c_str());
  }
  return place->second.get();
}

const GameTexts& MenuScreen::GetTexts(const std::string& file) {
  const auto [place, isNew] = m_texts.try_emplace(file);
  if (isNew && m_files && m_files->Has(file)) {
    std::string error;
    if (auto texts = ReadTexts(*m_files, file, error))
      place->second = std::move(*texts);
    else
      std::fprintf(stderr, "WARNING: The texts %s cannot be read: %s\n", file.c_str(), error.c_str());
  }
  return place->second;
}

std::vector<int> MenuScreen::NumbersOf(const std::string& file) {
  GameTexts all = GetTexts(file);
  const GameTexts& translated = GetTexts(TranslatedName(file, m_shown.reactions->Links().Language()));
  all.insert(translated.begin(), translated.end());
  std::vector<int> numbers;
  for (const auto& text : all)
    numbers.push_back(text.first);
  return numbers;
}

const std::string& MenuScreen::GetText(const std::string& file, int number) {
  static const std::string kNothing;
  if (file.empty())
    return kNothing;
  const auto find = [&](const std::string& name) -> const std::string* {
    const GameTexts& texts = GetTexts(name);
    const auto found = texts.find(number);
    return found == texts.end() ? nullptr : &found->second;
  };
  if (showsActions) {
    m_touchText = TouchText(file, number, m_shown.reactions->Links().Language());
    if (!m_touchText.empty())
      return m_touchText;
  }
  const std::string* text = find(TranslatedName(file, m_shown.reactions->Links().Language()));
  if (!text)
    text = find(file);
  return text ? *text : kNothing;
}

// CWidget::FinalText
Widgets::Writing MenuScreen::Write(const Widget& widget) {
  Widgets::Writing out;
  const LevelLinks& links = m_shown.reactions->Links();
  out.text = widget.text.empty() ? GetText(widget.textFile, widget.textNumber + (widget.valueNumber ? links.Saved(widget.valueFile, widget.valueNumber) : 0))
                                 : TranslateEscapeSequences(widget.text);
  for (const Widget::Substitution& sub : widget.substitutions)
    if (sub.number)
      out.text = FillIn(out.text, links.Saved(sub.file, sub.number), sub.marker);
  if (const Letters* letters = out.text.empty() ? nullptr : GetLetters(widget.font))
    out.font = &letters->font;
  return out;
}

// -- Drawing ---------------------------------------------------------------------------------------------------------------

void MenuScreen::Draw(float seconds, bool everything) {
  std::vector<std::size_t> order = m_widgets->Order(Links());
  std::erase_if(order, [&](std::size_t i) { return !Links().Get(m_widgets->All()[i].object).IsDrawn(); });
  if (tapsMenus) {
    const std::vector<std::size_t> hints = FindNeedlessHints(*m_widgets, Links());
    std::erase_if(order, [&](std::size_t i) { return std::find(hints.begin(), hints.end(), m_widgets->All()[i].object) != hints.end(); });
  }
  // As in CLevel::Render: first the objects of the level and the effects, then the pictures. So a glow lies behind a picture.
  if (m_reactions) { // else they belong to the level
    // They are in the space of the level, of which the screen shows 64 x 48 units.
    constexpr float kHalfWidth = 32, kHalfHeight = 24, kFar = 200;
    Mtx44 projection;
    const float half = kHalfHeight * PictureShape(), side = std::max(half, kHalfWidth);
    C_MTXOrtho(projection, kHalfHeight, -kHalfHeight, -side, side, 1, 2 * kFar);
    Mtx view = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, -kFar}};
    GXSetProjection(projection, GX_ORTHOGRAPHIC);
    UseWholeScreen();
    if (!m_characters.empty()) {
      ClearDepth(); // the world behind it has another camera
      GXSetProjection(projection, GX_ORTHOGRAPHIC);
      SetLights(Links().Lights(), view);
      DrawModels({}, m_characters, view, 0, true); // everything: the camera has no depth, so nothing is outside
    }
    m_effects.Update(seconds, view);
    m_effects.Draw(view, 0, everything);
  }
  for (const std::size_t i : order)
    DrawPicture(m_widgets->All()[i]);
  // CFont::PrintString only collects the texts. They are drawn after all the pictures, so none ever covers a text.
  for (const std::size_t i : order)
    DrawText(m_widgets->All()[i]);
  for (const ScreenFlash& flash : m_flashes.Get())
    DrawColor(flash.color, flash.StrengthFrom({}));
}

void MenuScreen::DrawTapToStart(const Widget::Box& box, float opacity) {
  const std::string text = TapToStart(Links().Language());
  const Letters* const letters = GetLetters("");
  if (!letters)
    return;
  constexpr float kHeight = 30;
  const float scale = kHeight / letters->font.LineHeight(), x = box.left + (box.width - letters->font.Width(text) * scale) / 2, y = box.top + (box.height - kHeight) / 2;
  const Color shadow = ToColor({0, 0, 0}, opacity);
  PrintText(letters->font, letters->texture, text, x + 2, y + 2, {scale, shadow, shadow, scale});
  PrintText(letters->font, letters->texture, text, x, y, {scale, ToColor({255, 255, 255}, opacity), ToColor({255, 200, 60}, opacity), scale});
}

float MenuScreen::LessonLabelWidth(const Widget& label) {
  constexpr float kSpace = 6;
  const float left = m_widgets->Place(label, Links()).left;
  float first = 0;
  for (const Widget& widget : m_widgets->All()) {
    if (!Links().Get(widget.object).IsDrawn() || !FindLessonPicture(m_shown.level->objects[widget.object].name, widget.picture))
      continue;
    const Widget::Box box = m_widgets->Place(widget, Links());
    const float start = box.left + box.width / 2 - (showsActions ? kLessonRadius : box.width / 2);
    if (start > left && (first == 0 || start < first))
      first = start;
  }
  return first == 0 ? 0 : first - kSpace - left;
}

std::optional<TouchButton> MenuScreen::TaughtSlide() const {
  for (const Widget& widget : m_widgets->All())
    if (const LevelLinks::State& state = m_shown.reactions->Links().Get(widget.object); state.IsDrawn() && state.opacity > 0.5f)
      if (const auto lesson = FindLessonPicture(m_shown.level->objects[widget.object].name, widget.picture))
        if (const auto slide = SlideIn(kLessonTexts, lesson->number))
          return slide;
  return std::nullopt;
}

// CWidget::Render
void MenuScreen::DrawPicture(const Widget& widget) {
  const LevelLinks::State& state = Links().Get(widget.object);
  Widget::Box box = m_widgets->Place(widget, Links());
  // A strip that goes past both sides of a 4:3 screen, as the panels of the pause menu, goes past those of a wider one too.
  if (box.left < 0 && box.left + box.width > kScreenWidth && box.height < kScreenHeight / 2) {
    box.left -= SideWidth();
    box.width += 2 * SideWidth();
  }
  if (widget.backgroundOpacity > 0)
    DrawBox(ToVector(widget.background), widget.backgroundOpacity * state.opacity, {box.left, box.top, box.left + box.width, box.top + box.height});
  if (tapsMenus && widget.picture.find("\\pressstart_") != std::string::npos)
    return DrawTapToStart(box, state.opacity);
  if (tapsMenus && widget.picture.find("\\button-") != std::string::npos) // the second line of "Press Start" on the PlayStation 2
    return;
  const std::string& name = m_shown.level->objects[widget.object].name;
  const auto lesson = FindLessonPicture(name, widget.picture);
  if (const bool isSlide = IsSlideSign(name); showsActions && (lesson || isSlide)) {
    constexpr float kSignRadius = 9;
    const float moved = isSlide && widget.picture.ends_with("comma.tga") ? 3.0f : 0.0f; // a comma stands closer to the first picture
    return DrawTouchPicture(isSlide ? ActionPicture(TouchSign::Right) : ActionInText(kLessonTexts, lesson->number, lesson->button),
                            box.left + box.width / 2 + moved, box.top + box.height / 2, isSlide ? kSignRadius : kLessonRadius, state.opacity);
  }
  const Texture* picture = GetPicture(widget);
  if (const int button = lesson ? PictureInText(m_files->Main().MadeFor(), kLessonTexts, lesson->number, lesson->button, false) : 0; lesson && button != lesson->button) {
    Widget other = widget; // the controller has it on another button
    other.picture = "data\\textures\\onscreengraphics\\fonts\\button" + std::to_string(button + 1) + ".tga";
    if (const Texture* const found = GetPicture(other))
      picture = found;
  }
  if (const std::uint32_t button = picture && (m_level ? tapsMenus : showsActions) ? MenuButtonOn(widget.picture) & ~(MenuButton::kUp | MenuButton::kDown) : 0; button != 0) {
    const float middleX = box.left + box.width / 2, middleY = box.top + box.height / 2;
    constexpr float kRadius = 14; // like in the texts, whatever size the picture on the disc has
    DrawTouchPicture(m_level ? ActionInMenu(button) : ActionInLevel(), middleX, middleY, kRadius, state.opacity);
  } else if (picture) { // CWidget::RenderSprite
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

void MenuScreen::DrawText(const Widget& widget) {
  if (!widget.isAstaran)
    return DrawText(widget, widget.font, Links().Get(widget.object).opacity);
  const float progress = m_translations[widget.object].progress;
  if (progress < 1)
    DrawText(widget, kAstaranFont, 1 - progress);
  if (progress > 0)
    DrawText(widget, "", progress);
}

// CWidget::RenderText
void MenuScreen::DrawText(const Widget& widget, const std::string& font, float opacity) {
  const Widgets::Writing writing = Write(widget);
  const Letters* letters = writing.text.empty() ? nullptr : GetLetters(font);
  if (!letters)
    return;
  const Widget::Box box = m_widgets->Place(widget, Links());
  auto [width, height] = Widgets::LetterSize(widget, Links());
  const bool isOriginal = !showsActions && Links().Language() <= 2; // the English words fit as they are
  if (const std::string& name = m_shown.level->objects[widget.object].name; !isOriginal && IsLessonLabel(name)) {
    if (const float room = LessonLabelWidth(widget), wanted = letters->font.Width(writing.text) * width; room > 0 && wanted > room)
      width *= room / wanted, height *= room / wanted;
  } else if (!isOriginal && IsLessonDown(name)) {
    return;
  }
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
