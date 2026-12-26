// A lock that opens after the right buttons one after the other: CActorKeySequence. Only the treasure chest in the Leviathan has one.
#pragma once

#include "files/compiled_text.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

class KeyLock {
public:
  void Apply(const TextPart& settings); // `a_ksk` and `a_ks` in "actor_variables"
  bool Exists() const { return m_exists; }
  // The event "KeySeq.": bits of `action`: 1 more keys, 2 forget the keys, 4 these keys; 8, 16 and 32 the same for the keys that open it.
  // True: it opens now
  bool Change(unsigned action, std::string_view keys);

private:
  bool Fits() const;

  bool m_exists = false, m_fits = false;
  std::vector<std::string> m_wanted, m_pressed;
};

} // namespace vexxed
