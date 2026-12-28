#include "movie_player.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed {
namespace {

constexpr double kAhead = 0.5; // seconds of sound that wait in the mixer; the queue there has room for twice as much

// The movies of the GameCube: each picture is complete, so it is decoded only when it is shown.
class ThpSource : public MovieSource {
public:
  explicit ThpSource(MovieFile file) : m_file(std::move(file)) { m_info = m_file.About(); }
  bool HasNext() const override { return m_file.HasNext(); }
  std::optional<std::vector<std::uint8_t>> ReadNext(std::uint32_t track, std::vector<std::int16_t>* sound, std::string& error) override {
    auto part = m_file.ReadNext(error);
    if (!part)
      return std::nullopt;
    if (sound) {
      const std::size_t before = sound->size();
      if (!DecodeMovieSound(part->sound[track], m_info.channels, *sound, error))
        sound->resize(before);
    }
    return std::move(part->pixels);
  }
  bool Show(const std::vector<std::uint8_t>& picture, Texture& out, std::string& error) override {
    return m_decoder.Decode(picture.data(), picture.size(), m_info.width, m_info.height, out, error);
  }

private:
  MovieFile m_file;
  MoviePictureDecoder m_decoder;
};

} // namespace

std::unique_ptr<MovieSource> OpenThp(MovieFile file) { return std::make_unique<ThpSource>(std::move(file)); }

std::unique_ptr<MoviePlayer> MoviePlayer::Open(MovieFile file, std::uint32_t track, Mixer* mixer, float volume, std::string& error, float start) {
  return Open(OpenThp(std::move(file)), track, mixer, volume, error, start);
}

std::unique_ptr<MoviePlayer> MoviePlayer::Open(std::unique_ptr<MovieSource> file, std::uint32_t track, Mixer* mixer, float volume, std::string& error, float start) {
  if (file->About().tracks != 0 && track >= file->About().tracks) {
    error = "the movie does not have this language";
    return nullptr;
  }
  std::unique_ptr<MoviePlayer> player(new MoviePlayer(std::move(file), track, mixer));
  if (player->HasSound()) {
    // The volume counts twice, like in the table of the original's player (0x802A7FD8).
    player->m_soundStart = mixer->Queue().Start(player->About().rate, volume * volume);
  }
  const double speed = player->About().picturesPerSecond;
  const double last = player->About().pictures - 1.0;
  for (const auto first = static_cast<std::uint32_t>(std::clamp(start * speed, 0.0, last)); player->m_shown < first; ++player->m_shown) {
    if (!player->m_source->ReadNext(track, nullptr, error))
      return nullptr;
  }
  player->m_seconds = player->m_soundOffset = player->m_shown / speed;
  player->ReadAhead();
  player->ShowPicture();
  if (player->m_picture.pixels.empty()) {
    error = player->m_error;
    return nullptr;
  }
  return player;
}

MoviePlayer::~MoviePlayer() {
  if (HasSound())
    m_mixer->Queue().Stop();
}

void MoviePlayer::ReadAhead() {
  const double until = m_seconds + kAhead;
  while (m_source->HasNext() && m_error.empty() &&
         static_cast<double>(m_shown + m_waiting.size()) < until * static_cast<double>(About().picturesPerSecond)) {
    m_samples.clear();
    auto picture = m_source->ReadNext(m_track, HasSound() ? &m_samples : nullptr, m_error);
    if (HasSound() && !m_samples.empty())
      m_mixer->Queue().Add(m_samples);
    if (!picture)
      return;
    m_waiting.push_back(std::move(*picture));
  }
}

// Pictures that would come too late are left out.
void MoviePlayer::ShowPicture() {
  const auto wanted = static_cast<std::uint32_t>(m_seconds * static_cast<double>(About().picturesPerSecond) + 0.001) + 1;
  while (m_shown < wanted && !m_waiting.empty()) {
    const std::vector<std::uint8_t> pixels = std::move(m_waiting.front());
    m_waiting.pop_front();
    ++m_shown;
    if (m_shown < wanted && !m_waiting.empty())
      continue;
    Texture picture;
    if (m_source->Show(pixels, picture, m_error))
      m_picture = std::move(picture);
  }
}

void MoviePlayer::Update(float seconds) {
  if (m_state != State::Playing || m_paused)
    return;
  m_seconds += std::max(seconds, 0.0f);
  if (HasSound()) {
    // The sound card has its own clock, and the pictures follow it. Small differences are normal, because it takes the
    // sound in pieces.
    const SoundQueue& queue = m_mixer->Queue();
    const std::uint64_t played = queue.Played();
    if (played > m_soundStart && !queue.IsEmpty()) {
      constexpr double kNormal = 0.04, kTooMuch = 0.25;
      const double difference = static_cast<double>(played - m_soundStart) / m_mixer->Rate() + m_soundOffset - m_seconds;
      if (std::abs(difference) > kTooMuch)
        m_seconds += difference;
      else if (std::abs(difference) > kNormal)
        m_seconds += difference * 0.1;
    }
  }
  ReadAhead();
  ShowPicture();
  // Like the original, it ends with the pictures; the sound is up to 0.1 seconds longer, and silent there.
  if (m_seconds >= static_cast<double>(About().Seconds()) || (!m_error.empty() && m_waiting.empty())) {
    m_state = State::Finished;
    if (HasSound())
      m_mixer->Queue().Stop();
  }
}

void MoviePlayer::Pause() {
  if (m_state != State::Playing || m_paused)
    return;
  m_paused = true;
  if (HasSound())
    m_mixer->Queue().SetPaused(true);
}

void MoviePlayer::Resume() {
  if (m_state != State::Playing || !m_paused)
    return;
  m_paused = false;
  if (HasSound())
    m_mixer->Queue().SetPaused(false);
}

void MoviePlayer::Skip() {
  if (m_state != State::Playing)
    return;
  m_paused = false;
  m_state = State::Skipped;
  if (HasSound())
    m_mixer->Queue().Stop();
}

} // namespace vexxed
