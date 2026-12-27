#include "graphics_entry.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace vexxed {
namespace {

constexpr std::string_view kFolder = "port\\";
constexpr float kLower = 6.514f; // each entry of the menu is this much below the one before

const TextPart* PictureOf(const LinkedLevel::Object& object) {
  const TextPart* const settings = object.widget ? object.widget->Find("w_bm") : nullptr;
  return settings ? settings : object.widget && object.widget->Find("actor_variables") ? object.widget->Find("actor_variables")->Find("w_bm") : nullptr;
}

void SetPicture(TextPart& part, const std::string& picture) {
  if (part.name == "w_bm")
    part.text = picture;
  for (TextPart& inner : part.parts)
    SetPicture(inner, picture);
}

// -- The picture -----------------------------------------------------------------------------------------------------------

// Where a letter is in a picture of the disc: the columns with its ink, and how much room it has at both sides for its glow
struct Letter {
  char name; // capitals are the large ones at the beginning
  const char* picture;
  int left, right, before, after;
};
constexpr Letter kLetters[] = {
    {'G', "back", 216, 246, 12, 1},     {'r', "extras", 137, 196, 3, 3}, // together with the "a" that it touches
    {'p', "headphone", 125, 139, 2, 2}, {'h', "headphone", 144, 162, 2, 3}, {'i', "listening", 173, 177, 4, 4}, {'c', "cancel", 147, 168, 4, 3},
    {'s', "extras", 203, 220, 3, 12},   {'f', "default", 95, 111, 4, 2},    {'k', "back", 96, 116, 1, 9},       {'a', "headphone", 67, 93, 2, 4},
    {'m', "rumble", 115, 144, 4, 4},    {'e', "back", 319, 335, 4, 12},     {'o', "back", 165, 192, 2, 12},
};
constexpr int kGap = 7, kEdge = 13, kHeight = 64, kUsualWidth = 256; // pixels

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

Texture Pack(Pixels& pixels) {
  Texture out;
  out.width = static_cast<std::uint16_t>(pixels.width);
  out.height = kHeight;
  out.pixels.resize(TextureLevelSize(out.format, out.width, out.height));
  ForPixels(pixels.width, kHeight, [&](int x, int y, std::size_t at) {
    std::uint8_t* const p = out.pixels.data() + at;
    const auto& [red, green, blue, alpha] = pixels.At(x, y);
    p[1] = red, p[32] = green, p[33] = blue, p[0] = alpha;
  });
  return out;
}

const char* WordIn(std::string_view name) {
  if (name.find("\\french\\") != std::string_view::npos)
    return "Grphismes";
  if (name.find("\\german\\") != std::string_view::npos)
    return "Grfik";
  if (name.find("\\spanish\\") != std::string_view::npos)
    return "Grficos";
  if (name.find("\\italian\\") != std::string_view::npos)
    return "Grfica";
  return "Grphics";
}

} // namespace

bool AddGraphicsEntry(LinkedLevel& options) {
  std::size_t entry = LinkedLevel::kNone, glow = entry, last = entry;
  std::uint32_t highest = 0;
  for (std::size_t i = 0; i < options.objects.size(); ++i) {
    highest = std::max(highest, options.objects[i].id);
    const TextPart* const picture = PictureOf(options.objects[i]);
    if (!picture)
      continue;
    const std::string name = picture->text;
    const auto is = [&](std::string_view wanted) { return name.size() >= wanted.size() && SameName(std::string_view(name).substr(name.size() - wanted.size()), wanted); };
    if (is("Opt_Default-Dark.tga"))
      entry = i;
    else if (is("Opt_Default-Light.tga"))
      glow = i;
    else if (is("Opt_SaveOptions-Dark.tga"))
      last = i;
  }
  if (entry == LinkedLevel::kNone || glow == LinkedLevel::kNone || last == LinkedLevel::kNone)
    return false;
  // What "Save options" does when it is chosen, but with another place to go, and without closing the menu
  const std::vector<Link>& saving = options.objects[last].links.All();
  const auto goes = std::find_if(saving.begin(), saving.end(), [](const Link& link) {
    return link.cause.kind == CauseKind::ControllerButton &&
           std::any_of(link.events.begin(), link.events.end(), [](const LinkEvent& event) { return event.kind == EventKind::Level && event.parameters.Text("ln").ends_with("SaveOptions.atr"); });
  });
  if (goes == saving.end())
    return false;
  Link chosen = *goes;
  std::erase_if(chosen.events, [](const LinkEvent& event) { return event.kind != EventKind::Level && event.kind != EventKind::PlaySound; });

  const std::map<std::uint32_t, std::uint32_t> ids{
      {options.objects[entry].id, highest + 1}, {options.objects[glow].id, highest + 2}, {options.objects[last].id, highest + 1}};
  const auto rename = [&](Link& link) {
    for (LinkEvent& event : link.events)
      if (const auto found = ids.find(event.id); found != ids.end())
        event.id = found->second;
  };
  for (LinkEvent& event : chosen.events)
    for (LinkParameters::Value& value : event.parameters.values) {
      if (value.name == "ln")
        value.text = kGraphicsPage;
      if (value.name == "do" && event.kind == EventKind::Level)
        value.number = 0x10; // on top
    }
  rename(chosen);

  // The messages "slide" and "exit" of the menu go to the new ones, too.
  for (LinkedLevel::Object& object : options.objects) {
    std::vector<Link> links = object.links.All();
    bool isChanged = false;
    for (Link& link : links)
      for (std::size_t i = link.events.size(); i > 0; --i) {
        LinkEvent event = link.events[i - 1];
        const std::string& told = event.parameters.Text("name");
        if (event.kind != EventKind::Name || (told != "slide" && told != "exit") || event.id == options.objects[last].id || !ids.contains(event.id))
          continue;
        event.id = ids.at(event.id);
        link.events.insert(link.events.begin() + static_cast<std::ptrdiff_t>(i), std::move(event));
        isChanged = true;
      }
    if (isChanged)
      object.links = LinkSet(std::move(links));
  }

  for (const std::size_t from : {entry, glow}) {
    LinkedLevel::Object copy = options.objects[from];
    copy.id = ids.at(copy.id);
    copy.name = from == entry ? "Graphics" : "Graphics Highlight";
    copy.position[1] -= kLower;
    copy.place[1][3] -= kLower;
    SetPicture(*copy.widget, std::string(kFolder) + (from == entry ? "graphics-dark.tga" : "graphics-light.tga"));
    std::vector<Link> links = copy.links.All();
    std::erase_if(links, [](const Link& link) { // what "Default" does when it is chosen
      return link.cause.kind == CauseKind::ControllerButton &&
             std::any_of(link.events.begin(), link.events.end(), [](const LinkEvent& event) { return event.kind == EventKind::Unhide; });
    });
    for (Link& link : links)
      rename(link);
    if (from == entry)
      links.push_back(chosen);
    copy.links = LinkSet(std::move(links));
    options.objects.push_back(std::move(copy));
  }
  return true;
}

bool AddGraphicsHint(LinkedLevel& pause, const std::string& word) {
  const auto ends = [](const LinkedLevel::Object& object, std::string_view picture) {
    const TextPart* const own = PictureOf(object);
    return own && own->text.size() >= picture.size() && SameName(std::string_view(own->text).substr(own->text.size() - picture.size()), picture);
  };
  const auto button = std::find_if(pause.objects.begin(), pause.objects.end(), [&](const auto& object) { return ends(object, "OSG_bf_a.tga"); });
  const auto text = std::find_if(pause.objects.begin(), pause.objects.end(), [](const auto& object) { return object.widget && SameName(object.name, "select"); });
  if (button == pause.objects.end() || text == pause.objects.end())
    return false;
  std::array<LinkedLevel::Object, 2> copies{*button, *text};
  const float move = -3 - copies[0].position[0]; // to the middle of the screen
  for (LinkedLevel::Object& copy : copies) {
    copy.id = 0;
    copy.links = {};
    copy.position[0] += move;
    copy.place[0][3] += move;
  }
  SetPicture(*copies[0].widget, "$/Data/Textures\\FrontEnd\\CONTROLS\\OSG_bf_x.tga");
  std::erase_if(copies[1].widget->parts, [](const TextPart& part) { return part.name == "w_tmf" || part.name == "w_tmn"; });
  copies[1].widget->parts.push_back({"w_t", word, {}, {}});
  for (LinkedLevel::Object& copy : copies)
    pause.objects.push_back(std::move(copy));
  return true;
}

bool IsGraphicsWord(std::string_view name) { return name.starts_with(kFolder); }

std::optional<Texture> MakeGraphicsWord(std::string_view name, const std::function<std::optional<Texture>(const std::string& name)>& read) {
  const std::string end = name.find("-light") != std::string_view::npos ? "-light.tga" : "-dark.tga";
  std::map<std::string_view, Pixels> pictures;
  std::vector<const Letter*> letters;
  int width = 2 * kEdge - kGap;
  for (const char* letter = WordIn(name); *letter != 0; ++letter) {
    const Letter* const found = std::find_if(std::begin(kLetters), std::end(kLetters), [&](const Letter& one) { return one.name == *letter; });
    letters.push_back(found);
    width += found->right - found->left + 1 + kGap;
    if (pictures.contains(found->picture))
      continue;
    const auto texture = read("data\\textures\\frontend\\opt_" + std::string(found->picture) + end);
    auto pixels = texture ? Unpack(*texture) : std::nullopt;
    if (!pixels)
      return std::nullopt;
    pictures.emplace(found->picture, std::move(*pixels));
  }
  // The menu stretches the picture to its place: a long word becomes narrower, as in the pictures of the disc.
  Pixels out{(std::max(width, kUsualWidth) + 3) / 4 * 4, {}};
  out.all.resize(static_cast<std::size_t>(out.width * kHeight));
  std::vector<bool> isFilled(static_cast<std::size_t>(out.width));
  int x = (out.width - width) / 2 + kEdge;
  for (const Letter* const letter : letters) {
    Pixels& from = pictures.at(letter->picture);
    if (letter->right + letter->after >= from.width)
      return std::nullopt;
    for (int column = letter->left - letter->before; column <= letter->right + letter->after; ++column) {
      const int to = x + column - letter->left;
      if (to < 0 || to >= out.width)
        continue;
      isFilled[static_cast<std::size_t>(to)] = true;
      for (int y = 0; y < kHeight; ++y) {
        const Pixels::Pixel& pixel = from.At(column, y);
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
  return Pack(out);
}

} // namespace vexxed
