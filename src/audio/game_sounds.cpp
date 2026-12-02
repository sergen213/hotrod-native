#include "audio/game_sounds.h"

namespace hr::audio {

const std::array<GameSoundEntry, 31>& gameSoundTable()
{
    using enum SoundType;
    static const std::array<GameSoundEntry, 31> t{{
        {"LOADING.WAV", Loop}, // type 1 in the table, never played
        {"ButtonClick.WAV", Flat},
        {"KeyHit.WAV", Flat},
        {"MouseOver.WAV", Flat},
        {nullptr, Flat},
        {"Revs.WAV", Flat},
        {"Lose_Race.WAV", Flat},
        {"Win_Race.WAV", Flat},
        {"Start_1.WAV", Flat},
        {"Start_2.WAV", Flat},
        {"Start_3.WAV", Flat},
        {"Start_GO.WAV", Flat},
        {"RubberStamp.WAV", Flat},
        {"Work_On_It.WAV", Flat},
        {"Engine_Damage.wav", Flat},
        {"Title.ogg", Flat},
        {"bullet_time_enter.wav", Flat},
        {"bullet_time_inside.wav", Loop},
        {"bullet_time_exit.wav", Flat},
        {"Welcome_Screen.ogg", Flat},
        {"Garage_Screen.ogg", Flat},
        {"Hot_Rod_Drag_Tour.ogg", Flat},
        {"Last_Minute_Tweaks.ogg", Flat},
        {"Opponent_Screen.ogg", Flat},
        {"Paint_Car_Screen.ogg", Flat},
        {"Parts_Store.ogg", Flat},
        {"Profile_Screen.ogg", Flat},
        {"Racing_Events.ogg", Flat},
        {"Shopper.ogg", Flat},
        {"Skip_to_Race_Day.ogg", Flat},
        {"Starting_a_Race.ogg", Flat},
    }};
    return t;
}

static bool isVoiceTip(GameSound id)
{
    return id >= GameSound::TipWelcome && id <= GameSound::TipStartingRace;
}

GameSounds::GameSounds(SoundSystem& sys, std::string* errors) : sys_(sys)
{
    const auto& t = gameSoundTable();
    for (int i = 0; i < static_cast<int>(t.size()); ++i) {
        if (!t[i].file) continue;
        const auto id = static_cast<GameSound>(i);
        const Category cat = isVoiceTip(id) ? Category::Voice
                             : id == GameSound::TitleMusic ? Category::Music
                                                            : Category::Sfx;
        std::string err;
        handles_[i] = sys_.create({t[i].file, t[i].type, 75.0, 1.0f, cat}, &err);
        if (!handles_[i] && errors) *errors += err + "\n";
    }
    std::string err;
    ambience_ = sys_.create({"LONG_MENU_AMBIENT.OGG", SoundType::Loop, 75.0, 1.0f, Category::Music}, &err);
    if (!ambience_ && errors) *errors += err + "\n";
}

void GameSounds::play(GameSound id)
{
    if (!voiceTips_ && isVoiceTip(id)) return;
    sys_.play(handle(id)); // stop + start == restart
    log('P', static_cast<int>(id));
}

void GameSounds::playIfIdle(GameSound id)
{
    log('I', static_cast<int>(id)); // the request: whether it starts depends on real audio time
    if (isPlaying(id)) return;
    sys_.play(handle(id));
}

void GameSounds::stop(GameSound id)
{
    if (isPlaying(id)) log('S', static_cast<int>(id));
    sys_.stop(handle(id));
}

bool GameSounds::isPlaying(GameSound id) const
{
    return sys_.isPlaying(handle(id));
}

void GameSounds::startMenuAmbience()
{
    if (sys_.isPlaying(ambience_)) return;
    sys_.play(ambience_);
    log('P', kAmbienceEvent);
}

void GameSounds::stopMenuAmbience()
{
    if (sys_.isPlaying(ambience_)) log('S', kAmbienceEvent);
    sys_.stop(ambience_);
}

void GameSounds::log(char op, int id)
{
    if (events_.size() >= 4096) events_.erase(events_.begin(), events_.begin() + 2048);
    events_.push_back({op, id});
}

void GameSounds::setMenuAmbienceReduced(bool reduced)
{
    sys_.setMaxVolume(ambience_, reduced ? 0.1f : 1.0f);
}

} // namespace hr::audio
