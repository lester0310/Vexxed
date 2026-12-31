// What a link wants of Vexx and the port does not do: the game warns about it once. See docs/notes/links.md.
#include "level_links.hpp"

#include <cstdio>
#include <string>
#include <string_view>

namespace vexxed {

// The channels of his object that a link may change.
bool LevelLinks::ChannelReachesVexx(int channel) {
  using namespace output_channel;
  return (channel >= kX && channel < kLocalX + 3) || (channel >= kMoveX && channel < kMoveX + 3) || channel == kAngleX + 1 || channel == kOpacity ||
         channel == kFractionOfDay || channel == kHealth || channel == kSpeed || (channel >= kSpeedX && channel < kLocalSpeedX + 3);
}

std::string LevelLinks::MissingForVexx(const LinkEvent& event) {
  const LinkParameters& parameters = event.parameters;
  char text[96] = "";
  switch (event.kind) {
    case EventKind::Set:
      if (const std::uint32_t rest = (parameters.Bits("on") | parameters.Bits("off")) & ~VexxBits::kAll; rest != 0)
        std::snprintf(text, sizeof text, "Set: the settings 0x%X", rest);
      break;
    case EventKind::ChangeChannel:
      if (const int channel = parameters.Integer("tach") + 1; !ChannelReachesVexx(channel))
        std::snprintf(text, sizeof text, "ChCh: the channel %d", channel);
      break;
    case EventKind::Hide:
    case EventKind::Unhide:
    case EventKind::TurnInvisible:
    case EventKind::TurnVisible:
    case EventKind::TurnOffCollision:
    case EventKind::TurnOnCollision:
    case EventKind::Hold:
    case EventKind::Release:
      break;
    default: {
      const std::string_view name = NameOf(event.kind);
      std::snprintf(text, sizeof text, "%.*s: the whole event", static_cast<int>(name.size()), name.data());
    }
  }
  return text;
}

} // namespace vexxed
