#include "save/settings_cfg.h"

#include <cstring>

#include "save/profile_io.h"

namespace hr::save {

GameOptions GameOptions::defaults()
{
    GameOptions g;
    // index: value/numChoices (save.md "Defaults"); unlisted = 0/0.
    const std::uint32_t t[][3] = {{1, 1, 3},  {2, 0, 4},   {3, 5, 10}, {4, 0, 3},  {5, 255, 6}, {6, 0, 1},  {7, 1, 2},
                                  {8, 0, 2},  {9, 0, 2},   {10, 1, 2}, {11, 0, 2}, {12, 0, 2},  {13, 1, 2}, {14, 6, 12},
                                  {15, 1, 2}, {16, 6, 12}, {17, 0, 2}, {46, 0, 2}, {47, 0, 2}};
    for (const auto& e : t) g.define(static_cast<int>(e[0]), e[1], e[2]);
    // Key bindings 18..45: DirectInput scan codes, numChoices 1 (cpGameOptions::resetKeyBindings (0x4163b0)).
    const std::uint32_t keys[28] = {0x11, 0x1e, 0x20, 0x1f, 0x39, 0x3c, 0x19, 0x32, 0x3b, 0x12, 0x10, 0x2e, 0x22, 0x30,
                                    0x0f, 0x01, 0x58, 0x3d, 0x12, 0x1b, 0x1f, 0x16, 0, 0, 0, 0, 0x12, 0x16};
    for (int i = 0; i < 28; ++i) g.define(18 + i, keys[i], 1);
    return g;
}

void GameOptions::cycle(int i, bool backwards)
{
    auto& o = opt.at(static_cast<std::size_t>(i));
    if (o.numChoices == 0) return; // the original asserts
    if (!backwards) {
        o.value = (o.value + 1) % o.numChoices;
    } else {
        o.value = (o.value == 0 ? o.numChoices : o.value) - 1;
    }
}

void GameOptions::applyDetailPreset()
{
    switch (get(4)) {
    case 0:
    case 1: set(7, 1), set(10, 1), set(9, 0); break;
    case 2: set(7, 1), set(9, 1), set(10, 1); break;
    default: break;
    }
}

std::array<std::uint8_t, 0x180> GameOptions::bytes() const
{
    std::array<std::uint8_t, 0x180> b{};
    std::memcpy(b.data(), opt.data(), b.size());
    return b;
}

void GameOptions::fromBytes(const std::uint8_t* data, std::size_t size)
{
    if (size) std::memcpy(opt.data(), data, std::min<std::size_t>(size, sizeof(opt))); // data may be null when empty
}

bool GameOptions::load(const std::filesystem::path& file)
{
    auto data = readFile(file);
    if (!data) {
        if (!save(file)) return false;
        data = readFile(file);
        if (!data) return false;
    }
    fromBytes(data->data(), data->size());
    if (get(5) == 0xff) {
        set(6, 0);
        set(5, 0);
        set(4, 0);
        applyDetailPreset();
    }
    return true;
}

bool GameOptions::save(const std::filesystem::path& file) const
{
    auto b = bytes();
    return writeFile(file, std::vector<std::uint8_t>(b.begin(), b.end()));
}

static_assert(sizeof(GameOptions::opt) == 0x180);

} // namespace hr::save
