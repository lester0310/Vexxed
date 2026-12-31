#include "made_words.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <utility>
#include <vector>

namespace vexxed {
namespace {

constexpr std::string_view kDisc = "data\\textures\\frontend\\";

// Where a letter is in a picture of the disc: the columns with its ink, and how much room it has at both sides for its glow
struct Letter {
  char name; // capitals are the large ones at the beginning
  const char* picture;
  int left, right, before, after;
  bool isMirrored = false;
};
constexpr Letter kLetters[] = {
    // Not from "Rumble", which other consoles call "Vibration". Behind a letter there is less room, because the white letters of the light pictures begin two pixels earlier. "1" is an "r" together with the "a" that it touches. "2" is an "i" with the accent of Spanish, "3" with that of Italian, and "4" an "o" with an accent.
    {'A', "german\\opt_cancel", 18, 55, 6, 3},
    {'B', "opt_back", 14, 35, 10, 0},
    {'C', "opt_cancel", 48, 77, 10, 0},
    {'D', "opt_default", 33, 64, 12, 3},
    {'E', "opt_empty", 15, 37, 10, 3},
    {'F', "lang_french", 25, 47, 10, 1},
    {'G', "opt_back", 216, 245, 12, 0},
    {'M', "opt_mono", 59, 100, 9, 1},
    {'O', "options", 25, 66, 10, 2},
    {'R', "opt_retry", 58, 90, 10, 3},
    {'S', "opt_volume", 49, 70, 10, 0},
    {'V', "french\\opt_empty", 24, 65, 10, 3},
    {'1', "opt_extras", 137, 196, 3, 3},
    {'2', "spanish\\opt_empty", 125, 134, 3, 0},
    {'3', "spanish\\opt_empty", 125, 134, 0, 3, true},
    {'4', "spanish\\button", 145, 172, 2, 3},
    {'a', "opt_headphone", 67, 93, 2, 4},
    {'b', "german\\opt_cancel", 62, 76, 3, 1},
    {'c', "opt_cancel", 147, 168, 4, 2},
    {'d', "opt_headphone", 101, 121, 3, 0},
    {'e', "opt_back", 319, 335, 4, 12},
    {'f', "opt_default", 95, 111, 4, 0},
    {'g', "opt_language", 106, 127, 5, 3},
    {'h', "opt_headphone", 144, 162, 2, 3},
    {'i', "opt_listening", 173, 177, 4, 4},
    {'k', "opt_back", 96, 116, 1, 5},
    {'l', "opt_default", 187, 202, 3, 0},
    {'m', "opt_newgame", 190, 217, 4, 3},
    {'n', "opt_listening", 141, 163, 4, 4},
    {'o', "opt_back", 165, 192, 2, 12},
    {'p', "opt_headphone", 125, 139, 2, 1},
    {'r', "opt_corrupt", 97, 120, 3, 0},
    {'s', "opt_extras", 203, 220, 3, 12},
    {'t', "opt_corrupt", 205, 232, 1, 10},
    {'u', "opt_volume", 109, 139, 3, 3},
    {'v', "italian\\opt_retry", 160, 188, 1, 0},
    {'w', "opt_newgame", 73, 111, 2, 7},
    {'y', "opt_retry", 178, 204, 1, 12},
    {'z', "italian\\options", 104, 123, 2, 4},
};
constexpr int kGap = 7, kSpace = 12, kEdge = 13, kHeight = 64, kUsualWidth = 256; // pixels

struct Pixels {
  using Pixel = std::array<std::uint8_t, 4>; // red, green, blue, alpha
  int width = 0;
  std::vector<Pixel> all;
  Pixel& At(int x, int y) { return all[static_cast<std::size_t>(y * width + x)]; }
};

// GX_TF_RGBA8: blocks of 4x4 pixels, first alpha and red of all of them, then green and blue
template <typename Visit> void ForPixels(int width, int height, const Visit& visit) {
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const int block = (y / 4 * ((width + 3) / 4) + x / 4) * 64, inside = (y % 4 * 4 + x % 4) * 2;
      visit(x, y, static_cast<std::size_t>(block + inside));
    }
}

std::optional<Pixels> Unpack(const Texture& texture) {
  if (texture.format != Texture::Format::RGBA8 || texture.height != kHeight || texture.pixels.size() < TextureLevelSize(texture.format, texture.width, texture.height))
    return std::nullopt;
  Pixels out{texture.width, std::vector<Pixels::Pixel>(std::size_t{texture.width} * kHeight)};
  ForPixels(out.width, kHeight, [&](int x, int y, std::size_t at) {
    const std::uint8_t* const p = texture.pixels.data() + at;
    out.At(x, y) = {p[1], p[32], p[33], p[0]};
  });
  return out;
}

// `height`: of the picture, which may have empty lines above and below the letters
Texture Pack(Pixels& pixels, int height) {
  Texture out;
  out.width = static_cast<std::uint16_t>(pixels.width);
  out.height = static_cast<std::uint16_t>(height);
  const int top = (height - kHeight) * 2 / 3; // as deep as in the pictures of the disc
  out.pixels.resize(TextureLevelSize(out.format, out.width, out.height));
  ForPixels(pixels.width, height, [&](int x, int y, std::size_t at) {
    if (y < top || y >= top + kHeight)
      return;
    std::uint8_t* const p = out.pixels.data() + at;
    const auto& [red, green, blue, alpha] = pixels.At(x, y - top);
    p[1] = red, p[32] = green, p[33] = blue, p[0] = alpha;
  });
  return out;
}

struct Word {
  std::string_view name; // of its pictures, without "-dark.tga" and "-light.tga"
  const char* letters;   // see kLetters
  bool isSmall;
  int width = kUsualWidth;
  bool replacesEnglish = false; // only where the disc has the English word instead of a translation
};
constexpr Word kWords[] = {
    {"port\\graphics", "G1phics", false},
    {"port\\french\\graphics", "G1phismes", false},
    {"port\\german\\graphics", "G1fik", false},
    {"port\\spanish\\graphics", "G1ficos", false},
    {"port\\italian\\graphics", "G1fica", false},
    {"port\\settings", "Settings", false},
    {"port\\french\\settings", "Configu1tion", true},
    {"port\\german\\settings", "Einstellungen", true},
    {"port\\spanish\\settings", "Configu1r", true},
    {"port\\italian\\settings", "Configu1", false},
    {"port\\mods", "Mods", false},
    {"port\\french\\mods", "Mods", false},
    {"port\\german\\mods", "Mods", false},
    {"port\\spanish\\mods", "Mods", false},
    {"port\\italian\\mods", "Mod", false},
    {"port\\worlds", "Custom worlds", false}, // no picture has a "W"
    {"port\\french\\worlds", "Mondes", false},
    {"port\\german\\worlds", "Fanwelten", false},
    {"port\\spanish\\worlds", "Mundos", false},
    {"port\\italian\\worlds", "Mondi", false},
    {"port\\disc", "Change Disc", false},
    {"port\\french\\disc", "Changer de CD", false},
    {"port\\german\\disc", "Disc wechseln", false},
    {"port\\spanish\\disc", "Otro disco", false},
    {"port\\italian\\disc", "Altro disco", false},
    // Those that are too small on the disc, or wrong
    {"data\\textures\\frontend\\spanish\\opt_saveoptions", "Guardar Opciones", true},
    {"data\\textures\\frontend\\spanish\\opt_deletefile", "Borrar Archivo", true},
    {"data\\textures\\frontend\\french\\opt_deletefile", "Supprimer Fichier", true},
    {"data\\textures\\frontend\\german\\opt_saveoptions", "Optionen Speichern", true},
    {"data\\textures\\frontend\\spanish\\opt_retry", "Reintentar", false},
    {"data\\textures\\frontend\\spanish\\opt_format", "Formatear", false},
    {"data\\textures\\frontend\\spanish\\opt_on", "S2", false, 128},
    {"data\\textures\\frontend\\italian\\opt_on", "S3", false, 128},
    {"data\\textures\\frontend\\spanish\\opt_cancel", "Cancelar", false, kUsualWidth, true},
    {"data\\textures\\frontend\\spanish\\opt_corrupt", "Corrupto", false, kUsualWidth, true},
    {"data\\textures\\frontend\\spanish\\opt_listening", "Escucha", false, kUsualWidth, true},
    {"data\\textures\\frontend\\spanish\\opt_manage", "Gestionar Memory Card", true, kUsualWidth, true},
    {"data\\textures\\frontend\\spanish\\opt_rumble", "Vib1ci4n", false, kUsualWidth, true},
    {"data\\textures\\frontend\\french\\opt_rumble", "Vib1tion", false, kUsualWidth, true},
    {"data\\textures\\frontend\\german\\opt_rumble", "Vib1tion", false, kUsualWidth, true},
    {"data\\textures\\frontend\\italian\\opt_rumble", "Vib1zione", false, kUsualWidth, true},
};

const Word* FindWord(std::string_view name) {
  const std::size_t end = name.ends_with("-dark.tga") ? 9 : name.ends_with("-light.tga") ? 10 : name.size();
  const auto found = std::find_if(std::begin(kWords), std::end(kWords), [&](const Word& word) { return word.name == name.substr(0, name.size() - end); });
  return found == std::end(kWords) ? nullptr : &*found;
}

// Whether two pictures show the same word. One of them may have been half as large on the disc.
bool ShowsSame(Pixels& one, Pixels& other) {
  if (one.width != other.width)
    return false;
  long difference = 0;
  for (int y = 0; y < kHeight; ++y)
    for (int x = 0; x < one.width; ++x)
      difference += std::abs(one.At(x, y)[3] - other.At(x, y)[3]);
  return difference < 12L * one.width * kHeight; // other words differ by at least 25 for each pixel
}

} // namespace

bool IsMadeWord(std::string_view name) { return FindWord(name) != nullptr; }

std::optional<Texture> MakeWord(std::string_view name, const std::function<std::optional<Texture>(const std::string& name)>& read) {
  const Word* const word = FindWord(name);
  if (!word)
    return std::nullopt;
  const std::string end = name.find("-light") != std::string_view::npos ? "-light.tga" : "-dark.tga";
  const auto load = [&](const std::string& picture, const std::string& kind) {
    const auto texture = read(picture + kind);
    return texture ? Unpack(*texture) : std::nullopt;
  };
  // The first discs have English words in the folders of the other languages.
  const auto isEnglish = [&](const std::string& picture, Pixels& pixels, const std::string& kind) {
    auto english = load(std::string(kDisc) + picture.substr(picture.rfind('\\') + 1), kind);
    return english && ShowsSame(*english, pixels);
  };
  if (word->replacesEnglish) { // The Xbox has "Cancel" only in the light picture.
    const std::string kind = "-light.tga";
    if (auto now = load(std::string(word->name), kind); !now || !isEnglish(std::string(word->name), *now, kind))
      return std::nullopt;
  }
  std::map<std::string_view, Pixels> pictures;
  std::vector<const Letter*> letters;
  int width = 2 * kEdge - kGap;
  for (const char* letter = word->letters; *letter != 0; ++letter) {
    if (*letter == ' ') {
      letters.push_back(nullptr);
      width += kSpace;
      continue;
    }
    const Letter* const found = std::find_if(std::begin(kLetters), std::end(kLetters), [&](const Letter& one) { return one.name == *letter; });
    letters.push_back(found);
    width += found->right - found->left + 1 + kGap;
    if (pictures.contains(found->picture))
      continue;
    const std::string picture = found->picture;
    auto pixels = load(std::string(kDisc) + picture, end);
    if (!pixels || (picture.find('\\') != std::string::npos && isEnglish(picture, *pixels, end)))
      return std::nullopt;
    pictures.emplace(found->picture, std::move(*pixels));
  }
  // The menu stretches the picture to its place. A word that is a little long becomes narrower, as in the pictures of the disc. But a
  // very long one becomes smaller: its picture has the usual shape, and more lines.
  Pixels out{(std::max(width, word->width) + 15) / 16 * 16, {}};
  const int height = word->isSmall ? out.width / 4 : kHeight;
  out.all.resize(static_cast<std::size_t>(out.width * kHeight));
  std::vector<bool> isFilled(static_cast<std::size_t>(out.width));
  int x = (out.width - width) / 2 + kEdge;
  for (const Letter* const letter : letters) {
    if (!letter) {
      x += kSpace;
      continue;
    }
    Pixels& from = pictures.at(letter->picture);
    if (letter->right + letter->after >= from.width)
      return std::nullopt;
    for (int column = letter->left - letter->before; column <= letter->right + letter->after; ++column) {
      const int to = x + column - letter->left;
      if (to < 0 || to >= out.width)
        continue;
      isFilled[static_cast<std::size_t>(to)] = true;
      for (int y = 0; y < kHeight; ++y) {
        const Pixels::Pixel& pixel = from.At(letter->isMirrored ? letter->left + letter->right - column : column, y);
        if (Pixels::Pixel& now = out.At(to, y); pixel[3] > now[3]) // where the glow of two letters meets, the stronger one counts
          now = pixel;
      }
    }
    x += letter->right - letter->left + 1 + kGap;
  }
  // Between two letters, the glow of one goes over into that of the other.
  int last = -1;
  for (int column = 0; column < out.width; ++column) {
    if (!isFilled[static_cast<std::size_t>(column)])
      continue;
    for (int between = last + 1; last >= 0 && between < column; ++between)
      for (int y = 0; y < kHeight; ++y)
        for (std::size_t i = 0; i < 4; ++i)
          out.At(between, y)[i] = static_cast<std::uint8_t>((out.At(last, y)[i] * (column - between) + out.At(column, y)[i] * (between - last)) / (column - last));
    last = column;
  }
  // Behind the last one it fades, if that letter was cut out between others.
  constexpr int kFade = 9;
  for (int more = 1; more < kFade && last + more < out.width; ++more)
    for (int y = 0; y < kHeight; ++y) {
      out.At(last + more, y) = out.At(last, y);
      out.At(last + more, y)[3] = static_cast<std::uint8_t>(out.At(last, y)[3] * (kFade - more) / kFade);
    }
  return Pack(out, height);
}

} // namespace vexxed
