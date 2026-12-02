// cpGameSounds (HotRod.exe g_GameSounds (0x4a0358), table cpGameSounds::loadTable (0x416950), docs/re/audio.md §4): the 31 menu/race sounds and
// voice tips, plus the menu ambience loop (cpMenuSystem::create (0x457da0)).
#pragma once

#include <array>
#include <string>
#include <vector>

#include "audio/sound_system.h"

namespace hr::audio {

enum class GameSound : int {
    Loading = 0, ButtonClick = 1, KeyHit = 2, MouseOver = 3, /* 4 unused */ Revs = 5, LoseRace = 6, WinRace = 7,
    Start1 = 8, Start2 = 9, Start3 = 10, StartGo = 11, RubberStamp = 12, WorkOnIt = 13, EngineDamage = 14,
    TitleMusic = 15, BulletTimeEnter = 16, BulletTimeInside = 17, BulletTimeExit = 18,
    // Dave McClelland voice tips (suppressed by game option 0x2f).
    TipWelcome = 19, TipGarage = 20, TipDragTour = 21, TipLastMinute = 22, TipOpponent = 23, TipPaintCar = 24,
    TipPartsStore = 25, TipProfile = 26, TipRacingEvents = 27, TipShopper = 28, TipSkipToRaceDay = 29,
    TipStartingRace = 30,
    Count = 31
};

struct GameSoundEntry {
    const char* file;
    SoundType type;
};
// Index = GameSound; file == nullptr for the unused slot 4. Range 75, max volume 1.0 for all.
const std::array<GameSoundEntry, 31>& gameSoundTable();

class GameSounds {
public:
    // Loads every entry (cpGameSounds::loadTable (0x416950)) and the menu ambience. Missing files are reported in `errors`.
    GameSounds(SoundSystem& sys, std::string* errors = nullptr);

    void play(GameSound id);       // cpGameSounds::play (0x416820): restart; voice tips suppressed when voice tips are off
    void playIfIdle(GameSound id); // cpGameSounds::playIfIdle (0x4167b0)
    void stop(GameSound id);       // cpGameSounds::stop (0x416900)
    bool isPlaying(GameSound id) const;
    void setVoiceTipsEnabled(bool on) { voiceTips_ = on; } // !option 0x2f

    // LONG_MENU_AMBIENT loop (type 1, max volume 1.0, or 0.1 when option 0x2e "disable menu background sounds").
    void startMenuAmbience();
    void stopMenuAmbience();
    void setMenuAmbienceReduced(bool reduced);

    SoundSystem::Handle handle(GameSound id) const { return handles_[static_cast<int>(id)]; }

    // Audible-event log for self-tests: 'P' play/restart, 'I' play-if-idle request, 'S' stop of a playing
    // sound. id = GameSound value, or kAmbienceEvent for the menu ambience loop. Bounded (oldest dropped).
    static constexpr int kAmbienceEvent = -1;
    struct Event {
        char op;
        int id;
    };
    const std::vector<Event>& events() const { return events_; }
    void clearEvents() { events_.clear(); }

private:
    void log(char op, int id);

    SoundSystem& sys_;
    std::array<SoundSystem::Handle, 31> handles_{};
    SoundSystem::Handle ambience_ = 0;
    bool voiceTips_ = true;
    std::vector<Event> events_;
};

} // namespace hr::audio
