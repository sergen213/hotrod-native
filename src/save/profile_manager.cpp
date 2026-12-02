#include "save/profile_manager.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <system_error>

#include "core/log.h"
#include "save/profile_io.h"

namespace hr::save {

ProfileManager::ProfileManager(std::filesystem::path dir) : dir_(std::move(dir)) {}

std::filesystem::path ProfileManager::profilePath(int index) const { return dir_ / profileFileName(index); }

bool ProfileManager::loadMaster(const game::Career* career)
{
    auto data = readFile(dir_ / kMasterFile);
    if (!data) {
        if (career) saveCurrent(*career);
        return false; // zero-initialised count/current are kept
    }
    if (data->size() >= 8) {
        std::memcpy(&count_, data->data(), 4);
        std::memcpy(&current_, data->data() + 4, 4);
    }
    if (current_ > count_ - 1) current_ = count_ - 1;
    if (current_ < 0) current_ = 0;
    return true;
}

bool ProfileManager::saveMaster() const
{
    std::vector<std::uint8_t> b(8);
    std::memcpy(b.data(), &count_, 4);
    std::memcpy(b.data() + 4, &current_, 4);
    return writeFile(dir_ / kMasterFile, b);
}

std::vector<ProfileManager::Summary> ProfileManager::list(const game::Profile& cur) const
{
    std::vector<Summary> out;
    const int n = std::min(count_, 8);
    for (int i = 0; i < n; ++i) {
        Summary s;
        s.index = i;
        if (i == current_) {
            s.name = cur.name();
            s.respect = cur.earnedRespect;
            s.money = cur.money;
            s.hours = cur.hours;
        } else if (auto data = readFile(profilePath(i)); data && data->size() >= kHeaderSize) {
            game::CharBuf<40> nm{};
            std::memcpy(nm.data(), data->data(), 40);
            s.name = game::getStr(nm);
            std::memcpy(&s.money, data->data() + 0x2c, 4);
            std::memcpy(&s.respect, data->data() + 0x30, 4);
            std::memcpy(&s.hours, data->data() + 0x110, 4);
        }
        out.push_back(std::move(s));
    }
    return out;
}

bool ProfileManager::load(int index, game::Career& career)
{
    if (index > 99) {
        core::log::warn("Too many profiles!");
        return false;
    }
    if (count_ <= 0) return false;
    auto data = readFile(profilePath(index));
    if (!data) {
        saveCurrent(career); // the original writes the current slot, then retries
        data = readFile(profilePath(index));
        if (!data) return false;
    }
    std::string err;
    if (!parseProfile(*data, career.data(), career.profile(), err)) {
        core::log::error("{}: {}", profilePath(index).string(), err);
        return false;
    }
    career.afterLoad();
    current_ = index;
    return true;
}

bool ProfileManager::saveCurrent(const game::Career& career) const
{
    if (current_ > 99) {
        core::log::warn("Too many profiles!");
        return false;
    }
    return writeFile(profilePath(current_), serializeProfile(career.profile()));
}

bool ProfileManager::create(std::string_view name, game::Career& career)
{
    if (count_ >= 8) return false;
    career.newProfile(name);
    current_ = count_;
    ++count_;
    auto& p = career.profile();
    const std::string base = game::getStr(p.coversDir);
    auto onDisk = [&](std::string s) {
        std::ranges::replace(s, '\\', '/');
        return dir_ / s;
    };
    std::string dirName = base;
    for (int i = 0; std::filesystem::exists(onDisk(dirName)); ++i) dirName = std::format("{}_{}", base, i);
    game::setStr(p.coversDir, dirName);
    std::error_code ec;
    std::filesystem::create_directories(onDisk(dirName), ec);
    return true;
}

bool ProfileManager::remove(int index, game::Career& career)
{
    if (index < 0 || index >= count_) return false;
    for (int k = index + 1; k < count_; ++k) {
        if (!load(k, career)) break;
        current_ = k - 1;
        saveCurrent(career);
    }
    --count_;
    current_ = count_;
    return saveMaster(); // no file is deleted (the old last file is orphaned)
}

bool ProfileManager::differsFromFile(int index, const game::Profile& p) const
{
    auto data = readFile(profilePath(index));
    if (!data || data->size() < kHeaderSize) return true;
    std::int32_t money = 0, respect = 0, wins = 0, losses = 0;
    float best = 0;
    std::memcpy(&money, data->data() + 0x2c, 4);
    std::memcpy(&respect, data->data() + 0x30, 4);
    std::memcpy(&best, data->data() + 0x34, 4);
    std::memcpy(&wins, data->data() + 0x100, 4);
    std::memcpy(&losses, data->data() + 0x104, 4);
    return !(money == p.money && respect == p.earnedRespect && best == p.bestET && wins == p.raceWins && losses == p.raceLosses);
}

} // namespace hr::save
