#include "save/hiscores.h"

#include <cstring>

#include "game/profile.h"
#include "save/profile_io.h"

namespace hr::save {

std::string HiScores::Entry::name() const { return game::getStr(rawName); }

std::vector<std::uint8_t> HiScores::bytes() const
{
    std::vector<std::uint8_t> b(4 + entries.size() * 0x60);
    const auto n = static_cast<std::int32_t>(entries.size());
    std::memcpy(b.data(), &n, 4);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        auto* p = b.data() + 4 + i * 0x60;
        std::memcpy(p, entries[i].rawName.data(), 80);
        std::memcpy(p + 80, &entries[i].time, 8);
        std::memcpy(p + 88, entries[i].tail.data(), 8);
    }
    return b;
}

bool HiScores::fromBytes(const std::vector<std::uint8_t>& b)
{
    entries.clear();
    if (b.size() < 4) return false;
    std::int32_t n = 0;
    std::memcpy(&n, b.data(), 4);
    if (n < 0 || b.size() < 4 + static_cast<std::size_t>(n) * 0x60) return false;
    for (std::int32_t i = 0; i < n; ++i) {
        const auto* p = b.data() + 4 + static_cast<std::size_t>(i) * 0x60;
        Entry e;
        std::memcpy(e.rawName.data(), p, 80);
        std::memcpy(&e.time, p + 80, 8);
        std::memcpy(e.tail.data(), p + 88, 8);
        entries.push_back(e);
    }
    return true;
}

bool HiScores::load(const std::filesystem::path& file)
{
    auto data = readFile(file);
    if (!data) {
        if (!save(file)) return false;
        data = readFile(file);
        if (!data) return false;
    }
    return fromBytes(*data);
}

bool HiScores::save(const std::filesystem::path& file) const { return writeFile(file, bytes()); }

void HiScores::insert(std::string_view name, double time)
{
    auto it = entries.begin();
    while (it != entries.end() && it->time <= time) ++it;
    Entry e;
    game::setStr(e.rawName, name);
    e.time = time;
    entries.insert(it, e);
    if (entries.size() > 10) entries.resize(10);
}

} // namespace hr::save
