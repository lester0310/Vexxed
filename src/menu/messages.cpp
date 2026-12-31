#include "messages.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

constexpr char kPause = 7, kNewLine = 10; // in the texts
// A little less than the half second of the original, because links of "Vmsg" take the controller away again after 0.5.
constexpr float kRestoreTime = 0.45f;
constexpr int kVisibleLines = 3;          // that fit into the box
constexpr float kLetterTime = 0.05f, kOldTime = 0.2f, kChangeTime = 0.4f;

bool IsButton(char letter) { return Messages::Letter::ButtonOf(letter) >= 0; }

void Replace(std::string& text, std::string_view old, char letter) {
  for (std::size_t at = text.find(old); at != std::string::npos; at = text.find(old, at + 1))
    text.replace(at, old.size(), 1, letter);
}

} // namespace

char NormalizeCharacter(char c) {
  const auto u = static_cast<unsigned char>(c);
  if (u >= 32 && u < 127)
    return c;
  if (u >= 0xC0 && u <= 0xC5) return 'A';
  if (u == 0xC7) return 'C';
  if (u >= 0xC8 && u <= 0xCB) return 'E';
  if (u >= 0xCC && u <= 0xCF) return 'I';
  if (u == 0xD1) return 'N';
  if (u >= 0xD2 && u <= 0xD6) return 'O';
  if (u >= 0xD9 && u <= 0xDC) return 'U';
  if (u == 0xDD) return 'Y';
  if (u == 0xDF) return 's';
  if (u >= 0xE0 && u <= 0xE5) return 'a';
  if (u == 0xE7) return 'c';
  if (u >= 0xE8 && u <= 0xEB) return 'e';
  if (u >= 0xEC && u <= 0xEF) return 'i';
  if (u == 0xF1) return 'n';
  if (u >= 0xF2 && u <= 0xF6) return 'o';
  if (u >= 0xF9 && u <= 0xFC) return 'u';
  if (u == 0xFD || u == 0xFF) return 'y';
  return ' ';
}

float Messages::Ease(float t) { return (1 - std::cos(std::clamp(t, 0.0f, 1.0f) * 3.14159265f)) / 2; }

void Messages::Add(const Message& message) { m_waiting.push_back(message); }

void Messages::Clear() {
  m_waiting.clear();
  if (m_now && m_now->message.needsButton)
    m_restoring = kRestoreTime;
  m_now.reset();
}

// AssignAndFormatText
Messages::Shown Messages::Prepare(const Message& message) const {
  Shown out;
  out.message = message;
  if (!message.needsButton && message.seconds == 0)
    out.message.seconds = 3;
  std::string& text = out.text = message.text;
  Replace(text, "<pause>", kPause);
  for (int button = Letter::kButtons; button >= 1; --button)
    Replace(text, "<" + std::to_string(button) + ">", static_cast<char>(0xF0 + button));
  if (message.hasPages) {
    std::replace(text.begin(), text.end(), kNewLine, ' ');
    if (!message.pausesStartPages)
      std::replace(text.begin(), text.end(), kPause, ' ');
  }
  constexpr std::string_view kRespond = "<respond"; // and the numbers of the buttons that count, such as <respond 1 3>
  for (std::size_t at = text.find(kRespond); at != std::string::npos; at = text.find(kRespond)) {
    const std::size_t end = std::min(text.find('>', at), text.size() - 1);
    for (std::size_t i = at + kRespond.size(); i <= end; ++i)
      if (text[i] >= '1' && text[i] <= '4')
        out.choices[static_cast<std::size_t>(text[i] - '1')] = true;
    text.replace(at, end + 1 - at, 1, kNewLine);
    out.isMenu = true;
  }
  float width = 0;
  std::size_t space = 0;
  int onPage = 0;
  bool isPaged = false;
  // Starts a line at `at`, where a character is that shows nothing. Returns the last place that belongs to the end of the old one.
  const auto startLine = [&](std::size_t at) {
    ++out.lines;
    width = 0;
    if (message.hasPages && ++onPage >= kVisibleLines) {
      text.insert(at++, 1, kPause);
      onPage = 0;
    }
    return at;
  };
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char letter = text[i];
    if (letter == kPause && message.pausesStartPages) {
      const auto empty = static_cast<std::size_t>(kVisibleLines - 1 - onPage);
      text.insert(i, empty, kNewLine);
      i += empty + 1;
      text.insert(i, 1, kNewLine);
      out.lines += static_cast<int>(empty) + 1;
      width = 0;
      onPage = 0;
      space = i;
      isPaged = true;
      continue;
    }
    if (letter == kNewLine) {
      i = startLine(i);
      continue;
    }
    if (letter == ' ')
      space = i;
    if (letter != kPause)
      width += IsButton(letter) ? 32 : m_font.Get(NormalizeCharacter(letter)).width * kScale;
    if (width > kWidth && space < text.size() && text[space] == ' ') {
      text[space] = kNewLine;
      i = startLine(space);
    }
  }
  if (isPaged) { // the last page also stands alone
    const auto empty = static_cast<std::size_t>(kVisibleLines - 1 - onPage);
    text.append(empty, kNewLine);
    out.lines += static_cast<int>(empty);
  }
  out.times.resize(text.size());
  return out;
}

void Messages::Advance(Shown& text, float seconds, float realSeconds, const Buttons& buttons, std::vector<Told>& told) const {
  constexpr float kBefore = 0.5f, kScrollSpeed = 120;
  const std::size_t length = text.text.size();
  if (text.isWaiting || (text.shown == length && !text.IsTimed() && !text.isMenu))
    text.blinking += realSeconds;
  if (text.topLine + kVisibleLines < text.lines && (text.isScrolling || text.line > text.topLine + kVisibleLines)) {
    text.scroll = std::min(text.scroll + seconds * kScrollSpeed, static_cast<float>(text.topLine + 1) * kLineHeight);
    text.topLine = static_cast<int>(text.scroll / kLineHeight + 0.001f);
    if (text.line < text.topLine + kVisibleLines - 1) {
      text.isScrolling = false;
      text.scroll = static_cast<float>(text.topLine) * kLineHeight;
    }
  }
  text.age += seconds;
  if (text.age > kBefore && text.shown < length) {
    if (text.text[text.shown] == kPause) {
      text.isWaiting = true;
      if (buttons.isPressed) {
        text.isWaiting = false;
        ++text.shown;
        text.blinking = 0;
        told.push_back({std::nullopt, kGoesOn});
      }
    } else {
      text.untilNext += text.message.isFast ? seconds * 4 : seconds;
      while (text.untilNext >= kLetterTime && text.shown < length) {
        text.untilNext -= kLetterTime;
        if (text.text[text.shown] == kNewLine) {
          if (text.line >= text.topLine + kVisibleLines - 1) {
            text.isScrolling = true;
            break;
          }
          ++text.line;
        }
        text.times[text.shown++] = text.age;
        if (text.shown < length && text.text[text.shown] == kPause) {
          told.push_back({std::nullopt, kWaits});
          break;
        }
      }
    }
  }
  if (text.shown < length)
    return;
  if (text.isMenu) {
    if (buttons.choice >= 1 && buttons.choice <= 4 && text.choices[static_cast<std::size_t>(buttons.choice - 1)]) {
      text.isOver = true;
      told.push_back({std::nullopt, kFirstChoice + buttons.choice - 1});
    }
  } else if (!text.IsTimed()) {
    text.isOver = buttons.isPressed;
  } else {
    text.held += seconds;
    text.isOver = text.held >= text.message.seconds;
  }
}

std::vector<Messages::Told> Messages::Update(float seconds, const Buttons& buttons) {
  constexpr float kBoxUp = 0.5f, kTextUp = 0.2f, kDown = 1, kFaster = 20;
  std::vector<Told> told;
  m_restoring = std::max(m_restoring - seconds, 0.0f);
  if (m_now) {
    float faster = seconds;
    if (!m_now->IsTimed()) {
      if (!buttons.isHeld)
        m_wasReleased = true;
      else if (m_wasReleased)
        faster *= kFaster;
    }
    const bool wasWaiting = m_now->isWaiting;
    Advance(*m_now, faster, seconds, buttons, told);
    if (wasWaiting && !m_now->isWaiting)
      m_wasReleased = false; // the same press does not make the next part faster
    if (m_now->isOver || (m_now->message.canBeReplaced && !m_waiting.empty())) {
      told.push_back({m_now->message.listener, kOver});
      if (m_now->message.needsButton)
        m_restoring = kRestoreTime;
      m_now.reset();
    }
  }
  if (!m_now && !m_waiting.empty()) {
    while (m_waiting.size() > 1 && m_waiting.front().canBeReplaced)
      m_waiting.pop_front();
    m_now = Prepare(m_waiting.front());
    m_waiting.pop_front();
    m_wasReleased = !buttons.isHeld;
  }
  m_box = std::clamp(m_box + (m_now ? seconds / kBoxUp : -seconds / kDown), 0.0f, 1.0f);
  m_slide = std::clamp(m_slide + (m_now ? seconds / kTextUp : -seconds / kDown), 0.0f, 1.0f);
  return told;
}

bool Messages::WaitsForButton() const { return m_now && (m_now->isWaiting || (m_now->shown == m_now->text.size() && !m_now->IsTimed() && !m_now->isMenu)); }
bool Messages::ShowsPrompt() const { return WaitsForButton() && (static_cast<int>(m_now->blinking * 2) & 1) != 0; }

std::vector<Messages::Letter> Messages::Letters() const {
  std::vector<Letter> letters;
  if (!m_now)
    return letters;
  float x = 0, y = -m_now->scroll;
  for (std::size_t i = 0; i < m_now->shown; ++i) {
    const char letter = m_now->text[i];
    if (letter == kPause)
      continue;
    if (letter == kNewLine) {
      x = 0;
      y += kLineHeight;
      continue;
    }
    Letter out{letter, x, y, kScale, false};
    float width = kButtonWidth;
    if (!IsButton(letter)) {
      const float since = m_now->age - m_now->times[i];
      if (since < kOldTime + kChangeTime) { // the old one becomes smaller, then the new one larger
        const float change = since - kOldTime, half = kChangeTime / 2;
        out.isOld = change < half;
        out.scale = kScale * (change < 0 ? 1 : std::fabs(half - change) / half);
      }
      width = (out.isOld ? m_oldFont : m_font).Get(letter).width;
      out.x += width * (kScale - out.scale) / 2;
    }
    x += std::floor(width * kScale);
    if (y > -kLineHeight / 2 && y < kHeight - kLineHeight / 2 && out.scale * width >= 1)
      letters.push_back(out);
  }
  return letters;
}

} // namespace vexxed
