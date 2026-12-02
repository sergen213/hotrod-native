// ZIP/ROD archive: EOCD, central directory, local headers, stored/deflate entries, CRC (core/vfs.cpp).
#include <sys/mman.h>
#include <unistd.h>

#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    static const bool quiet = (hr::core::log::setLevel(hr::core::log::Level::Off), true);
    (void)quiet;
    const int fd = ::memfd_create("fuzz_rod", MFD_CLOEXEC);
    if (fd < 0) return 0;
    std::size_t off = 0;
    while (off < size) {
        const ssize_t w = ::write(fd, data + off, size - off);
        if (w <= 0) break;
        off += static_cast<std::size_t>(w);
    }
    std::string err;
    auto rod = hr::core::openRodArchive("/proc/self/fd/" + std::to_string(fd), err);
    if (rod) {
        (void)hr::core::describeRodArchive(*rod);
        (void)hr::core::verifyRodArchive(*rod);
        for (const auto& f : rod->list()) (void)rod->read(f.originalPath);
        hr::core::Vfs vfs;
        vfs.mount(std::move(rod));
        vfs.setSearchPaths(hr::core::originalSearchPaths());
        (void)vfs.list("", true);
        (void)vfs.readText("cfg/general.ini");
    }
    ::close(fd);
    return 0;
}
