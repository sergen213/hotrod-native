// Shared helpers for the libFuzzer harnesses (tools/fuzz). Game data is optional: harnesses that need the
// catalogue or the menu font load it once from $HR_GAME_DIR (default _orig/game) and degrade without it.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <span>
#include <string>

#include "core/log.h"
#include "core/paths.h"
#include "core/vfs.h"

namespace hr::fuzz {

inline const core::Vfs* gameVfs()
{
    static core::Vfs vfs;
    static const bool ok = [] {
        const char* env = std::getenv("HR_GAME_DIR");
        const std::filesystem::path dir = env && *env ? env : HR_DEFAULT_GAME_DIR;
        std::string err;
        return std::filesystem::exists(dir / "resource.rod") && core::mountGameVfs(vfs, dir, {}, err);
    }();
    return ok ? &vfs : nullptr;
}

inline std::span<const std::uint8_t> bytes(const std::uint8_t* d, std::size_t n) { return {d, n}; }

} // namespace hr::fuzz
