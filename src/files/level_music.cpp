#include "level_music.hpp"

#include "compiled_text.hpp"
#include "tree_archive.hpp"

#include <charconv>
#include <string_view>
#include <utility>
#include <vector>

namespace vexxed {
namespace {

using Parts = std::vector<TextPart>;

constexpr char kAdministrator[] = "data\\actors\\devices\\autospawnadministrator\\autospawnadministrator.atr";
constexpr int kMusicItem = 109; // in data\History\Game.hst

int Integer(const TextPart& part, const char* name) {
  const TextPart* const found = part.Find(name);
  const double number = found ? found->Number() : 0;
  return number > -1e9 && number < 1e9 ? static_cast<int>(number) : 0;
}

std::string_view Text(const TextPart& part, const char* name) {
  const TextPart* const found = part.Find(name);
  return found ? std::string_view(found->text) : std::string_view();
}

Parts Read(const std::string& name, const Level::ReadFile& read) {
  std::string error;
  const auto data = read(name, error);
  auto parts = data ? ParseCompiledText(*data, error) : std::nullopt;
  return parts ? std::move(*parts) : Parts{};
}

// Calls `use(cause, events)` for every link, however deep it is.
template <class Use> void ForEachLink(const Parts& parts, const Use& use) {
  for (const TextPart& part : parts) {
    const TextPart* const cause = part.name == "link" ? part.Find("cause") : nullptr;
    const TextPart* const events = cause ? part.Find("events") : nullptr;
    if (events)
      use(*cause, events->parts);
    else
      ForEachLink(part.parts, use);
  }
}

bool IsMusicItem(const TextPart& event, const char* file, const char* item) {
  return Integer(event, item) == kMusicItem && CleanFileName(Text(event, file)).ends_with("\\game.hst");
}

// Of the sounds that these events start, the best introduction and looping track for music
struct Best {
  int loop = 0, loopRank = 0;
  int intro = 0, introRank = 0;

  void Look(const Parts& events, const ReadSoundInfo& readInfo, bool onlyMusic) {
    constexpr int kPlay = 1; // CSoundLinkEvent: 1 plays, 2 stops, 16 removes
    for (const TextPart& event : events) {
      // Like S=6085, or S=5590,V=2,0
      const std::string_view sound = Text(event, "soundfile");
      int found = 0;
      if (event.text != "Play sound" || Integer(event, "a") != kPlay || !sound.starts_with("S=") ||
          std::from_chars(sound.data() + 2, sound.data() + sound.size(), found).ec != std::errc())
        continue;
      const auto info = readInfo(found);
      const bool isMusic = info && info->category == SoundInfo::Category::Music;
      if (!info || (onlyMusic && !isMusic))
        continue;
      // Some levels start a short introduction first, and the music that repeats some seconds later.
      const int its = 1 + (isMusic ? 1 : 0);
      if (info->plays == 0) {
        if (its > loopRank)
          loop = found, loopRank = its;
      } else {
        if (its > introRank)
          intro = found, introRank = its;
      }
    }
  }

  bool HasAny() const { return loop != 0 || intro != 0; }
  LevelMusic Track() const { return {intro, loop}; }
};

} // namespace

LevelMusic FindLevelMusicTrack(const std::string& name, const Level::ReadFile& read, const ReadSoundInfo& readInfo, bool isNight) {
  Parts links;
  for (const TextPart& actor : Read(name, read)) {
    for (const TextPart& property : actor.parts) {
      if (property.name != "actorinstances" || property.text.empty())
        continue;
      std::string file = CleanFileName(property.text); // Y:\Data\... or $\Data\...
      if (const std::size_t root = file.find("data\\"); root != std::string::npos)
        file.erase(0, root);
      for (TextPart& part : Read(file, read))
        links.push_back(std::move(part));
    }
  }

  constexpr int kEntered = 1024, kLeft = 2048;
  Best entered, setUp;
  int place = 0; // of the nine
  ForEachLink(links, [&](const TextPart& cause, const Parts& events) {
    if (cause.text == "Setup")
      setUp.Look(events, readInfo, true);
    if (cause.text != "Level.")
      return;
    const int moments = Integer(cause, "an");
    if ((moments & kEntered) != 0)
      entered.Look(events, readInfo, true);
    for (const TextPart& event : events) {
      if (place == 0 && (moments & kLeft) == 0 && event.text == "Hist" && IsMusicItem(event, "hstf", "itm"))
        place = Integer(event, "val");
    }
  });
  if (entered.HasAny()) {
    LevelMusic track = entered.Track();
    if (track.loop == 0 && setUp.loop != 0)
      track.loop = setUp.loop;
    return track;
  }

  if (place != 0) {
    Best outside;
    ForEachLink(Read(kAdministrator, read), [&](const TextPart& cause, const Parts& events) {
      constexpr int kIsNight = 7; // the time is not between v1 and v2; 6: it is
      if (cause.text != "Name" || Text(cause, "name") != "PlayMusic")
        return;
      bool isPlace = false, isTime = false;
      for (const TextPart& event : events) {
        isPlace = isPlace || (event.text == "lc_hist" && IsMusicItem(event, "h", "n") && Integer(event, "v1") == place);
        isTime = isTime || (event.text == "lc_ch" && (Integer(event, "c") == kIsNight) == isNight);
      }
      if (isPlace && isTime)
        outside.Look(events, readInfo, false);
    });
    if (outside.HasAny())
      return outside.Track();
  }
  return setUp.Track();
}

std::optional<int> FindLevelMusic(const std::string& name, const Level::ReadFile& read, const ReadSoundInfo& readInfo, bool isNight) {
  const LevelMusic track = FindLevelMusicTrack(name, read, readInfo, isNight);
  if (track.loop != 0)
    return track.loop;
  if (track.intro != 0)
    return track.intro;
  return std::nullopt;
}

} // namespace vexxed
