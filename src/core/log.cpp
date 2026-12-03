#include "core/log.h"

#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <mutex>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>
#endif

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
#ifdef _WIN32
    if (fd >= 0) ::_write(fd, s, static_cast<unsigned>(std::strlen(s)));
#else
    if (fd >= 0) [[maybe_unused]] auto r = ::write(fd, s, std::strlen(s));
#endif
}

#ifdef _WIN32
// Unwinds ctx with the x64 unwind tables (.pdata); frames print as module+offset (addr2line -e hotrod.exe).
void writeCrash(const char* header, CONTEXT ctx)
{
    int crashFd = -1;
    if (g_crashDir[0]) {
        char path[4200];
        std::snprintf(path, sizeof path, "%s/crash-%lld.log", g_crashDir.data(), static_cast<long long>(::time(nullptr)));
        crashFd = ::_open(path, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY | _O_NOINHERIT, _S_IREAD | _S_IWRITE);
    }
    const int fds[3] = {2, g_fileFd.load(), crashFd};
    for (int fd : fds) writeRaw(fd, header);
    for (int i = 0; i < 64 && ctx.Rip; ++i) {
        HMODULE mod = nullptr;
        char name[MAX_PATH] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCSTR>(ctx.Rip), &mod))
            GetModuleFileNameA(mod, name, sizeof name);
        const char* base = std::strrchr(name, '\\');
        char line[MAX_PATH + 64];
        std::snprintf(line, sizeof line, "  #%02d %s+0x%llx\n", i, base ? base + 1 : name,
                      static_cast<unsigned long long>(ctx.Rip - reinterpret_cast<DWORD64>(mod)));
        for (int fd : fds) writeRaw(fd, line);
        DWORD64 imageBase = 0;
        if (auto* fn = RtlLookupFunctionEntry(ctx.Rip, &imageBase, nullptr)) {
            void* handlerData = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, ctx.Rip, fn, &ctx, &handlerData, &frame, nullptr);
        } else if (ctx.Rsp) { // leaf function: return address on top of the stack
            ctx.Rip = *reinterpret_cast<DWORD64*>(ctx.Rsp);
            ctx.Rsp += 8;
        } else {
            break;
        }
    }
    for (int fd : fds)
        if (fd >= 0) ::_commit(fd);
    if (crashFd >= 0) ::_close(crashFd);
}

LONG WINAPI crashFilter(EXCEPTION_POINTERS* ep)
{
    char header[160];
    std::snprintf(header, sizeof header, "\n*** FATAL exception 0x%08lx at %p — backtrace:\n",
                  ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
    writeCrash(header, *ep->ContextRecord);
    return EXCEPTION_CONTINUE_SEARCH;
}

void abortHandler(int sig)
{
    CONTEXT ctx{};
    RtlCaptureContext(&ctx);
    writeCrash("\n*** FATAL signal SIGABRT — backtrace:\n", ctx);
    std::signal(sig, SIG_DFL);
    ::raise(sig);
}
#else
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
#endif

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
#ifdef _WIN32
    g_file = ::_wfopen(g_path.c_str(), L"w");
#else
    g_file = std::fopen(g_path.c_str(), "w");
#endif
    if (!g_file) {
        std::fprintf(stderr, "[warn] cannot open log file %s\n", g_path.string().c_str());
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
#ifdef _WIN32
    SetUnhandledExceptionFilter(crashFilter);
    std::signal(SIGABRT, abortHandler);
#else
    void* warm[1];
    ::backtrace(warm, 1); // loads libgcc_s now, not inside the handler
    for (int sig : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) std::signal(sig, crashHandler);
#endif
}

} // namespace hr::core::log
