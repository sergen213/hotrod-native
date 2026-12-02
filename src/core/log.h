// Levelled logging to stderr + a rotating file ($XDG_STATE_HOME/hotrod/logs), and a crash handler that
// writes a backtrace on SIGSEGV/SIGABRT/SIGBUS/SIGFPE/SIGILL. Thread-safe.
#pragma once

#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>

namespace hr::core::log {

enum class Level : int { Trace, Debug, Info, Warn, Error, Off };

struct Options {
    Level level = Level::Info;
    std::filesystem::path directory; // empty => no file logging
    int keepFiles = 5;               // hotrod.log, hotrod.1.log .. hotrod.<keep-1>.log
    bool toStderr = true;
};

void init(const Options& opts);
void shutdown();
void setLevel(Level l);
Level level();
bool parseLevel(std::string_view s, Level& out); // trace|debug|info|warn|error|off
std::string_view levelName(Level l);
const std::filesystem::path& currentFile(); // empty when file logging is off

void write(Level l, std::string_view msg);
inline bool enabled(Level l) { return l >= level(); }
// Messages written at exactly `l` since start (filtered-out levels are not counted); self-tests diff it.
std::uint64_t count(Level l);

// Installs signal handlers that append a backtrace to the log file and to <dir>/crash-<time>.log.
void installCrashHandler();

template <class... A> void trace(std::format_string<A...> f, A&&... a) { if (enabled(Level::Trace)) write(Level::Trace, std::format(f, std::forward<A>(a)...)); }
template <class... A> void debug(std::format_string<A...> f, A&&... a) { if (enabled(Level::Debug)) write(Level::Debug, std::format(f, std::forward<A>(a)...)); }
template <class... A> void info(std::format_string<A...> f, A&&... a) { if (enabled(Level::Info)) write(Level::Info, std::format(f, std::forward<A>(a)...)); }
template <class... A> void warn(std::format_string<A...> f, A&&... a) { if (enabled(Level::Warn)) write(Level::Warn, std::format(f, std::forward<A>(a)...)); }
template <class... A> void error(std::format_string<A...> f, A&&... a) { if (enabled(Level::Error)) write(Level::Error, std::format(f, std::forward<A>(a)...)); }

} // namespace hr::core::log
