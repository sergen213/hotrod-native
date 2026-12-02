// Profile slots, ProfileMaster.cfg and the profile menu operations (docs/re/save.md "Profile slots").
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "game/career.h"

namespace hr::save {

class ProfileManager {
public:
    explicit ProfileManager(std::filesystem::path dir);

    struct Summary {
        int index = 0;
        std::string name;
        std::int32_t respect = 0; // earnedRespect
        std::int32_t money = 0;
        std::uint32_t hours = 0;
    };

    const std::filesystem::path& dir() const { return dir_; }
    int count() const { return count_; }
    int currentIndex() const { return current_; }

    // Profile_LoadMaster (0x45fd80): missing file => the original writes the current *profile* (quirk) and keeps zeros.
    bool loadMaster(const game::Career* career = nullptr);
    bool saveMaster() const; // Profile_SaveMaster (0x45fe20)
    std::vector<Summary> list(const game::Profile& current) const; // Profile_BuildList (0x45fe80) (at most 8)
    bool load(int index, game::Career& career);                    // Profile_Load (0x45e970)
    bool saveCurrent(const game::Career& career) const;            // Profile_Save (0x45f630)
    bool create(std::string_view name, game::Career& career);      // Profile_Create (0x45e530) + ProfileMenu_CommitName (0x44c400); false when count >= 8
    bool remove(int index, game::Career& career);                  // ProfileMenu_RemoveProfile (0x44cf30)
    bool differsFromFile(int index, const game::Profile& p) const; // Profile_DiffersFromFile (0x45fc70)

    std::filesystem::path profilePath(int index) const;

private:
    std::filesystem::path dir_;
    std::int32_t count_ = 0, current_ = 0;
};

} // namespace hr::save
