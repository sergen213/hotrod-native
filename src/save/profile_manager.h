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

    // FUN_0045fd80: missing file => the original writes the current *profile* (quirk) and keeps zeros.
    bool loadMaster(const game::Career* career = nullptr);
    bool saveMaster() const; // FUN_0045fe20
    std::vector<Summary> list(const game::Profile& current) const; // FUN_0045fe80 (at most 8)
    bool load(int index, game::Career& career);                    // FUN_0045e970
    bool saveCurrent(const game::Career& career) const;            // FUN_0045f630
    bool create(std::string_view name, game::Career& career);      // FUN_0045e530 + FUN_0044c400; false when count >= 8
    bool remove(int index, game::Career& career);                  // FUN_0044cf30
    bool differsFromFile(int index, const game::Profile& p) const; // FUN_0045fc70

    std::filesystem::path profilePath(int index) const;

private:
    std::filesystem::path dir_;
    std::int32_t count_ = 0, current_ = 0;
};

} // namespace hr::save
