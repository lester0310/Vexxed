#include "sharp_words.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <queue>
#include <utility>
#include <vector>

namespace vexxed {
namespace {

// Red, green, blue and alpha, from 0 to 255. The colors are already multiplied by alpha, so what is invisible does not count.
using Pixel = std::array<float, 4>;

struct Image {
  int width = 0, height = 0;
  std::vector<Pixel> pixels;

  Image(int w, int h) : width(w), height(h), pixels(static_cast<std::size_t>(w * h)) {}
  Pixel& At(int x, int y) { return pixels[static_cast<std::size_t>(y * width + x)]; }
  // Beside the picture, its edge goes on.
  const Pixel& Near(int x, int y) const { return pixels[static_cast<std::size_t>(std::clamp(y, 0, height - 1) * width + std::clamp(x, 0, width - 1))]; }
};

// GX_TF_RGBA8: blocks of 4x4 pixels, first alpha and red of all of them, then green and blue
std::size_t PlaceOf(int x, int y, int width) { return static_cast<std::size_t>((y / 4 * ((width + 3) / 4) + x / 4) * 64 + (y % 4 * 4 + x % 4) * 2); }

std::optional<Image> Unpack(const Texture& texture) {
  if (texture.format != Texture::Format::RGBA8 || texture.pixels.size() < TextureLevelSize(texture.format, texture.width, texture.height))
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

Texture Pack(const Image& image) {
  Texture out;
  out.width = static_cast<std::uint16_t>(image.width);
  out.height = static_cast<std::uint16_t>(image.height);
  out.pixels.resize(TextureLevelSize(out.format, out.width, out.height));
  for (int y = 0; y < image.height; ++y)
    for (int x = 0; x < image.width; ++x) {
      std::uint8_t* const p = out.pixels.data() + PlaceOf(x, y, image.width);
      const Pixel& pixel = image.Near(x, y);
      const float alpha = std::clamp(pixel[3], 0.0f, 255.0f);
      const auto color = [&](float value) { return static_cast<std::uint8_t>(alpha < 1 ? 0 : std::clamp(value * 255 / alpha, 0.0f, 255.0f) + 0.5f); };
      p[0] = static_cast<std::uint8_t>(alpha + 0.5f);
      p[1] = color(pixel[0]), p[32] = color(pixel[1]), p[33] = color(pixel[2]);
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

std::string KindOf(std::string_view name) {
  return name.find("-light") != std::string_view::npos ? "light" : name.find("-grey") != std::string_view::npos ? "gray" : "dark";
}

constexpr std::string_view kFolder = "data\\textures\\frontend\\";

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

bool SharpWords::IsSmall(std::string_view name, const Texture& texture) {
  if (!name.starts_with(kFolder) || texture.format != Texture::Format::RGBA8 || texture.levels > 1)
    return false;
  const std::string_view rest = name.substr(kFolder.size()), file = rest.substr(rest.rfind('\\') + 1);
  const bool isTranslated = file.size() < rest.size();
  const bool isWord = file.starts_with("opt_") || file.starts_with("options-") || file.starts_with("button-") || file.starts_with("game");
  return isWord && ((texture.width <= 128 && texture.height == 32) || (isTranslated && texture.width == 128 && texture.height == 64));
}

Texture SharpWords::Enlarge(const std::string& name, const Texture& small, const Read& read) {
  if (const auto made = m_made.find(name); made != m_made.end())
    return made->second;
  const auto image = Unpack(small);
  if (!image)
    return small;
  const std::string kind = KindOf(name);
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
    if (kind == "gray") {
      add("opt_empty-greyedout");
      add("opt_saveoptions-grey");
    } else {
      for (const char* const word : kWords)
        add(word + ("-" + kind));
    }
    examples->Finish();
  }
  if (examples->IsEmpty())
    return small;
  return m_made[name] = Pack(examples->Enlarge(*image));
}

} // namespace vexxed
