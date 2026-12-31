// The picture while a level loads: a ring of eight dots that turns, and the word "Loading" in the language of the player.
// The rules follow LoadingScreen.cpp and JinxedGame.cpp of Vexx Decompiled.
#pragma once

#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/texture.hpp"

#include <memory>
#include <string>

namespace vexxed {

class LoadingScreen {
public:
  static constexpr float kStep = 0.05f; // seconds from one picture to the next

  // Returns null, and a message in `error`, if one of its files is missing.
  static std::unique_ptr<LoadingScreen> Read(GameFiles& files, std::string& error);

  void Start() { m_frame = kBefore; }
  // Its letters, also for the numbers that the port shows on a phone
  const Font& Writing() const { return m_font; }
  const Texture& Letters() const { return m_letters; }
  void Draw(int language); // the next picture, over the whole screen. Languages have the numbers of the game: 1 English, 3 French, 4 German …

private:
  static constexpr int kBefore = -8; // all dots begin at the same place
  LoadingScreen() = default;
  Texture m_dot, m_ring, m_letters;
  Font m_font;
  int m_frame = kBefore;
};

} // namespace vexxed
