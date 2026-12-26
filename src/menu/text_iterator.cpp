#include "text_iterator.hpp"

#include "files/links.hpp"
#include "files/tree_archive.hpp"

#include <algorithm>
#include <charconv>
#include <random>

namespace vexxed {

namespace {

constexpr int kMost = 65535; // a number of a text has 16 bits

// "$\Data\Text\Credits1.txm" becomes "data\text\credits1.txm".
std::string ToFile(std::string_view name) {
  const std::string clean = CleanFileName(std::string(name));
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

bool StartsWith(std::string_view name, std::string_view start) { return SameName(name.substr(0, start.size()), start); }

} // namespace

bool TextIterator::IsOne(const std::string& code) { return SameName(code, "Text Iterator"); }

void TextIterator::Apply(const TextPart& settings) {
  const auto read = [&](const char* name, int usual) {
    const TextPart* const part = settings.Find(name);
    return part && part->Number() >= 0 && part->Number() <= kMost ? static_cast<int>(part->Number()) : usual;
  };
  m_order = static_cast<Order>(std::min(read("tior", static_cast<int>(m_order)), 2));
  m_step = std::max(read("tic", m_step), 1);
  m_last = read("tilm", m_last);
  m_first = read("tifm", m_first);
  if (const TextPart* file = settings.Find("timf"))
    m_file = ToFile(file->text);
}

// BuildTextIdList. Numbers without a text are left out here; the original skips them later.
void TextIterator::Start(const Numbers& numbers) {
  m_waiting.clear();
  m_text = 0;
  const std::vector<int> all = numbers(m_file);
  if (all.empty())
    return;
  const int first = std::max(m_first, 1), last = m_last == 0 ? all.back() : m_last;
  for (const int number : all)
    if (number >= first && number <= last && (number - first) % m_step == 0)
      m_waiting.push_back(number);
  if (m_order == Order::Forward)
    std::reverse(m_waiting.begin(), m_waiting.end());
  else if (m_order == Order::Random)
    std::shuffle(m_waiting.begin(), m_waiting.end(), std::mt19937(std::random_device()()));
}

TextIterator::Answer TextIterator::Hear(std::string_view name, const Numbers& numbers) {
  constexpr std::string_view kSet = "Set+", kReset = "Reset:";
  if (SameName(name, "Next")) {
    if (m_waiting.empty())
      return {"Done"};
    m_text = m_waiting.back();
    m_waiting.pop_back();
    return {"More"};
  }
  if (SameName(name, "Set"))
    return {{}, m_text};
  if (StartsWith(name, kSet)) {
    int offset = 0;
    std::from_chars(name.data() + kSet.size(), name.data() + name.size(), offset);
    return {{}, m_text + std::clamp(offset, 0, kMost)};
  }
  if (SameName(name, "Random")) {
    m_order = Order::Random;
  } else if (SameName(name, "Forward")) {
    m_order = Order::Forward;
  } else if (StartsWith(name, kReset)) {
    const std::size_t file = name.find_first_not_of(' ', kReset.size());
    m_file = file == std::string_view::npos ? "" : ToFile(name.substr(file));
    Start(numbers);
  }
  return {};
}

} // namespace vexxed
