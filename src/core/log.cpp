#include "core/log.h"

#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>

namespace hr::core::log {

namespace fs = std::filesystem;

namespace {

std::atomic<int> g_level{static_cast<int>(Level::Info)};
std::mutex g_mutex;
std::FILE* g_file = nullptr;
fs::path g_path;
bool g_stderr = true;
// Crash handler state (pre-computed: only async-signal-safe calls inside the handler).
std::atomic<int> g_fileFd{-1};
std::array<char, 4096> g_crashDir{};
std::array<std::atomic<std::uint64_t>, 5> g_counts{};

constexpr std::array<std::string_view, 6> kNames{"trace", "debug", "info", "warn", "error", "off"};

void rotate(const fs::path& dir, int keep)
{
    std::error_code ec;
    for (int i = keep - 1; i >= 1; --i) {
        const fs::path from = i == 1 ? dir / "hotrod.log" : dir / std::format("hotrod.{}.log", i - 1);
        const fs::path to = dir / std::format("hotrod.{}.log", i);
        if (fs::exists(from, ec)) fs::rename(from, to, ec);
    }
}

void writeRaw(int fd, const char* s)
{
    if (fd >= 0) [[maybe_unused]] auto r = ::write(fd, s, std::strlen(s));
}

void crashHandler(int sig)
{
    void* frames[64];
    const int n = ::backtrace(frames, 64);
    char header[128];
    // snprintf is not formally async-signal-safe but glibc's integer path does not allocate.
    std::snprintf(header, sizeof header, "\n*** FATAL signal %d (%s) — backtrace:\n", sig, strsignal(sig));
    const int fds[2] = {2, g_fileFd.load()};
    int crashFd = -1;
    if (g_crashDir[0]) {
        char path[4200];
        std::snprintf(path, sizeof path, "%s/crash-%ld.log", g_crashDir.data(), static_cast<long>(::time(nullptr)));
        crashFd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    }
    for (int fd : {fds[0], fds[1], crashFd}) {
        if (fd < 0) continue;
        writeRaw(fd, header);
        ::backtrace_symbols_fd(frames, n, fd);
        ::fsync(fd);
    }
    if (crashFd >= 0) ::close(crashFd);
    std::signal(sig, SIG_DFL);
    ::raise(sig);
}

} // namespace

void init(const Options& opts)
{
    std::lock_guard lock(g_mutex);
    g_level = static_cast<int>(opts.level);
    g_stderr = opts.toStderr;
    if (g_file) {
        std::fclose(g_file);
        g_file = nullptr;
        g_fileFd = -1;
    }
    g_path.clear();
    if (opts.directory.empty()) return;
    std::error_code ec;
    fs::create_directories(opts.directory, ec);
    rotate(opts.directory, std::max(1, opts.keepFiles));
    g_path = opts.directory / "hotrod.log";
    g_file = std::fopen(g_path.c_str(), "w");
    if (!g_file) {
        std::fprintf(stderr, "[warn] cannot open log file %s\n", g_path.c_str());
        g_path.clear();
        return;
    }
    g_fileFd = ::fileno(g_file);
    const std::string dir = opts.directory.string();
    std::strncpy(g_crashDir.data(), dir.c_str(), g_crashDir.size() - 1);
}

void shutdown()
{
    std::lock_guard lock(g_mutex);
    if (g_file) std::fclose(g_file);
    g_file = nullptr;
    g_fileFd = -1;
}

void setLevel(Level l) { g_level = static_cast<int>(l); }
Level level() { return static_cast<Level>(g_level.load(std::memory_order_relaxed)); }

bool parseLevel(std::string_view s, Level& out)
{
    for (std::size_t i = 0; i < kNames.size(); ++i) {
        if (kNames[i] == s) {
            out = static_cast<Level>(i);
            return true;
        }
    }
    if (s == "warning") {
        out = Level::Warn;
        return true;
    }
    return false;
}

std::string_view levelName(Level l) { return kNames[static_cast<std::size_t>(l)]; }

const fs::path& currentFile() { return g_path; }

void write(Level l, std::string_view msg)
{
    if (l < level() || l == Level::Off) return;
    ++g_counts[static_cast<std::size_t>(l)];
    using namespace std::chrono;
    const auto now = system_clock::now();
    const std::string line = std::format("{:%H:%M:%S} [{}] {}\n", floor<milliseconds>(now), levelName(l), msg);
    std::lock_guard lock(g_mutex);
    if (g_stderr) std::fwrite(line.data(), 1, line.size(), stderr);
    if (g_file) {
        std::fwrite(line.data(), 1, line.size(), g_file);
        if (l >= Level::Warn) std::fflush(g_file);
    }
}

std::uint64_t count(Level l) { return l == Level::Off ? 0 : g_counts[static_cast<std::size_t>(l)].load(); }

void installCrashHandler()
{
    void* warm[1];
    ::backtrace(warm, 1); // loads libgcc_s now, not inside the handler
    for (int sig : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) std::signal(sig, crashHandler);
}

} // namespace hr::core::log
