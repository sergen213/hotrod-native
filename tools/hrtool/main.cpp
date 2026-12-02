// hrtool: inspect, extract and verify resource.rod / an original game directory.
#include <cstdio>
#include <format>
#include <fstream>
#include <string>

#include "core/ini.h"
#include "core/paths.h"
#include "core/vfs.h"

namespace fs = std::filesystem;
using namespace hr::core;

namespace {

int usage()
{
    std::fputs("usage: hrtool list    <resource.rod|game dir> [prefix]\n"
               "       hrtool extract <resource.rod|game dir> <out dir> [prefix]\n"
               "       hrtool verify  <resource.rod|game dir>\n"
               "       hrtool cat     <resource.rod|game dir> <entry>         (raw bytes to stdout)\n"
               "       hrtool info    <resource.rod|game dir> [entry.ini|cfg] [--space-tab] [--lowercase]\n",
               stderr);
    return 2;
}

struct Source {
    Vfs vfs;
    const IArchive* rod = nullptr; // the resource.rod archive when present
    fs::path gameDir;              // empty when a bare archive was given
};

bool openSource(const fs::path& p, Source& s, std::string& err)
{
    std::error_code ec;
    if (fs::is_directory(p, ec)) {
        if (!mountGameVfs(s.vfs, p, {}, err)) return false;
        s.gameDir = p;
        for (const auto& src : s.vfs.sources())
            if (isRodArchive(*src)) s.rod = src.get();
        return true;
    }
    auto a = openRodArchive(p, err);
    if (!a) return false;
    s.rod = a.get();
    s.vfs.mount(std::move(a));
    return true;
}

bool isInside(const fs::path& child, const fs::path& parent)
{
    std::error_code ec;
    const auto c = fs::weakly_canonical(child, ec).lexically_normal();
    const auto p = fs::weakly_canonical(parent, ec).lexically_normal();
    auto [pe, ce] = std::mismatch(p.begin(), p.end(), c.begin(), c.end());
    return pe == p.end();
}

std::string methodName(std::uint16_t m) { return m == 0 ? "stored" : m == 8 ? "deflate" : std::format("m{}", m); }

} // namespace

int main(int argc, char** argv)
{
    if (argc < 3) return usage();
    const std::string cmd = argv[1];
    Source src;
    std::string err;
    if (!openSource(argv[2], src, err)) {
        std::fprintf(stderr, "hrtool: %s\n", err.c_str());
        return 1;
    }

    if (cmd == "list") {
        const std::string prefix = argc > 3 ? argv[3] : "";
        if (src.gameDir.empty()) {
            std::uint64_t total = 0, comp = 0;
            std::size_t n = 0;
            const std::string np = normalisePath(prefix);
            for (const auto& e : describeRodArchive(*src.rod)) {
                if (e.directory || !e.info.path.starts_with(np)) continue;
                std::printf("%10llu %10llu %-7s %08x  %s\n", static_cast<unsigned long long>(e.info.size),
                            static_cast<unsigned long long>(e.compressedSize), methodName(e.method).c_str(), e.crc,
                            e.info.originalPath.c_str());
                total += e.info.size;
                comp += e.compressedSize;
                ++n;
            }
            std::printf("%zu entries, %llu bytes (%llu compressed)\n", n, static_cast<unsigned long long>(total),
                        static_cast<unsigned long long>(comp));
        } else {
            const auto files = src.vfs.list(prefix);
            for (const auto& f : files)
                std::printf("%10llu  %-40s %s\n", static_cast<unsigned long long>(f.size), f.source.c_str(),
                            f.originalPath.c_str());
            std::printf("%zu files\n", files.size());
        }
        return 0;
    }
    if (cmd == "verify") {
        const auto checks = verifyRodArchive(*src.rod);
        std::size_t bad = 0, dirs = 0;
        for (const auto& c : checks) {
            dirs += c.directory;
            if (!c.ok) {
                ++bad;
                std::printf("FAIL %s: %s\n", c.info.originalPath.c_str(), c.error.c_str());
            }
        }
        std::printf("%zu entries (%zu files, %zu directories), %zu CRC/decompression failures%s\n", checks.size(),
                    checks.size() - dirs, dirs, bad, bad ? "" : ", all CRCs OK");
        if (!src.gameDir.empty()) {
            const auto r = validateGameDir(src.gameDir, true);
            std::fputs(r.text().c_str(), stdout);
            return bad || !r.ok ? 1 : 0;
        }
        return bad ? 1 : 0;
    }
    if (cmd == "extract") {
        if (argc < 4) return usage();
        const fs::path out = argv[3];
        fs::path guard = src.gameDir;
        if (guard.empty()) {
            guard = fs::absolute(argv[2]).parent_path();
            if (!looksLikeGameDir(guard)) guard.clear();
        }
        if (!guard.empty() && isInside(out, guard)) {
            std::fprintf(stderr, "hrtool: refusing to extract into the game directory (%s)\n", guard.string().c_str());
            return 1;
        }
        const std::string prefix = argc > 4 ? argv[4] : "";
        std::size_t n = 0, bad = 0;
        for (const auto& f : src.rod->list()) {
            if (!f.path.starts_with(normalisePath(prefix))) continue;
            const fs::path dst = out / fs::path(f.originalPath).lexically_normal();
            if (!isInside(dst, out)) {
                std::fprintf(stderr, "skip unsafe path %s\n", f.originalPath.c_str());
                continue;
            }
            auto data = src.rod->read(f.path);
            if (!data) {
                ++bad;
                continue;
            }
            std::error_code ec;
            fs::create_directories(dst.parent_path(), ec);
            std::ofstream o(dst, std::ios::binary);
            o.write(reinterpret_cast<const char*>(data->data()), static_cast<std::streamsize>(data->size()));
            if (!o) {
                std::fprintf(stderr, "write failed: %s\n", dst.string().c_str());
                ++bad;
                continue;
            }
            ++n;
        }
        std::printf("extracted %zu files to %s (%zu failed)\n", n, out.string().c_str(), bad);
        return bad ? 1 : 0;
    }
    if (cmd == "cat") {
        if (argc < 4) return usage();
        auto d = src.vfs.read(argv[3]);
        if (!d) {
            std::fprintf(stderr, "hrtool: %s not found\n", argv[3]);
            return 1;
        }
        std::fwrite(d->data(), 1, d->size(), stdout);
        return 0;
    }
    if (cmd == "info") {
        if (argc < 4) {
            const auto entries = describeRodArchive(*src.rod);
            std::printf("archive: %s, %zu entries\n", std::string(src.rod->name()).c_str(), entries.size());
            if (!src.gameDir.empty()) std::fputs(validateGameDir(src.gameDir).text().c_str(), stdout);
            return 0;
        }
        bool spaceTab = false, lower = false;
        for (int i = 4; i < argc; ++i) {
            spaceTab |= std::string(argv[i]) == "--space-tab";
            lower |= std::string(argv[i]) == "--lowercase";
        }
        auto text = src.vfs.readText(argv[3]);
        if (!text) {
            std::fprintf(stderr, "hrtool: %s not found\n", argv[3]);
            return 1;
        }
        Tokenizer t(*text, spaceTab ? Tokenizer::kSpaceTab : Tokenizer::kTab, lower);
        for (std::size_t l = 0; l < t.lineCount(); ++l) {
            std::printf("%4zu:", l);
            for (const auto& tok : t.lines()[l]) std::printf(" [%s]", tok.c_str());
            std::printf("\n");
        }
        std::printf("%zu lines\n", t.lineCount());
        return 0;
    }
    return usage();
}
