#include "hit_looks.hpp"

#include <algorithm>
#include <utility>

namespace vexxed {

void HitLooks::Load(const ReadFile& read, const ReadTextures& readTextures) {
  constexpr const char* kNames[] = {"vexx", "ctr"};
  for (std::size_t who = 0; who < m_looks.size(); ++who)
    for (std::size_t i = 0; i < m_looks[who].size(); ++i) {
      const auto data = read(std::string("data\\actors\\creatures\\hit-flash\\") + kNames[who] + "-material" + std::to_string(i + 1) + ".atf");
      std::string error;
      auto model = data ? Character::Parse(*data, error) : std::nullopt;
      if (model && !model->materials.empty())
        m_looks[who][i] = {{model->materials[0]}, readTextures(model->textureNames)};
    }
}

void HitLooks::Show(std::vector<PlacedCharacter>& characters, std::size_t number, Who who) {
  PlacedCharacter& one = characters[number];
  auto& usual = one.character.materials;
  if (one.character.pieces.empty() || usual.empty() || std::find(m_shown.begin(), m_shown.end(), number) != m_shown.end())
    return;
  const std::size_t layers = usual[one.character.pieces[0].material].layers.size();
  const Look& look = m_looks[static_cast<std::size_t>(who)][std::clamp<std::size_t>(layers, 1, 3) - 1];
  if (look.materials.empty())
    return;
  Look& used = m_used[number];
  if (used.materials.size() != usual.size()) // new, or he has become somebody else
    used = {std::vector<Character::Material>(usual.size(), look.materials[0]), look.textures};
  std::swap(used.materials, usual);
  std::swap(used.textures, one.textures);
  m_shown.push_back(number);
}

void HitLooks::Restore(std::vector<PlacedCharacter>& characters) {
  for (const std::size_t number : m_shown) {
    Look& used = m_used[number];
    std::swap(used.materials, characters[number].character.materials);
    std::swap(used.textures, characters[number].textures);
  }
  m_shown.clear();
}

} // namespace vexxed
