#include "sharp_words.hpp"

#include "made_words.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <numeric>
#include <queue>
#include <utility>
#include <vector>

namespace vexxed {

// Red, green, blue and alpha, from 0 to 255. The colors are already multiplied by alpha, so what is invisible does not count.
using Pixel = std::array<float, 4>;

struct SharpWords::Image {
  int width = 0, height = 0;
  std::vector<Pixel> pixels;

  Image(int w, int h) : width(w), height(h), pixels(static_cast<std::size_t>(w * h)) {}
  Pixel& At(int x, int y) { return pixels[static_cast<std::size_t>(y * width + x)]; }
  // Beside the picture, its edge goes on.
  const Pixel& Near(int x, int y) const { return pixels[static_cast<std::size_t>(std::clamp(y, 0, height - 1) * width + std::clamp(x, 0, width - 1))]; }
};

namespace {

using Image = SharpWords::Image;

// GX_TF_RGBA8: blocks of 4x4 pixels, first alpha and red of all of them, then green and blue
std::size_t PlaceOf(int x, int y, int width) { return static_cast<std::size_t>((y / 4 * ((width + 3) / 4) + x / 4) * 64 + (y % 4 * 4 + x % 4) * 2); }

std::optional<Image> Unpack(const Texture& texture) {
  if (texture.width == 0 || texture.format != Texture::Format::RGBA8 || texture.pixels.size() < TextureLevelSize(texture.format, texture.width, texture.height))
    return std::nullopt;
  Image out(texture.width, texture.height);
  for (int y = 0; y < out.height; ++y)
    for (int x = 0; x < out.width; ++x) {
      const std::uint8_t* const p = texture.pixels.data() + PlaceOf(x, y, out.width);
      const float alpha = static_cast<float>(p[0]) / 255;
      out.At(x, y) = {static_cast<float>(p[1]) * alpha, static_cast<float>(p[32]) * alpha, static_cast<float>(p[33]) * alpha, static_cast<float>(p[0])};
    }
  return out;
}

Image Halve(const Image& image) {
  Image out(image.width / 2, image.height / 2);
  for (int y = 0; y < out.height; ++y)
    for (int x = 0; x < out.width; ++x)
      for (std::size_t i = 0; i < 4; ++i)
        out.At(x, y)[i] = (image.Near(2 * x, 2 * y)[i] + image.Near(2 * x + 1, 2 * y)[i] + image.Near(2 * x, 2 * y + 1)[i] + image.Near(2 * x + 1, 2 * y + 1)[i]) / 4;
  return out;
}

// With smaller copies of itself, for screens that have fewer pixels
Texture Pack(Image image, std::uint32_t levels) {
  Texture out;
  out.width = static_cast<std::uint16_t>(image.width);
  out.height = static_cast<std::uint16_t>(image.height);
  out.levels = levels;
  for (std::uint32_t level = 0; level < levels; ++level) {
    if (level > 0)
      image = Halve(image);
    const std::size_t start = out.pixels.size();
    out.pixels.resize(start + TextureLevelSize(out.format, static_cast<std::uint32_t>(image.width), static_cast<std::uint32_t>(image.height)));
    for (int y = 0; y < image.height; ++y)
      for (int x = 0; x < image.width; ++x) {
        std::uint8_t* const p = out.pixels.data() + start + PlaceOf(x, y, image.width);
        const Pixel& pixel = image.Near(x, y);
        const float alpha = std::clamp(pixel[3], 0.0f, 255.0f);
        const auto color = [&](float value) { return static_cast<std::uint8_t>(alpha < 1 ? 0 : std::clamp(value * 255 / alpha, 0.0f, 255.0f) + 0.5f); };
        p[0] = static_cast<std::uint8_t>(alpha + 0.5f);
        p[1] = color(pixel[0]), p[32] = color(pixel[1]), p[33] = color(pixel[2]);
      }
  }
  return out;
}

// Soft, as the graphics card would do it
Image Double(const Image& image) {
  Image out(image.width * 2, image.height * 2);
  for (int y = 0; y < out.height; ++y)
    for (int x = 0; x < out.width; ++x) {
      const int fromX = x / 2, fromY = y / 2, besideX = fromX + (x % 2 != 0 ? 1 : -1), besideY = fromY + (y % 2 != 0 ? 1 : -1);
      for (std::size_t i = 0; i < 4; ++i)
        out.At(x, y)[i] = (9 * image.Near(fromX, fromY)[i] + 3 * image.Near(besideX, fromY)[i] + 3 * image.Near(fromX, besideY)[i] + image.Near(besideX, besideY)[i]) / 16;
    }
  return out;
}

// What a pixel and those around it look like: alpha and brightness of 5 x 5 pixels. Those in the middle count more.
constexpr int kAround = 2;
constexpr std::size_t kNumbers = std::size_t{2} * (2 * kAround + 1) * (2 * kAround + 1);
using Look = std::array<std::uint8_t, kNumbers>;

Look LookOf(const Image& image, int x, int y) {
  static const auto kWeights = [] {
    std::array<float, kNumbers / 2> out{};
    std::size_t i = 0;
    for (int down = -kAround; down <= kAround; ++down)
      for (int right = -kAround; right <= kAround; ++right)
        out[i++] = std::exp(-static_cast<float>(down * down + right * right) / 4);
    return out;
  }();
  Look out;
  std::size_t i = 0;
  for (int down = -kAround; down <= kAround; ++down)
    for (int right = -kAround; right <= kAround; ++right, ++i) {
      const Pixel& pixel = image.Near(x + right, y + down);
      out[2 * i] = static_cast<std::uint8_t>(kWeights[i] * pixel[3] * 0.7f);
      out[2 * i + 1] = static_cast<std::uint8_t>(kWeights[i] * (pixel[0] + pixel[1] + pixel[2]) / 3);
    }
  return out;
}

int Difference(const Look& a, const Look& b) {
  int out = 0;
  for (std::size_t i = 0; i < kNumbers; ++i) {
    const int one = a[i] - b[i];
    out += one * one;
  }
  return out;
}

bool HasNothing(const Image& image, int x, int y) {
  for (int down = -1; down <= 1; ++down)
    for (int right = -1; right <= 1; ++right)
      if (image.Near(x + right, y + down)[3] > 0)
        return false;
  return true;
}

// -- Drawing a word anew ---------------------------------------------------------------------------------------------------
//
// A word has three layers: a soft glow, the letters in black, and if it is a light one, the same letters in white, two pixels up and to
// the left. So the black letters of the dark picture are the shape for both.

constexpr int kWhiteMove = 2; // pixels of the picture before

// One number for each pixel, from 0 to 1
struct Shape {
  int width = 0, height = 0;
  std::vector<float> values;

  Shape(int w, int h) : width(w), height(h), values(static_cast<std::size_t>(w * h)) {}
  float& At(int x, int y) { return values[static_cast<std::size_t>(y * width + x)]; }
  float Near(int x, int y) const { return values[static_cast<std::size_t>(std::clamp(y, 0, height - 1) * width + std::clamp(x, 0, width - 1))]; }
};

// How much of each pixel is covered by a black letter: how much darker it is than the glow around. The gray glow of words that cannot be
// chosen is not as bright as the blue one, least at its edge. Taken for a letter, it would disappear.
Shape FindLetters(const Image& dark, bool isGray) {
  const auto brightness = [&](int x, int y) {
    const Pixel& pixel = dark.Near(x, y);
    return pixel[3] < 1 ? 0 : std::max({pixel[0], pixel[1], pixel[2]}) / pixel[3];
  };
  Shape out(dark.width, dark.height);
  for (int y = 0; y < dark.height; ++y)
    for (int x = 0; x < dark.width; ++x) {
      if (isGray) {
        const float alpha = dark.Near(x, y)[3] / 255, glow = 0.53f + 0.16f * alpha + 0.21f * alpha * alpha; // as in the pictures of the disc
        out.At(x, y) = std::clamp(1 - brightness(x, y) / glow, 0.0f, 1.0f) * alpha;
        continue;
      }
      constexpr float kGlow = 0.9f; // at least so bright is it everywhere
      constexpr int kNearby = 2;
      float around = kGlow;
      for (int down = -kNearby; down <= kNearby; ++down)
        for (int right = -kNearby; right <= kNearby; ++right)
          if (dark.Near(x + right, y + down)[3] > 8)
            around = std::max(around, brightness(x + right, y + down));
      out.At(x, y) = std::clamp(1 - brightness(x, y) / around, 0.0f, 1.0f) * dark.Near(x, y)[3] / 255;
    }
  return out;
}

// What the glow would be like without the letters over it: it grows into them from all sides.
Image FindGlow(const Image& picture, const Shape& letters, SharpWords::Kind kind) {
  const float unseen = kind == SharpWords::Kind::Gray ? 0.1f : 0.03f; // the gray glow is less even
  Image glow = picture;
  std::vector<bool> isKnown(glow.pixels.size());
  for (int y = 0; y < glow.height; ++y)
    for (int x = 0; x < glow.width; ++x) {
      float covered = letters.Near(x, y);
      if (kind == SharpWords::Kind::Light)
        covered = std::max(covered, letters.Near(x + kWhiteMove, y + kWhiteMove));
      isKnown[static_cast<std::size_t>(y * glow.width + x)] = covered < unseen;
    }
  for (bool isChanged = true; isChanged;) {
    isChanged = false;
    const Image before = glow;
    const std::vector<bool> wasKnown = isKnown;
    for (int y = 0; y < glow.height; ++y)
      for (int x = 0; x < glow.width; ++x) {
        const auto place = static_cast<std::size_t>(y * glow.width + x);
        if (wasKnown[place])
          continue;
        Pixel sum{};
        float weights = 0;
        for (int toY = std::max(y - 1, 0); toY <= std::min(y + 1, glow.height - 1); ++toY)
          for (int toX = std::max(x - 1, 0); toX <= std::min(x + 1, glow.width - 1); ++toX) {
            const auto other = static_cast<std::size_t>(toY * glow.width + toX);
            if (!wasKnown[other])
              continue;
            const float weight = toX != x && toY != y ? 0.7f : 1.0f;
            weights += weight;
            for (std::size_t i = 0; i < 4; ++i)
              sum[i] += weight * before.pixels[other][i];
          }
        if (weights == 0)
          continue;
        for (std::size_t i = 0; i < 4; ++i)
          glow.pixels[place][i] = sum[i] / weights;
        isKnown[place] = isChanged = true;
      }
  }
  return glow;
}

// The glow of a word that is set from single letters has dark seams between them. This fills them, and takes no light away.
void Smooth(Image& glow) {
  constexpr int kReach = 3;
  const Image first = glow;
  for (int pass = 0; pass < 2; ++pass) {
    const Image before = glow;
    for (int y = 0; y < glow.height; ++y)
      for (int x = 0; x < glow.width; ++x) {
        Pixel sum{};
        for (int from = x - kReach; from <= x + kReach; ++from)
          for (std::size_t i = 0; i < 4; ++i)
            sum[i] += before.Near(from, y)[i];
        for (std::size_t i = 0; i < 4; ++i)
          glow.At(x, y)[i] = sum[i] / (2 * kReach + 1);
      }
  }
  for (std::size_t place = 0; place < glow.pixels.size(); ++place)
    for (std::size_t i = 0; i < 4; ++i)
      glow.pixels[place][i] = std::max(glow.pixels[place][i], first.pixels[place][i]);
}

// How much the four pixels before and after a place count: a cubic curve of Mitchell and Netravali. With `soft` 1 it is a B-spline,
// which never overshoots but makes everything softer.
std::array<float, 4> Weights(float place, float soft) {
  const float sharp = (1 - soft) / 2;
  const auto weight = [&](float x) {
    x = std::abs(x);
    if (x < 1)
      return ((12 - 9 * soft - 6 * sharp) * x * x * x + (-18 + 12 * soft + 6 * sharp) * x * x + 6 - 2 * soft) / 6;
    return ((-soft - 6 * sharp) * x * x * x + (6 * soft + 30 * sharp) * x * x + (-12 * soft - 48 * sharp) * x + 8 * soft + 24 * sharp) / 6;
  };
  return {weight(place + 1), weight(place), weight(1 - place), weight(2 - place)};
}

// Calls `get(x, y)` for the pixels of a picture, and `put(x, y, value)` for each one of the larger picture. `Value`: an array of floats
template <typename Value, typename Get, typename Put> void Stretch(int width, int height, int larger, float soft, const Get& get, const Put& put) {
  std::vector<std::array<float, 4>> weights(static_cast<std::size_t>(larger));
  std::vector<int> first(static_cast<std::size_t>(larger));
  for (int i = 0; i < larger; ++i) {
    const float place = (static_cast<float>(i) + 0.5f) / static_cast<float>(larger) - 0.5f;
    first[static_cast<std::size_t>(i)] = place < 0 ? -2 : -1;
    weights[static_cast<std::size_t>(i)] = Weights(place < 0 ? place + 1 : place, soft);
  }
  const auto mix = [&](int to, const auto& from) {
    const auto part = static_cast<std::size_t>(to % larger);
    Value out{};
    for (int i = 0; i < 4; ++i) {
      const Value value = from(to / larger + first[part] + i);
      for (std::size_t k = 0; k < out.size(); ++k)
        out[k] += weights[part][static_cast<std::size_t>(i)] * value[k];
    }
    return out;
  };
  std::vector<Value> rows(static_cast<std::size_t>(width * larger * height));
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width * larger; ++x)
      rows[static_cast<std::size_t>(y * width * larger + x)] = mix(x, [&](int from) { return get(from, y); });
  for (int y = 0; y < height * larger; ++y)
    for (int x = 0; x < width * larger; ++x)
      put(x, y, mix(y, [&](int from) { return rows[static_cast<std::size_t>(std::clamp(from, 0, height - 1) * width * larger + x)]; }));
}

// Where half of a pixel was covered, there is the edge of a letter. It is a little soft, so that it has no steps.
float Edge(float covered) {
  constexpr float kSoft = 0.2f;
  const float inside = std::clamp((covered - 0.5f + kSoft) / (2 * kSoft), 0.0f, 1.0f);
  return inside * inside * (3 - 2 * inside);
}

// `picture`: the word itself. `dark`: its dark picture, which has the shape of the letters. `isMade`: it is set from single letters
Image DrawAnew(const Image& picture, const Image& dark, SharpWords::Kind kind, bool isMade) {
  const bool isLight = kind == SharpWords::Kind::Light;
  const int larger = picture.height > 64 ? 2 : 4;
  const Shape letters = FindLetters(dark, kind == SharpWords::Kind::Gray);
  Image glow = FindGlow(picture, letters, kind);
  if (isMade)
    Smooth(glow);
  Shape large(picture.width * larger, picture.height * larger);
  using One = std::array<float, 1>;
  Stretch<One>(letters.width, letters.height, larger, 0.2f, [&](int x, int y) { return One{letters.Near(x, y)}; },
               [&](int x, int y, const One& value) {
                 large.At(x, y) = Edge(value[0]);
               });
  Image out(large.width, large.height);
  Stretch<Pixel>(glow.width, glow.height, larger, 1, [&](int x, int y) { return glow.Near(x, y); }, [&](int x, int y, Pixel value) {
    const auto cover = [&](float covered, float color) {
      for (std::size_t i = 0; i < 4; ++i)
        value[i] += ((i < 3 ? color : 255) - value[i]) * covered;
    };
    cover(large.Near(x, y), 0);
    if (isLight)
      cover(large.Near(x + kWhiteMove * larger, y + kWhiteMove * larger), 255);
    out.At(x, y) = value;
  });
  return out;
}

constexpr std::string_view kFolder = "data\\textures\\frontend\\";

using Kind = SharpWords::Kind;

Kind KindOf(std::string_view name) {
  const auto has = [&](std::string_view end) { return name.ends_with(end); };
  return has("-light.tga") ? Kind::Light : has("-dark.tga") || has("-night.tga") ? Kind::Dark : has("-grey.tga") || has("-greyedout.tga") ? Kind::Gray : Kind::None;
}

// Whether its letters have only half the size of those of the large English pictures
bool IsSmall(std::string_view name, const Image& image) {
  const bool isTranslated = name.substr(kFolder.size()).find('\\') != std::string_view::npos;
  return image.width <= 128 && (image.height == 32 || (isTranslated && image.height == 64));
}

} // namespace

// All spots of some large pictures, in a tree: each branch asks for one number of the look, so similar ones are near each other.
class SharpWords::Examples {
public:
  void Add(const Image& large) {
    const Image small = Halve(large), soft = Double(small);
    Image& lost = m_lost.emplace_back(large);
    for (std::size_t i = 0; i < lost.pixels.size(); ++i)
      for (std::size_t k = 0; k < 4; ++k)
        lost.pixels[i][k] -= soft.pixels[i][k];
    for (int y = 0; y < small.height; ++y)
      for (int x = 0; x < small.width; ++x)
        if (!HasNothing(small, x, y))
          m_spots.push_back({LookOf(small, x, y), static_cast<std::uint16_t>(m_lost.size() - 1), static_cast<std::int16_t>(x), static_cast<std::int16_t>(y)});
  }

  void Finish() {
    if (!m_spots.empty())
      Split(0, m_spots.size());
  }

  bool IsEmpty() const { return m_spots.empty(); }

  Image Enlarge(const Image& small) const {
    Image out = Double(small);
    std::vector<Pixel> sums(out.pixels.size());
    std::vector<float> weights(out.pixels.size());
    for (int y = 0; y < small.height; ++y)
      for (int x = 0; x < small.width; ++x) {
        if (HasNothing(small, x, y))
          continue;
        const Spot& spot = Find(LookOf(small, x, y));
        const Image& lost = m_lost[spot.picture];
        // The four large pixels, and a little of those around, so that neighbors fit together
        for (int down = -1; down <= 2; ++down)
          for (int right = -1; right <= 2; ++right) {
            const int toX = 2 * x + right, toY = 2 * y + down;
            if (toX < 0 || toY < 0 || toX >= out.width || toY >= out.height)
              continue;
            const bool isInside = down >= 0 && down <= 1 && right >= 0 && right <= 1;
            const float weight = isInside ? 3.0f : 1.0f;
            const auto place = static_cast<std::size_t>(toY * out.width + toX);
            const Pixel& more = lost.Near(2 * spot.x + right, 2 * spot.y + down);
            for (std::size_t i = 0; i < 4; ++i)
              sums[place][i] += weight * more[i];
            weights[place] += weight;
          }
      }
    for (std::size_t i = 0; i < out.pixels.size(); ++i) {
      Pixel& pixel = out.pixels[i];
      for (std::size_t k = 0; k < 4 && weights[i] > 0; ++k)
        pixel[k] += sums[i][k] / weights[i];
      pixel[3] = std::clamp(pixel[3], 0.0f, 255.0f);
      for (std::size_t k = 0; k < 3; ++k)
        pixel[k] = std::clamp(pixel[k], 0.0f, pixel[3]);
    }
    return out;
  }

private:
  struct Spot {
    Look look;
    std::uint16_t picture; // of m_lost
    std::int16_t x, y;     // in the small picture
  };
  struct Branch {
    std::size_t first, last; // of m_spots
    std::size_t number = 0;  // of the look; those below `border` are on the left
    int border = 0;
    int left = -1, right = -1; // none: a leaf
  };

  int Split(std::size_t first, std::size_t last) {
    constexpr std::size_t kLeaf = 24;
    const auto place = static_cast<int>(m_branches.size());
    m_branches.push_back({first, last});
    if (last - first <= kLeaf)
      return place;
    // The number that differs most
    std::array<double, kNumbers> sum{}, squares{};
    for (std::size_t i = first; i < last; ++i)
      for (std::size_t k = 0; k < kNumbers; ++k) {
        const double value = m_spots[i].look[k];
        sum[k] += value;
        squares[k] += value * value;
      }
    const auto count = static_cast<double>(last - first);
    std::size_t number = 0;
    double widest = 0;
    for (std::size_t k = 0; k < kNumbers; ++k)
      if (const double spread = squares[k] / count - sum[k] * sum[k] / count / count; spread > widest) {
        widest = spread;
        number = k;
      }
    const int border = static_cast<int>(sum[number] / count) + 1;
    const auto middle = static_cast<std::size_t>(
        std::partition(m_spots.begin() + static_cast<std::ptrdiff_t>(first), m_spots.begin() + static_cast<std::ptrdiff_t>(last), [&](const Spot& spot) { return spot.look[number] < border; }) -
        m_spots.begin());
    if (middle == first || middle == last)
      return place; // all are nearly the same
    const int left = Split(first, middle), right = Split(middle, last);
    Branch& branch = m_branches[static_cast<std::size_t>(place)];
    branch.number = number;
    branch.border = border;
    branch.left = left;
    branch.right = right;
    return place;
  }

  // The most similar one, or nearly: it looks at the most likely leaves first, and then stops.
  const Spot& Find(const Look& look) const {
    constexpr int kLeaves = 24;
    using Way = std::pair<int, int>; // how different it is at least, and the branch
    std::priority_queue<Way, std::vector<Way>, std::greater<>> ways;
    ways.emplace(0, 0);
    const Spot* best = &m_spots.front();
    int least = Difference(look, best->look);
    for (int leaves = 0; leaves < kLeaves && !ways.empty() && ways.top().first < least; ++leaves) {
      auto [distance, place] = ways.top();
      ways.pop();
      const Branch* branch = &m_branches[static_cast<std::size_t>(place)];
      while (branch->left >= 0) {
        const int beyond = look[branch->number] - branch->border;
        ways.emplace(std::max(distance, beyond * beyond), beyond < 0 ? branch->right : branch->left);
        branch = &m_branches[static_cast<std::size_t>(beyond < 0 ? branch->left : branch->right)];
      }
      for (std::size_t i = branch->first; i < branch->last; ++i)
        if (const int difference = Difference(look, m_spots[i].look); difference < least) {
          least = difference;
          best = &m_spots[i];
        }
    }
    return *best;
  }

  std::vector<Image> m_lost; // what the large pictures have more than their halves, softly doubled
  std::vector<Spot> m_spots;
  std::vector<Branch> m_branches;
};

SharpWords::SharpWords() = default;
SharpWords::~SharpWords() = default;

Texture SharpWords::SharpenLetters(const Texture& letters) {
  if (letters.format != Texture::Format::I4 || letters.levels != 1 || letters.width % 8 != 0 || letters.height % 8 != 0 || letters.width > 256 || letters.height > 256)
    return letters;
  // GX_TF_I4: blocks of 8x8 pixels, two in each byte
  constexpr int kLarger = 4;
  constexpr std::uint32_t kLevels = 3; // down to the size of the disc
  using One = std::array<float, 1>;
  const int width = letters.width, height = letters.height;
  Shape large(width * kLarger, height * kLarger);
  const auto get = [&](int x, int y) {
    x = std::clamp(x, 0, width - 1), y = std::clamp(y, 0, height - 1);
    const std::uint8_t both = letters.pixels[static_cast<std::size_t>((y / 8 * (width / 8) + x / 8) * 32 + y % 8 * 4 + x % 8 / 2)];
    return One{static_cast<float>(x % 2 == 0 ? both >> 4 : both & 15) / 15};
  };
  Stretch<One>(width, height, kLarger, 0.2f, get, [&](int x, int y, const One& value) { large.At(x, y) = Edge(value[0]); });

  Texture out;
  out.format = Texture::Format::I8;
  out.width = static_cast<std::uint16_t>(large.width);
  out.height = static_cast<std::uint16_t>(large.height);
  out.levels = kLevels;
  for (std::uint32_t level = 0; level < kLevels; ++level) {
    if (level > 0) {
      Shape half(large.width / 2, large.height / 2);
      for (int y = 0; y < half.height; ++y)
        for (int x = 0; x < half.width; ++x)
          half.At(x, y) = (large.At(2 * x, 2 * y) + large.At(2 * x + 1, 2 * y) + large.At(2 * x, 2 * y + 1) + large.At(2 * x + 1, 2 * y + 1)) / 4;
      large = std::move(half);
    }
    // GX_TF_I8: blocks of 8x4 pixels
    const std::size_t start = out.pixels.size();
    out.pixels.resize(start + TextureLevelSize(out.format, static_cast<std::uint32_t>(large.width), static_cast<std::uint32_t>(large.height)));
    for (int y = 0; y < large.height; ++y)
      for (int x = 0; x < large.width; ++x)
        out.pixels[start + static_cast<std::size_t>((y / 4 * (large.width / 8) + x / 8) * 32 + y % 4 * 8 + x % 8)] = static_cast<std::uint8_t>(large.At(x, y) * 255 + 0.5f);
  }
  return out;
}

namespace {

// -- Words that are kept for the next start --------------------------------------------------------------------------------
//
// A file for each: a header, then the pixels as in a Texture. The header has numbers with 8 bytes, lowest first: the version, the check
// sum of the small picture, width, height, and the check sum of the pixels.

constexpr std::uint64_t kVersion = 1; // must change when Examples makes other pictures than before
constexpr std::size_t kHeader = 5;

std::uint64_t CheckSum(const std::vector<std::uint8_t>& bytes) { // FNV-1a
  std::uint64_t sum = 0xCBF29CE484222325;
  for (const std::uint8_t byte : bytes)
    sum = (sum ^ byte) * 0x100000001B3;
  return sum;
}

std::filesystem::path FileOf(const std::filesystem::path& folder, std::string_view name) {
  std::string file(name.substr(kFolder.size()));
  std::replace(file.begin(), file.end(), '\\', '_');
  return folder / (file + ".word");
}

// Nothing if there is none, or if it is damaged, or comes from another picture or version
std::optional<Texture> LoadWord(const std::filesystem::path& file, const Texture& small) {
  std::ifstream in(file, std::ios::binary);
  const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in), {}};
  if (bytes.size() < kHeader * 8)
    return std::nullopt;
  std::array<std::uint64_t, kHeader> numbers{};
  for (std::size_t i = 0; i < kHeader * 8; ++i)
    numbers[i / 8] |= static_cast<std::uint64_t>(bytes[i]) << (i % 8 * 8);
  Texture out;
  out.width = static_cast<std::uint16_t>(small.width * 2);
  out.height = static_cast<std::uint16_t>(small.height * 2);
  out.pixels.assign(bytes.begin() + kHeader * 8, bytes.end());
  const bool isRight = numbers == std::array<std::uint64_t, kHeader>{kVersion, CheckSum(small.pixels), out.width, out.height, CheckSum(out.pixels)};
  return isRight && out.pixels.size() == TextureLevelSize(out.format, out.width, out.height) ? std::optional(std::move(out)) : std::nullopt;
}

// If it fails, the word is made again at the next start.
void SaveWord(const std::filesystem::path& file, const Texture& small, const Texture& large) {
  std::error_code error;
  std::filesystem::create_directories(file.parent_path(), error);
  std::filesystem::path unfinished = file;
  unfinished += ".new";
  std::ofstream out(unfinished, std::ios::binary);
  for (const std::uint64_t number : {kVersion, CheckSum(small.pixels), std::uint64_t{large.width}, std::uint64_t{large.height}, CheckSum(large.pixels)})
    for (int i = 0; i < 8; ++i)
      out.put(static_cast<char>(number >> (i * 8)));
  out.write(reinterpret_cast<const char*>(large.pixels.data()), static_cast<std::streamsize>(large.pixels.size()));
  out.close();
  if (out)
    std::filesystem::rename(unfinished, file, error);
  else
    std::filesystem::remove(unfinished, error);
}

} // namespace

bool SharpWords::IsWord(std::string_view name, const Texture& texture) {
  if (!name.starts_with(kFolder) || texture.format != Texture::Format::RGBA8 || texture.levels > 1 || texture.height > 128)
    return false;
  const std::string_view file = name.substr(name.rfind('\\') + 1);
  return KindOf(name) != Kind::None && (file.starts_with("opt_") || file.starts_with("options-") || file.starts_with("button-") || file.starts_with("game") || file.starts_with("lang_"));
}

Texture SharpWords::Sharpen(const std::string& name, const Texture& texture, const Read& read) {
  if (const auto made = m_made.find(name); made != m_made.end())
    return made->second;
  const auto load = [&](const std::string& from, const Texture& what) -> std::optional<Image> {
    auto image = Unpack(what);
    return image && IsSmall(from, *image) ? Enlarge(from, what, read) : image;
  };
  // For a word that the port sets itself, all letters come in the same size.
  const auto make = [&](const std::string& word) {
    const auto made = MakeWord(word, [&](const std::string& from) -> std::optional<Texture> {
      const auto found = read(from);
      const auto image = found ? load(from, *found) : std::nullopt;
      return image ? std::optional(Pack(*image, 1)) : std::nullopt;
    });
    return made ? Unpack(*made) : std::nullopt;
  };
  const bool isMade = texture.width == 0;
  auto picture = isMade ? make(name) : load(name, texture);
  if (!picture)
    return texture;
  const bool isLight = KindOf(name) == Kind::Light;
  std::optional<Image> dark;
  if (isMade) { // Both or none: else the word would change when it gets the focus.
    auto other = make(name.substr(0, name.rfind('-')) + (isLight ? "-dark.tga" : "-light.tga"));
    if (!other || other->width != picture->width || other->height != picture->height)
      return texture;
    if (isLight)
      dark = std::move(other);
  } else if (isLight) {
    // The dark picture of the same word
    const std::size_t end = name.rfind("light");
    for (const char* const other : {"dark", "night"}) // "opt_loadgame-night" has a name of its own
      if (const std::string from = name.substr(0, end) + other + name.substr(end + 5); !dark)
        if (const auto found = read(from))
          dark = load(from, *found);
  }
  if (isLight && (!dark || dark->width != picture->width || dark->height != picture->height))
    return texture;
  constexpr std::uint32_t kLevels = 3; // down to the size of the disc
  return m_made[name] = Pack(DrawAnew(*picture, dark ? *dark : *picture, KindOf(name), isMade), kLevels);
}

std::optional<SharpWords::Image> SharpWords::Enlarge(const std::string& name, const Texture& small, const Read& read) {
  const std::filesystem::path file = m_folder.empty() ? m_folder : FileOf(m_folder, name);
  if (const auto kept = file.empty() ? std::nullopt : LoadWord(file, small))
    return Unpack(*kept);
  const Kind kind = KindOf(name);
  std::unique_ptr<Examples>& examples = m_examples[kind];
  if (!examples) {
    examples = std::make_unique<Examples>();
    // Together they have nearly all letters, in all sizes.
    static constexpr const char* kWords[] = {"button",      "game1",       "game2",       "game3",        "game4",       "opt_cancel",      "opt_corrupt",  "opt_default",  "opt_empty",
                                             "opt_extras",  "opt_language", "opt_listening", "opt_newgame", "opt_ok",      "opt_off",         "opt_on",       "opt_rumble",   "opt_saveoptions",
                                             "opt_stereo",  "opt_surround", "opt_mono",     "opt_volume",   "opt_headphone", "options",       "lang_english", "lang_french",  "lang_german",
                                             "lang_italian", "lang_spanish"};
    const auto add = [&](const std::string& picture) {
      const auto texture = read(std::string(kFolder) + picture + ".tga");
      if (const auto large = texture ? Unpack(*texture) : std::nullopt; large && large->height == 64)
        examples->Add(*large);
    };
    if (kind == Kind::Gray) {
      add("opt_empty-greyedout");
      add("opt_saveoptions-grey");
    } else {
      for (const char* const word : kWords)
        add(std::string(word) + (kind == Kind::Light ? "-light" : "-dark"));
    }
    examples->Finish();
  }
  const auto image = Unpack(small);
  if (!image || examples->IsEmpty())
    return image;
  // Also when nothing is kept, it is rounded as in a file, so that the word always looks the same.
  const Texture large = Pack(examples->Enlarge(*image), 1);
  if (!file.empty())
    SaveWord(file, small, large);
  return Unpack(large);
}

} // namespace vexxed
