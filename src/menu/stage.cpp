#include "stage.hpp"

#include "game/level_links.hpp"
#include "menu/action_buttons.hpp"
#include "menu/touch_texts.hpp"
#include "menu/level_name.hpp"
#include "menu/sharp_words.hpp"

#include "video/picture.hpp"
#include "video/text.hpp"
#include "video/touch_overlay.hpp"
#include "files/text_corrections.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace vexxed {
namespace {

constexpr char kPictures[] = "data\\textures\\onscreengraphics\\";

} // namespace

std::optional<Stage::Letters> Stage::LoadLetters(GameFiles& files, const std::string& name, std::string& error) {
  const auto file = files.Read(name, error);
  auto font = file ? Font::Parse(*file, error) : std::nullopt;
  auto texture = font ? LoadPicture(files, font->textureName, error) : std::nullopt;
  return texture ? std::optional(Letters{std::move(*font), SharpWords::SharpenLetters(*texture)}) : std::nullopt;
}

std::optional<Texture> Stage::LoadPicture(GameFiles& files, const std::string& name, std::string& error) {
  const auto file = files.Read(name, error);
  return file ? Texture::Parse(*file, error) : std::nullopt;
}

std::unique_ptr<Stage> Stage::Load(GameFiles& files, const std::set<std::string>& textFiles, int language, std::string& error) {
  const std::string pictures = kPictures;
  auto letters = LoadLetters(files, "data\\fonts\\jinx24font.fnt", error);
  auto old = letters ? LoadLetters(files, "data\\fonts\\astaran24font.fnt", error) : std::nullopt;
  auto box = old ? LoadPicture(files, pictures + "textbox.tgax", error) : std::nullopt;
  auto bar = box ? LoadPicture(files, pictures + "letterboxpane.bmpx", error) : std::nullopt;
  if (!bar)
    return nullptr;
  std::unique_ptr<Stage> stage(new Stage(std::move(*letters), std::move(*old), std::move(*box), std::move(*bar)));
  stage->m_language = language;
  stage->m_disc = files.Main().MadeFor();
  for (std::size_t i = 0; i < stage->m_buttons.size(); ++i)
    if (!(stage->m_buttons[i] = LoadPicture(files, pictures + "fonts\\button" + std::to_string(i + 1) + ".tgax", error)))
      std::fprintf(stderr, "WARNING: The picture of button %zu is missing: %s\n", i + 1, error.c_str());
  std::set<std::string> all = textFiles;
  all.insert(LevelName::kTexts);
  for (const std::string& file : all)
    for (const std::string& name : std::set<std::string, std::greater<>>{TranslatedName(file, language), file}) {
      std::string problem;
      if (auto texts = ReadTexts(files, name, problem))
        stage->m_texts[file].push_back(std::move(*texts));
      else
        std::fprintf(stderr, "WARNING: The texts %s cannot be read: %s\n", name.c_str(), problem.c_str());
    }
  return stage;
}

std::string Stage::FindText(const std::string& file, int number) const {
  if (const auto languages = m_texts.find(file); languages != m_texts.end())
    for (const GameTexts& texts : languages->second)
      if (const auto found = texts.find(number); found != texts.end())
        return found->second;
  return {};
}

// CLinkEventToDisplayJinxMessage::Apply and CHudLinkEvent::Apply
void Stage::Handle(std::size_t object, const LinkEvent& event) {
  const LinkParameters& parameters = event.parameters;
  if (event.kind == EventKind::Hud) {
    const std::uint32_t actions = parameters.Bits("a");
    m_wantsBars = (m_wantsBars || (actions & 1) != 0) && (actions & 2) == 0;
    return;
  }
  if (event.kind != EventKind::VexxMessage)
    return;
  Message message;
  message.seconds = static_cast<float>(std::clamp(parameters.Number("t"), -1.0, 1000.0));
  if (message.seconds < 0)
    return m_messages.Clear();
  const std::string own = parameters.Text("vm_t");
  if (!own.empty()) {
    message.text = TranslateEscapeSequences(own);
  } else if (const std::string file = LevelLinks::SavedName(parameters.Text("w_tmf")); !file.empty()) {
    message.file = file;
    message.number = parameters.Integer("w_tmn");
    if (showsActions)
      message.text = TouchText(file, message.number, m_language);
    message.pausesStartPages = !message.text.empty();
    if (message.pausesStartPages && !m_lessons.insert(message.number).second)
      message.text = ShortTouchText(message.text);
    if (message.text.empty())
      message.text = FindText(file, message.number);
  }
  if (message.text.empty())
    return;
  const auto color = [&](std::string_view name) {
    const std::uint32_t bits = parameters.Bits(name);
    return Message::Color{static_cast<std::uint8_t>(bits), static_cast<std::uint8_t>(bits >> 8), static_cast<std::uint8_t>(bits >> 16)};
  };
  message.upper = color("vm_fc");
  message.lower = parameters.Integer("vm_b") != 0 ? color("vm_bc") : message.upper;
  message.listener = object;
  message.needsButton = parameters.Integer("dctl") != 0;
  message.isFast = parameters.Integer("fast") != 0;
  message.canBeReplaced = parameters.Integer("intr") != 0;
  message.hasPages = message.pausesStartPages || parameters.Integer("autp") != 0;
  m_messages.Add(message);
}

std::vector<Messages::Told> Stage::Update(float seconds, const Messages::Buttons& buttons) {
  constexpr float kBarTime = 1.1f;
  m_seconds += seconds;
  m_bars = std::clamp(m_bars + (m_wantsBars ? seconds : -seconds) / kBarTime, 0.0f, 1.0f);
  return m_messages.Update(seconds, buttons);
}

// The place and the letters are from the files of the two widgets. In a wide window it stays at the right edge.
void Stage::DrawName(float side) const {
  const auto writings = LevelName::At(m_seconds);
  const std::string text = writings.empty() ? std::string() : !m_title.empty() ? m_title : FindText(LevelName::kTexts, LevelName::TextNumber(m_world));
  if (text.empty())
    return;
  constexpr float kRight = 585, kWidth = 1.2f, kHeight = 1.4f, kShadow = 3;
  const float kMiddle = m_nameIsLower ? 150 : 60;
  for (const LevelName::Writing& writing : writings) {
    const Letters& letters = writing.isAstaran ? m_oldLetters : m_letters;
    const float height = kHeight * writing.height;
    const float x = kRight + side - letters.font.Width(text) * kWidth, y = kMiddle - letters.font.LineHeight() * height / 2;
    const auto opacity = static_cast<std::uint8_t>(std::lround(writing.opacity * 255));
    const Color black{0, 0, 0, opacity}, white{255, 255, 255, opacity};
    PrintText(letters.font, letters.texture, text, x + kShadow * kWidth, y + kShadow * height, {kWidth, black, black, height});
    PrintText(letters.font, letters.texture, text, x, y, {kWidth, white, white, height});
  }
}

void Stage::Draw() const {
  const float side = std::max((PictureShape() * kScreenHeight - kScreenWidth) / 2, 0.0f) + 1; // what a wide window shows more
  DrawName(side - 1);
  if (m_showsBars && m_bars > 0) { // CLetterBoxBars::Render
    constexpr float kUpper = 0.21f * kScreenHeight, kLower = 0.26f * kScreenHeight, kBottom = 1.01f * kScreenHeight;
    const float in = (1 - std::cos(m_bars * 3.14159265f)) / 2;
    const auto draw = [&](float top, float height) { DrawPicture(m_bar, {-side, top, kScreenWidth + side, top + height}, {0, 0, 1, 1}, m_bars); };
    draw((in - 1) * kUpper, kUpper);
    draw(kBottom - in * kLower, kLower);
  }
  if (const float box = m_messages.Box(); box > 0) { // CDialogBackground::Render
    constexpr float kMiddleX = 0.4f * kScreenWidth, kFrom = 1.3f * kScreenHeight, kTo = 0.863f * kScreenHeight;
    const float width = static_cast<float>(m_box.width) * 1.3f, height = static_cast<float>(m_box.height) * 0.8f;
    const float left = kMiddleX - width / 2, top = kFrom + (kTo - kFrom) * box - height / 2;
    const float right = left + width;
    if (SideWidth() < 0.5f) {
      DrawPicture(m_box, {left, top, right, top + height});
      if (left > -side) { // the box has no left end, because a 4:3 screen does not show it. A mirrored part goes on there.
        const float more = left + side;
        DrawPicture(m_box, {left - more, top, left, top + height}, {more / width, 0, 0, 1}, 1);
      }
    } else { // a wider window shows both ends: the box is in the middle, and its left end is the right one, mirrored
      constexpr float kCentre = kScreenWidth / 2;
      const float part = 1 - (right - kCentre) / width;
      DrawPicture(m_box, {kCentre, top, right, top + height}, {part, 0, 1, 1}, 1);
      DrawPicture(m_box, {kScreenWidth - right, top, kCentre, top + height}, {1, 0, part, 1}, 1);
    }
  }
  if (const Message* const message = m_messages.Now())
    DrawMessage(*message);
}

std::array<float, 2> Stage::TextCorner() const {
  // A little more from Darby's head than in the original, where it covers the first letters when it leans.
  constexpr float kClearOfHead = 16;
  return {0.25f * kScreenWidth + kClearOfHead, (1.2f + (0.78f - 1.2f) * m_messages.Slide()) * kScreenHeight};
}

// Each answer begins with the picture of its button and goes on to the next one, or to the end of its line.
std::vector<TouchAnswer> Stage::Answers() const {
  constexpr float kAround = 8, kLastLetter = 16;
  std::vector<TouchAnswer> out;
  if (!m_messages.Now())
    return out;
  const auto [left, top] = TextCorner();
  bool isOpen = false;
  float line = 0;
  for (const Messages::Letter& letter : m_messages.Letters()) {
    const int choice = Messages::Letter::ButtonOf(letter.letter) + 1;
    isOpen = isOpen && letter.y == line;
    if (choice >= 1 && choice <= 4 && m_messages.Awaits(choice)) {
      const float x = left + letter.x - kAround / 2, y = top + letter.y;
      if (isOpen)
        out.back().right = x;
      out.push_back({x, y - kAround, x + Messages::kButtonWidth, y + Messages::kLineHeight + kAround, choice});
      isOpen = true;
      line = letter.y;
    } else if (isOpen && letter.letter != ' ')
      out.back().right = left + letter.x + kLastLetter + kAround;
  }
  return out;
}

void Stage::DrawMessage(const Message& message) const {
  const auto [left, top] = TextCorner();
  constexpr float kRadius = 14, kMiddleX = Messages::kButtonWidth * Messages::kScale / 2, kMiddleY = 11; // of the picture of a move
  const std::vector<TouchAnswer> answers = showsActions ? Answers() : std::vector<TouchAnswer>();
  for (const TouchAnswer& answer : answers)
    DrawTouchAnswer(answer);
  const bool isQuestion = message.text.find("<respond") != std::string::npos;
  const auto toColor = [](const Message::Color& color) { return Color{color[0], color[1], color[2], 255}; };
  const auto drawButton = [&](std::size_t number, float middleX, float middleY) {
    if (const auto& picture = m_buttons[number]) {
      const float width = static_cast<float>(picture->width), height = static_cast<float>(picture->height);
      DrawPicture(*picture, {middleX - width / 2, middleY - height / 2, middleX + width / 2, middleY + height / 2});
    }
  };
  for (const Messages::Letter& letter : m_messages.Letters()) {
    if (const int button = Messages::Letter::ButtonOf(letter.letter); button >= 0) {
      const bool isAnswer = !answers.empty() && button < 4;
      const auto number = static_cast<std::size_t>(PictureInText(m_disc, message.file, message.number, button, isQuestion));
      if (showsActions)
        DrawTouchPicture(isAnswer ? ActionOfAnswer(button + 1) : ActionInText(message.file, message.number, button), left + letter.x + kMiddleX,
                         top + letter.y + kMiddleY, kRadius);
      else if (const auto& picture = m_buttons[number])
        drawButton(number, left + letter.x + static_cast<float>(picture->width) / 2, top + letter.y - 4 + static_cast<float>(picture->height) / 2);
      continue;
    }
    const Letters& letters = letter.isOld ? m_oldLetters : m_letters;
    PrintText(letters.font, letters.texture, std::string_view(&letter.letter, 1), left + letter.x, top + letter.y,
              {letter.scale, toColor(message.upper), toColor(message.lower)});
  }
  const auto a = static_cast<std::size_t>(PictureInText(m_disc, {}, 0, 2, false));
  if (showsActions ? m_messages.WaitsForButton() : m_messages.ShowsPrompt()) {
    if (showsActions) // a tap anywhere goes on; it pulses by itself
      DrawTouchPicture(TouchSign::Tap, left + Messages::kWidth + kRadius, top + Messages::kHeight / 2, kRadius);
    else if (m_buttons[a])
      drawButton(a, left + Messages::kWidth + static_cast<float>(m_buttons[a]->width) / 2, top + Messages::kHeight / 2);
  }
}

} // namespace vexxed
