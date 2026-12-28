// Plays a movie: gives its sound to the mixer and has the picture that belongs to it at each moment.
#pragma once

#include "audio/mixer.hpp"
#include "movies/movie_file.hpp"
#include "movies/movie_picture.hpp"
#include "movies/movie_source.hpp"

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace vexxed {

class MoviePlayer {
public:
  enum class State {
    Playing,
    Finished, // it was shown to its end, or the rest cannot be read: see Error
    Skipped,
  };

  // `track`: of the sound, see MovieTrack. `mixer`: may be null, then the movie is silent. It must live longer than the player,
  // and can play only one movie at a time. `volume`: from 0 to 1, as the links of the levels say it.
  // `start`: in seconds; everything before it is left out.
  // Returns nothing, and a message in `error`, if the movie has no such track, or its first picture is damaged.
  static std::unique_ptr<MoviePlayer> Open(MovieFile file, std::uint32_t track, Mixer* mixer, float volume, std::string& error,
                                           float start = 0);
  static std::unique_ptr<MoviePlayer> Open(std::unique_ptr<MovieSource> source, std::uint32_t track, Mixer* mixer, float volume,
                                           std::string& error, float start = 0);
  ~MoviePlayer(); // ends the sound, too
  MoviePlayer(const MoviePlayer&) = delete;
  MoviePlayer& operator=(const MoviePlayer&) = delete;

  // Goes on by this many seconds. Call it once in each frame; while paused, nothing advances.
  void Update(float seconds);
  void Pause();
  void Resume();
  void Skip();

  State Now() const { return m_state; }
  bool IsPaused() const { return m_paused; }
  float Seconds() const { return static_cast<float>(m_seconds); } // since its start
  const MovieFile::Info& About() const { return m_source->About(); }
  // There is always one, also after the end: the last one that was shown.
  const Texture& Picture() const { return m_picture; }
  const std::string& Error() const { return m_error; } // empty: everything could be read

private:
  MoviePlayer(std::unique_ptr<MovieSource> source, std::uint32_t track, Mixer* mixer) : m_source(std::move(source)), m_track(track), m_mixer(mixer) {}
  bool HasSound() const { return m_mixer && About().channels != 0; }
  void ReadAhead();
  void ShowPicture();

  std::unique_ptr<MovieSource> m_source;
  std::uint32_t m_track;
  Mixer* m_mixer;
  State m_state = State::Playing;
  bool m_paused = false;
  double m_seconds = 0;
  std::uint64_t m_soundStart = 0;
  double m_soundOffset = 0; // the moment of the movie at that place, in seconds
  std::deque<std::vector<std::uint8_t>> m_waiting; // pictures that were read, but not shown
  std::uint32_t m_shown = 0;                       // number of the picture in `m_picture`, counted from 1
  Texture m_picture;
  std::vector<std::int16_t> m_samples;
  std::string m_error;
};

} // namespace vexxed
