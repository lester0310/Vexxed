#pragma once

#include "scene/glow_part.hpp"
#include "animation/face.hpp"
#include "audio/level_sounds.hpp"
#include "audio/mixer.hpp"
#include "audio/sound_output.hpp"
#include "audio/sound_player.hpp"
#include "collision/solid_world.hpp"
#include "creatures/creatures.hpp"
#include "files/animation.hpp"
#include "files/custom_worlds.hpp"
#include "files/film.hpp"
#include "files/font.hpp"
#include "files/game_disc.hpp"
#include "files/level.hpp"
#include "files/sound.hpp"
#include "files/texture.hpp"
#include "game/camera_shots.hpp"
#include "game/cheats.hpp"
#include "game/generators.hpp"
#include "game/hit_flash.hpp"
#include "game/hub.hpp"
#include "game/lasting_blows.hpp"
#include "game/level_effects.hpp"
#include "game/level_time.hpp"
#include "game/link_runner.hpp"
#include "game/picture_effects.hpp"
#include "game/portals.hpp"
#include "game/ring_game.hpp"
#include "game/rumble.hpp"
#include "game/screen_shake.hpp"
#include "game/sky.hpp"
#include "game/spot_shadows.hpp"
#include "game/tile_game.hpp"
#include "game/water_surface.hpp"
#include "mods/load_model.hpp"
#include "menu/action_buttons.hpp"
#include "menu/countdowns.hpp"
#include "menu/graphics_settings.hpp"
#include "menu/hud.hpp"
#include "menu/menu_screen.hpp"
#include "menu/stage.hpp"
#include "movies/movie_player.hpp"
#include "player/claw_fire.hpp"
#include "player/ground_blast.hpp"
#include "player/play.hpp"
#include "player/vexx_animator.hpp"
#include "player/vexx_posture.hpp"
#include "player/vexx_settings.hpp"
#include "player/vexx_sounds.hpp"
#include "scene/small_game_part.hpp"
#include "scene/sky_part.hpp"
#include "scene/water_part.hpp"
#include "video/camera_path.hpp"
#include "video/character.hpp"
#include "video/creature_things.hpp"
#include "video/flying_camera.hpp"
#include "video/frame_times.hpp"
#include "video/hit_looks.hpp"
#include "video/level_reactions.hpp"
#include "video/live_picture.hpp"
#include "video/model.hpp"
#include "video/particle_effects.hpp"
#include "video/rift.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace vexxed {

// Several models of a level use the same texture.

class SpotsPart {
public:
  void Load(GameFiles& files, TextureCache& cache, const LinkedLevel& links, std::vector<PlacedModel>& level);
  void Update(const LevelLinks& links, const SolidWorld& solids, std::vector<PlacedModel>& level,
              const Vector& camera, std::optional<SpotShadows::Vexx> vexx) const;

private:
  struct Data {
    SpotShadows all;
    std::size_t model; // in `level`
  };
  std::optional<Data> m_spots;
};

class PaintingsPart {
public:
  bool Empty() const { return m_paintings.empty(); }
  void Find(const LinkedLevel& links, const std::vector<std::vector<std::size_t>>& characterObjects,
            std::vector<PlacedCharacter>& levelCharacters);
  bool Draw(const LevelLinks& links, const std::vector<PlacedModel>& level,
            std::vector<PlacedCharacter>& levelCharacters, ParticleEffects* effects,
            const Matrix& camera, float seconds) const;

private:
  struct Painting { // shows another place of this level
    std::size_t object, character; // `character`: in `levelCharacters`; they are cloths that move
    float wide, high;              // degrees
  };
  std::vector<Painting> m_paintings;
};

class HitFlashesPart {
public:
  HitLooks& Looks() { return m_looks; }
  void Show(float passed, const std::optional<std::size_t>& vexxNumber, float unhurtableFor, float unhurtableTime,
            const std::vector<std::size_t>& creatureChars, const std::vector<float>& creatureHealths,
            std::vector<PlacedCharacter>& levelCharacters);
  void Restore(std::vector<PlacedCharacter>& levelCharacters) { m_looks.Restore(levelCharacters); }

private:
  HitLooks m_looks;
  VexxFlash m_vexx;
  std::vector<CreatureFlash> m_creatures;
};

struct Scene {
  // Standalone previews (texture, text, model, single effect)
  std::optional<Texture> picture;
  std::optional<Font> font;
  std::optional<Texture> fontTexture;
  std::string text;
  std::optional<Model> model;
  std::optional<Character> character;
  std::vector<Character::Vertex> characterVertices; // as they are at this moment
  std::optional<Animation> animation;
  struct Expressions { // of a character that has some
    Face face;
    FaceClip clip; // of its animation
    float before = 0;      // time of the last frame, in the animation
    float seconds = 0;     // the same, since the start
  };
  std::optional<Expressions> expressions;
  std::vector<Film> modelTextures;
  struct Effect { // the one that is shown alone
    std::size_t number;
    ParticleWorld::Handle handle;
    Vector low, high; // the box that the camera shows
  };
  std::optional<Effect> effect;

  // Level geometry, solids, and animated characters
  std::map<std::string, Performance> performances; // by file
  std::vector<PlacedModel> level; // the ground first
  SolidWorld solids;
  std::vector<PlacedModel> solidModels; // the same, to look at; made when it is needed
  bool showsSolids = false;
  bool wallsStopCamera = false;
  struct Movement {
    std::optional<Animation> animation;
    float speed;
    bool repeats;
    std::vector<Matrix> bones; // as they are at this moment; empty without an animation
    std::optional<Expressions> expressions;
    std::string file = {}; // of the animation
    float started = 0;     // when it began, in seconds since the start of the level
    float before = 0;      // its time in the last frame
    std::uint32_t carried = 4; // see TakePose
    bool backwards = false;    // play == 3: once and backwards
  };
  std::vector<PlacedCharacter> levelCharacters;
  std::vector<Movement> movements; // one for each of them
  float seconds = 0;               // since the start of the level, for them
  std::map<std::string, Animation> otherAnimations; // of characters that a link can let do something else
  std::map<std::string, Expression> otherExpressions; // facial expressions of mode changes (e.g. Darby)
  std::optional<Level::Start> start;
  bool hasGivenStart = false; // by --from: no performance takes Vexx away from there
  std::string levelFile;
  std::optional<float> lowest; // Level::lowest
  std::array<float, 3> levelLow{}, levelHigh{}; // corners of the box that the camera shows
  std::optional<FlyingCamera> flying;   // once the player has moved the camera
  bool isFlying = false;    // the player moves the camera instead

  // Vexx and his effects
  struct Vexx {
    VexxSettings settings;
    VexxAnimator::Animations animations;
    VexxAnimator animator;
    VexxPosture posture;
    std::optional<Face> face;
    std::array<FaceClip, kClips> faceClips;
    std::size_t number; // in `levelCharacters`
    Play play;
    bool isSwallowed = false; // by Rex, so that nobody sees him while he dies
    bool wasHeld = false;     // in the last frame
    // How he can look, by file: as links or the player want it, see vexx_looks.hpp
    struct Look {
      Character character;
      std::vector<Film> textures;
      std::optional<ExpressionTargets> face; // null: it does not move
    };
    std::map<std::string, Look> looks{};
    std::string look{};      // the file of the one that he has now
    std::string linksLook{}; // the same, as the links want it
    std::size_t wings = LevelLinks::kNone; // the object
    ClawFire fire{};
    std::array<std::size_t, 2> burning{LevelLinks::kNone, LevelLinks::kNone}; // the objects on his claws
  };
  std::optional<Vexx> vexx; // when the player moves him
  // The effects of what he does, such as the light behind his claws, or dust when he lands
  struct VexxEffects {
    struct Playing {
      EffectStart start;
      ParticleWorld::Handle handle;
    };
    std::size_t object;        // he, in `links`
    LinkRunner runner; // of his links
    std::map<std::string, std::size_t> numbers; // of the files in `effects`
    std::vector<Playing> playing; // those that follow him
    Clip clip = Clip::Count;
    float charging = 0; // seconds
    int stabs = 0;      // see Vexx::Stabs
    int attack = 0;     // the number of his last one: each attack hits everybody once
    std::optional<Blow> blow{}; // the last one of it that goes with his hand
    LastingBlows lasting{};
    std::vector<Matrix> bones{}; // as they are at this moment
    GroundBlast blast{};
  };
  std::optional<VexxEffects> vexxEffects;
  // Of Vexx, that links show, by their names in small letters. Their times are those of one picture.
  std::map<std::string, FaceClip::Cue> expressionsOfLinks;
  float vexxFreeIn = 0;    // seconds until the player moves him again after the last fall of the Sumo; 0: not waiting
  struct Run { // a scene lets him run to this place
    Vector goal{};
    std::optional<Vector> looksAt{}; // when he is there, he stands and looks to it
    float stood = 0;                         // seconds
    float sinceCheck = 0, wayLeft = -1;      // whether something stops him
    float jumpsFor = 0;
    float timeLeft = 0; // seconds, if it is not 0
    bool canJump = true;
  };
  std::optional<Run> vexxRuns;
  bool HidesVexx() const { // TODO: let him fade
    if (!vexxEffects || !reactions)
      return false;
    const auto& state = reactions->Links().Get(vexxEffects->object);
    return !state.isRendered || state.opacity < 0.5f;
  }

  // Creatures, generators, and hit flashes
  struct Creatures {
    struct Show {
      std::size_t object = 0, character = 0; // in `links` and in `levelCharacters`
      const CreatureSettings::Clip* clip = nullptr;
      Transition transition; // to this clip
      float before = 0; // its time in the last frame
      std::vector<Animation::Key> pose, old; // `old`: how it was when the animation changed
      float blended = 0;
      Vector position{}; // where it was put last
      std::optional<float> deadFor{}; // seconds, if it will come back
      int returned = 0;               // so often it did
      float neck = 0;                 // see BendNeck
      float headAside = 0;            // see TurnHead; there `neck` is how far down
      std::size_t ball = LinkedLevel::kNone; // of the Mummy, in `links`
      std::optional<Face> face{};
      std::map<std::string, FaceClip> faceClips{};
    };
    vexxed::Creatures all; // always the same chances, so that a recording can be repeated
    std::vector<Show> shows; // one for each in `all`
    std::unique_ptr<CreatureThings> things; // what they hold and throw
    struct Later {
      Character character;
      std::vector<Film> textures;
      std::optional<ExpressionTargets> targets{};
      std::optional<std::pair<FaceClip::Cue, BlinkNames>> blink{};
      std::map<std::string, FaceClip> faceClips{};
    };
    std::map<const LinkedLevel::Type*, Later> later; // how those look that they can become
    std::vector<std::pair<std::size_t, std::shared_ptr<const LinkedLevel::Type>>> becoming; // objects that change into this type
  };
  std::optional<Creatures> creatures;
  // The camera that drew the last picture, which a scene, a menu or a path may have placed elsewhere than behind Vexx
  struct DrawnCamera {
    Matrix view;
    int fieldOfView; // degrees, up and down
  };
  std::optional<DrawnCamera> drawnCamera;
  struct Birth {
    std::size_t owner; // in `links`
    std::string file;
    Vector place;
  };
  std::vector<Birth> births; // of small Goo Beasts
  std::optional<Generators> generators;
  HitFlashesPart hits;

  // Stage, HUD, widgets, and small games
  std::unique_ptr<Hud> hud; // his health and what he has; null: it is not shown
  // Scenes that the links of the level play: they move the camera, show texts, and can take the controller away from the player.
  std::optional<CameraShots> shots;
  std::unique_ptr<Stage> stage; // null: without texts
  std::uint32_t heldButtons = 0;        // in the last frame
  std::uint32_t linkButtons = 0;        // the same for the links
  std::unique_ptr<MenuScreen> widgets; // texts and pictures of the level on the screen; null: there are none
  SmallGamePart smallGame;
  bool PlayerMovesVexx() const {
    return (!reactions || reactions->Links().VexxListens()) && !(stage && stage->HasController()) && !smallGame.HoldsVexx() && !WatchesOnPhone();
  }
  // Some scenes, as the one after the heart of the first level, leave him the controller while the bars are there. Buttons for fingers would
  // lie over them, so on a phone the bars always mean that the player only watches.
  bool WatchesOnPhone() const { return showsActions && stage && stage->WantsBars(); }

  // Effects, reactions, sky, water, shadows, and timing
  std::unique_ptr<ParticleEffects> effects; // null: there are none
  std::optional<LinkedLevel> links;
  std::unique_ptr<LevelReactions> reactions; // null: the level has no links
  SkyPart sky;
  SpotsPart spots;
  GlowPart glow;
  WaterPart water;
  struct Door { // to another level; without a name, this one begins again
    std::string level, entrance;
    bool isDeath = false;
    bool isFresh = false; // what Vexx has taken and what is not saved is as at his first visit
  };
  std::optional<Door> door; // Vexx has gone through it
  std::optional<vexxed::Level::Start> checkpoint; // where he begins again after his death, instead of the start of the level
  enum class Saving { No, Wanted, Now };
  Saving saving = Saving::No; // the game, after he has taken a heart
  bool isGameOver = false;    // he has lost his last life
  bool hadBars = false;       // the dark bars of a scene
  float listensIn = 0;        // seconds until Vexx has the controller again after them; 0: not waiting
  bool knowsDeath = false;    // the links of Vexx have heard of his death
  bool hasTouchButtons = false; // the buttons for fingers are shown, so the HUD makes room for them
  bool hasGameOver = false;   // there are menus that can show that
  ScreenFlashes flashes;
  bool fadesOut = false; // Vexx is dead, and the picture gets black
  ScreenShakes shakes;
  Rumble rumble; // of the controller
  int collectedPower = 0; // the points of the combo that are in the power of his claws already
  LevelTime time;
  Countdowns countdowns;
  bool hasSilentClock = false;
  ScreenTexts texts;
  PictureEffects pictureEffects;
  FrameTimes times;
  bool showsTimes = false;

  // Audio and movies
  struct Sounds {
    std::shared_ptr<GameDisc> disc; // sounds are read when they are needed
    SoundFiles files;
    Mixer mixer{SoundOutput::kRate};
    SoundPlayer player;
    std::optional<Sound> ownMusic; // of a level that players have made: the sound kOwnMusic
    static constexpr int kOwnMusic = 10000000; // more than any number of the game
    std::optional<int> first; // to play at the start
    std::optional<int> firstFollowUp; // looping track after an introduction
    std::optional<int> dayMusic, nightMusic;
    bool isNightMusic = false;
    // The links for the music play that of the day from 0.145833 to 0.854167 of a day: from 3:30 to 20:30
    static bool IsNight(float dayFraction) { return dayFraction < 0.145833f || dayFraction > 0.854167f; }
    VexxSounds vexx;
    LevelSounds level{player};

    Sounds(std::shared_ptr<GameDisc> opened, SoundFiles found)
        : disc(std::move(opened)), files(std::move(found)),
          player(mixer, {[this](int number) { return number == kOwnMusic ? OwnInfo() : files.ReadInfo(number, error); },
                         [this](int number) { return number == kOwnMusic ? ownMusic : files.ReadSound(number, error); }},
                 std::random_device{}()) {}
    static std::optional<SoundInfo> OwnInfo() {
      SoundInfo info;
      info.dataNumber = kOwnMusic;
      info.type = SoundInfo::Type::Stream;
      info.category = SoundInfo::Category::Music;
      info.priority = 1000;
      info.volume = 0.8f;
      info.fadeOut = 1;
      info.plays = 0;
      return info;
    }
    std::string error; // of the last sound that could not be read
  };
  struct Movie {
    std::shared_ptr<GameDisc> disc; // it is read while it plays
    Mixer mixer{SoundOutput::kRate};
    std::unique_ptr<MoviePlayer> player;
  };
  std::unique_ptr<Movie> movie;           // null: something else is shown
  std::optional<CameraPath> path; // of the camera, for a video
  std::string ownMusic; // the file, see Level::Extras; or empty
  std::unique_ptr<Sounds> sounds; // null: the program is silent

  // Links to app state, saved values, and menus
  const LevelLinks::SavedValues* firstValues = nullptr; // of a new game; null: all 0
  const LevelLinks::SavedValues* passingValues = nullptr; // what his death sets back
  int language = 2; // see LevelLinks::Language
  LevelLinks::Output* menus = nullptr; // for a level that is a part of the menus
  LevelLinks::Output* menusOnTop = nullptr; // for one in which Vexx plays: its links can open menus
  const GraphicsSettings* graphics = nullptr;
  Cheats* cheats = nullptr;
  std::map<std::string, std::vector<LevelLinks::LeftBehind>>* leftBehind = nullptr;

  const GraphicsSettings& Graphics() const {
    static const GraphicsSettings kDefault{};
    return graphics ? *graphics : kDefault;
  }

  // Hub, portals, paintings, and rifts
  Hub hub;
  std::optional<CustomWorld> world; // that a player has made: Vexx comes back to it instead of the hub
  std::optional<Portals> portals;
  std::optional<std::size_t> cameraFocus, steeringObject; // see HandleCamera
  bool hasFightCamera = true; // see PrepareCamera
  PaintingsPart paintings;
  // The level behind the rift that is open. It stands still until Vexx is there.
  struct Behind {
    Portals::Way way;
    std::string error;
    std::future<std::unique_ptr<Scene>> loading; // valid until it is there
    std::unique_ptr<Scene> scene;                // null: it could not be opened
    std::size_t object = 0;                      // the rift here; several can lead to the same place
    std::optional<Matrix> through;       // from this level to it
    std::optional<RiftSurface> surface;  // of the other side
    Vector place{}; // of the rift, in the other level
    RiftCut cut;
    RiftCut cutHere;                     // of this level, without what is behind the rift
    bool isNew = true;                           // it was not drawn yet
  };
  // The level from which Vexx has come, as long as the camera is still in it: the picture is one of that level, with this one in the rift.
  struct Left {
    Scene* scene;
    Portals::Opening opening; // in it
    Matrix through;           // from it to this level
    RiftCut cut;              // of its models
  };
  std::optional<Portals::Opening> opening;
  std::unique_ptr<Behind> behind;
  std::optional<RiftSurface> cameFrom; // until the camera is through too
  RiftCut cut;                          // for this time
  std::optional<Left> left;                     // for this time

  Mixer* FindMixer() { return sounds ? &sounds->mixer : movie ? &movie->mixer : nullptr; }
};

} // namespace vexxed
