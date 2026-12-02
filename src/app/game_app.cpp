#include "app/game_app.h"

#include <ctime>

#include <SDL3/SDL_events.h>

#include "core/log.h"
#include "core/paths.h"
#include "ui/registry.h"

namespace hr::app {

namespace hlog = core::log;

GameApp::GameApp(const core::Vfs& vfs, core::Settings& settings, GameAppConfig cfg)
    : vfs_(vfs), settings_(settings), cfg_(std::move(cfg))
{
}

GameApp::~GameApp()
{
    menu_.reset(); // screens reference everything below
    sounds_.reset();
    device_.close();
}

bool GameApp::init(std::string& error)
{
    // Game_Main (0x46de10) order: gameoptions.ini, archive, srand, profiles, sounds, SETTINGS.CFG, HiScores.cfg.
    std::error_code ec;
    std::filesystem::create_directories(cfg_.saveDir, ec);
    rng_.seed(static_cast<std::uint32_t>(std::time(nullptr)));
    std::string err;
    if (!data_.load(vfs_, err, core::readGameOptions(cfg_.gameDir, &vfs_))) {
        error = "game data: " + err;
        return false;
    }
    career_ = std::make_unique<game::Career>(data_, rng_);
    profiles_ = std::make_unique<save::ProfileManager>(cfg_.saveDir);
    profiles_->loadMaster(career_.get());
    if (profiles_->count() > 0 && !profiles_->load(profiles_->currentIndex(), *career_))
        hlog::warn("profile {} could not be loaded", profiles_->currentIndex());

    samples_ = std::make_unique<audio::SampleCache>(vfs_);
    soundSys_ = std::make_unique<audio::SoundSystem>(mixer_, *samples_);
    std::string soundErrors;
    sounds_ = std::make_unique<audio::GameSounds>(*soundSys_, &soundErrors);
    if (!soundErrors.empty()) hlog::warn("sounds: {}", soundErrors);
    if (!device_.open(mixer_, settings_.audio.device, err, cfg_.audioDriver)) hlog::warn("audio device: {}", err);

    if (!options_.load(cfg_.saveDir / "SETTINGS.CFG")) hlog::warn("SETTINGS.CFG could not be read; defaults used");
    if (!hiscores_.load(cfg_.saveDir / "HiScores.cfg")) hlog::warn("HiScores.cfg could not be read");

    input::InputConfig ic;
    if (!input::loadInputConfig(cfg_.inputPath, ic, err)) hlog::warn("input: {}", err);
    input::applyGameOptionsController(ic, data_.gameOptions.controller); // CONTROLLER line 6
    input_.config() = std::move(ic);
    input_.setTuning(input::Tuning::from(settings_));
    input_.openAttachedDevices();
    pinAnyDeviceJoystickBindings();

    ui::Services s;
    s.vfs = &vfs_;
    s.settings = &settings_;
    s.settingsPath = cfg_.settingsPath;
    s.saveDir = cfg_.saveDir;
    s.options = &options_;
    s.profiles = profiles_.get();
    s.career = career_.get();
    s.hiscores = &hiscores_;
    s.sounds = sounds_.get();
    s.input = &input_;
    s.inputConfigPath = cfg_.inputPath;
    s.applyAudio = [this] { applyAudio(); };
    s.quickRace = [this] { // MainMenu_QuickRace (0x440a60)
        race::setPendingRace(race::quickRaceSetup(*career_, vfs_));
        return true;
    };
    s.startRace = [this] {
        auto setup = race::takePendingRace();
        if (!setup) return false;
        race::RaceServices rs;
        rs.vfs = &vfs_;
        rs.renderer = menu_->painter().renderer();
        rs.sound = soundSys_.get();
        rs.gameSounds = sounds_.get();
        rs.input = &input_;
        rs.career = career_.get();
        rs.sensitivity = options_.get(ui::opt::Sensitivity);
        rs.textureDetailLow = options_.get(ui::opt::TextureDetail) == 0;
        rs.painter = &menu_->painter();
        rs.saveDir = cfg_.saveDir;
        rs.saveProfile = [this] { return profiles_ && profiles_->count() > 0 && profiles_->saveCurrent(*career_); };
        rs.recordHiScore = [this](double et) { hiscores_.insert(career_->profile().name(), et); };
        std::string err;
        race_ = race::RaceMode::create(rs, *setup, winW_, winH_, err);
        if (!race_) hlog::error("race: {}", err);
        return race_ != nullptr;
    };
    menu_ = std::make_unique<ui::MenuSystem>(std::move(s));
    applyAudio(); // start-up volumes (original: level * 1/12 here, * 0.1 on the sound screen; 0.1 used throughout)
    ui::registerFrontEndScreens();
    return menu_->build(error);
}

void GameApp::applyAudio()
{
    const auto level = [&](int on, int lvl) { return options_.get(on) ? static_cast<float>(options_.get(lvl)) * 0.1f : 0.0f; };
    const float fx = level(ui::opt::SoundOn, ui::opt::SoundLevel), cd = level(ui::opt::CdOn, ui::opt::CdLevel);
    mixer_.setMasterVolume(settings_.audio.master);
    mixer_.setCategoryVolume(audio::Category::Sfx, settings_.audio.sfx * fx);
    mixer_.setCategoryVolume(audio::Category::Voice, settings_.audio.voice * fx);
    mixer_.setCategoryVolume(audio::Category::Music, settings_.audio.music * cd);
    if (sounds_) sounds_->setMenuAmbienceReduced(options_.get(ui::opt::MenuAmbienceOff) != 0);
}

// Default joystick bindings match "any device"; SDL also exposes e.g. keyboard media-key interfaces as joysticks,
// which must not drive Accelerate. Pin such bindings to the first real stick/wheel (>= 2 axes, not a gamepad).
void GameApp::pinAnyDeviceJoystickBindings()
{
    std::string guid;
    bool anyJoystick = false;
    for (const auto& d : input_.devices()) {
        if (d.gamepad) continue;
        anyJoystick = true;
        if (input::isDrivingController(d)) {
            guid = d.guid;
            break;
        }
    }
    if (!anyJoystick) return; // nothing attached: keep "any" so a stick plugged in later works
    for (auto& list : input_.config().bindings)
        for (auto& b : list)
            if (b.device.empty() &&
                (b.source == input::Source::JoyButton || b.source == input::Source::JoyAxis || b.source == input::Source::JoyHat))
                b.device = guid.empty() ? "none" : guid;
}

void GameApp::handleEvent(const SDL_Event& e)
{
    input_.handleEvent(e);
    if (e.type == SDL_EVENT_JOYSTICK_ADDED) pinAnyDeviceJoystickBindings();
    if (race_) race_->handleEvent(e);
    else menu_->handleEvent(e);
}

void GameApp::frame(double dt, int winW, int winH)
{
    soundSys_->update(); // update_sound_system
    winW_ = winW;
    winH_ = winH;
    if (race_) {
        if (!race_->frame(dt, winW, winH)) endRace();
        return;
    }
    menu_->frame(dt, winW, winH);
}

void GameApp::endRace()
{
    if (!race_) return;
    const int next = race_->nextScreen();
    race_.reset();
    menu_->switchTo(next);
}

void GameApp::shutdown()
{
    if (!menu_) return;
    profiles_->saveMaster();
    menu_->saveOptions();
    if (!hiscores_.save(cfg_.saveDir / "HiScores.cfg")) hlog::error("cannot write HiScores.cfg");
    menu_->saveSettings();
}

} // namespace hr::app
