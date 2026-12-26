#include "key_lock.hpp"

#include "files/links.hpp"

#include <sstream>

namespace vexxed {

namespace {

void Append(std::vector<std::string>& to, std::string_view keys) {
  std::istringstream words{std::string(keys)};
  for (std::string word; words >> word;)
    to.push_back(word);
}

} // namespace

void KeyLock::Apply(const TextPart& settings) {
  if (const TextPart* kind = settings.Find("a_ksk"))
    m_exists = kind->Number() == 1;
  if (const TextPart* keys = settings.Find("a_ks")) {
    m_wanted.clear();
    Append(m_wanted, keys->text);
  }
}

bool KeyLock::Change(unsigned action, std::string_view keys) {
  if (!m_exists)
    return false;
  bool opens = false;
  if (action & 2)
    m_pressed.clear();
  if (action & 1) {
    Append(m_pressed, keys);
    if (m_pressed.size() > m_wanted.size()) // only the last ones count
      m_pressed.erase(m_pressed.begin(), m_pressed.end() - static_cast<std::ptrdiff_t>(m_wanted.size()));
    const bool did = m_fits;
    m_fits = Fits();
    opens = m_fits && !did;
  }
  if (action & 4) {
    m_pressed.clear();
    Append(m_pressed, keys);
  }
  if (action & 16)
    m_wanted.clear();
  if (action & 8)
    Append(m_wanted, keys);
  if (action & 32) {
    m_wanted.clear();
    Append(m_wanted, keys);
  }
  return opens;
}

bool KeyLock::Fits() const {
  if (m_wanted.empty() || m_pressed.size() != m_wanted.size())
    return false;
  for (std::size_t i = 0; i < m_wanted.size(); ++i)
    if (!SameName(m_pressed[i], m_wanted[i]))
      return false;
  return true;
}

} // namespace vexxed
