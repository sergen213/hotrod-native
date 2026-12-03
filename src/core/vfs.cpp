#include "core/vfs.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <unordered_map>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
#include <zlib.h>

#include "core/log.h"

namespace hr::core {

namespace fs = std::filesystem;

std::string normalisePath(std::string_view p)
{
    std::string out;
    out.reserve(p.size());
    std::size_t segStart = 0;
    auto closeSegment = [&] {
        std::string_view seg(out.data() + segStart, out.size() - segStart);
        if (seg == ".") {
            out.resize(segStart);
        } else if (seg == "..") {
            out.resize(segStart);
            if (!out.empty()) out.pop_back(); // the '/' before ".."
            auto slash = out.rfind('/');
            out.resize(slash == std::string::npos ? 0 : slash + 1);
        } else if (!seg.empty()) {
            out.push_back('/');
        }
        segStart = out.size();
    };
    for (char c : p) {
        if (c == '\\' || c == '/') {
            closeSegment();
        } else {
            out.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
        }
    }
    closeSegment();
    if (!out.empty() && out.back() == '/') out.pop_back();
    return out;
}

namespace {

std::uint16_t rd16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
std::uint32_t rd32(const std::uint8_t* p)
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

#ifdef _WIN32
int openRead(const fs::path& p) { return ::_wopen(p.c_str(), _O_RDONLY | _O_BINARY | _O_NOINHERIT); }
void closeFile(int fd) { ::_close(fd); }
std::int64_t fileSize(int fd) { return ::_lseeki64(fd, 0, SEEK_END); }

bool preadAll(int fd, void* dst, std::size_t n, std::uint64_t off)
{
    const auto h = reinterpret_cast<HANDLE>(::_get_osfhandle(fd));
    auto* d = static_cast<std::uint8_t*>(dst);
    while (n > 0) {
        OVERLAPPED ov{}; // positional read, like pread
        ov.Offset = static_cast<DWORD>(off);
        ov.OffsetHigh = static_cast<DWORD>(off >> 32);
        DWORD r = 0;
        if (!::ReadFile(h, d, static_cast<DWORD>(std::min<std::size_t>(n, 1u << 30)), &r, &ov) || r == 0) return false;
        d += r;
        n -= r;
        off += r;
    }
    return true;
}
#else
int openRead(const fs::path& p) { return ::open(p.c_str(), O_RDONLY | O_CLOEXEC); }
void closeFile(int fd) { ::close(fd); }
std::int64_t fileSize(int fd) { return ::lseek(fd, 0, SEEK_END); }

bool preadAll(int fd, void* dst, std::size_t n, std::uint64_t off)
{
    auto* d = static_cast<std::uint8_t*>(dst);
    while (n > 0) {
        ssize_t r = ::pread(fd, d, n, static_cast<off_t>(off));
        if (r <= 0) return false;
        d += r;
        n -= static_cast<std::size_t>(r);
        off += static_cast<std::uint64_t>(r);
    }
    return true;
}
#endif

// PKZIP reader (APPNOTE 6.3): only what resource.rod uses (stored + deflate, no zip64/encryption).
class ZipArchive final : public IArchive {
public:
    struct Entry {
        FileInfo info;
        std::uint16_t method = 0;
        std::uint16_t flags = 0;
        std::uint32_t crc = 0;
        std::uint32_t csize = 0;
        std::uint64_t localOffset = 0;
        bool directory = false;
    };

    ~ZipArchive() override
    {
        if (fd_ >= 0) closeFile(fd_);
    }

    bool open(const fs::path& file, std::string& error)
    {
        name_ = file.filename().string();
        fd_ = openRead(file);
        if (fd_ < 0) {
            error = "cannot open " + file.string() + ": " + std::strerror(errno);
            return false;
        }
        const std::int64_t size = fileSize(fd_);
        fileSize_ = size > 0 ? static_cast<std::uint64_t>(size) : 0;
        if (size < 22) {
            error = file.string() + ": too small to be a ZIP archive";
            return false;
        }
        // End of central directory: last 22 bytes + up to 64 KiB comment.
        const std::uint64_t tail = std::min<std::uint64_t>(static_cast<std::uint64_t>(size), 22 + 65535);
        std::vector<std::uint8_t> buf(tail);
        if (!preadAll(fd_, buf.data(), tail, static_cast<std::uint64_t>(size) - tail)) {
            error = file.string() + ": read error";
            return false;
        }
        std::ptrdiff_t eocd = -1;
        for (std::ptrdiff_t i = static_cast<std::ptrdiff_t>(tail) - 22; i >= 0; --i) {
            if (rd32(&buf[static_cast<std::size_t>(i)]) == 0x06054b50u) {
                eocd = i;
                break;
            }
        }
        if (eocd < 0) {
            error = file.string() + ": end of central directory not found (not a ZIP/ROD archive)";
            return false;
        }
        const std::uint8_t* e = &buf[static_cast<std::size_t>(eocd)];
        const std::uint16_t count = rd16(e + 10);
        const std::uint32_t cdSize = rd32(e + 12);
        const std::uint32_t cdOff = rd32(e + 16);
        if (count == 0xFFFF || cdOff == 0xFFFFFFFFu) {
            error = file.string() + ": ZIP64 archives are not supported";
            return false;
        }
        if (static_cast<std::uint64_t>(cdOff) + cdSize > static_cast<std::uint64_t>(size)) {
            error = file.string() + ": central directory out of range (truncated file?)";
            return false;
        }
        std::vector<std::uint8_t> cd(cdSize);
        if (!preadAll(fd_, cd.data(), cdSize, cdOff)) {
            error = file.string() + ": cannot read central directory";
            return false;
        }
        std::size_t p = 0;
        entries_.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            if (p + 46 > cd.size() || rd32(&cd[p]) != 0x02014b50u) {
                error = file.string() + ": corrupt central directory entry " + std::to_string(i);
                return false;
            }
            const std::uint8_t* h = &cd[p];
            Entry en;
            en.flags = rd16(h + 8);
            en.method = rd16(h + 10);
            en.crc = rd32(h + 16);
            en.csize = rd32(h + 20);
            const std::uint32_t usize = rd32(h + 24);
            const std::uint16_t nlen = rd16(h + 28), xlen = rd16(h + 30), clen = rd16(h + 32);
            en.localOffset = rd32(h + 42);
            if (p + 46 + nlen > cd.size()) {
                error = file.string() + ": corrupt central directory name";
                return false;
            }
            en.info.originalPath.assign(reinterpret_cast<const char*>(h + 46), nlen);
            en.info.path = normalisePath(en.info.originalPath);
            en.info.size = usize;
            en.info.source = "rod:" + name_;
            p += 46u + nlen + xlen + clen;
            en.directory =
                en.info.path.empty() || en.info.originalPath.back() == '/' || en.info.originalPath.back() == '\\';
            if (!en.directory) index_.try_emplace(en.info.path, entries_.size());
            entries_.push_back(std::move(en));
        }
        return true;
    }

    std::string_view name() const override { return name_; }

    std::vector<FileInfo> list() const override
    {
        std::vector<FileInfo> out;
        out.reserve(entries_.size());
        for (const auto& e : entries_)
            if (!e.directory) out.push_back(e.info);
        return out;
    }

    bool contains(std::string_view p) const override { return index_.contains(normalisePath(p)); }

    std::optional<std::vector<std::uint8_t>> read(std::string_view p) const override
    {
        auto it = index_.find(normalisePath(p));
        if (it == index_.end()) return std::nullopt;
        std::string err;
        auto data = readEntry(entries_[it->second], err);
        if (!data) log::error("{}: {}", name_, err);
        return data;
    }

    const std::vector<Entry>& entries() const { return entries_; }

    std::optional<std::vector<std::uint8_t>> readEntry(const Entry& e, std::string& err) const
    {
        const std::string& n = e.info.originalPath;
        if (e.flags & 1u) {
            err = n + ": encrypted entries are not supported";
            return std::nullopt;
        }
        std::uint8_t lh[30];
        if (!preadAll(fd_, lh, sizeof lh, e.localOffset) || rd32(lh) != 0x04034b50u) {
            err = n + ": bad local header";
            return std::nullopt;
        }
        const std::uint64_t dataOff = e.localOffset + 30 + rd16(lh + 26) + rd16(lh + 28);
        // Sizes come from the (untrusted) directory: check them against the archive before allocating.
        // Deflate cannot expand beyond ~1032:1, so a larger declared size is corrupt.
        if (dataOff > fileSize_ || e.csize > fileSize_ - dataOff) {
            err = n + ": truncated data";
            return std::nullopt;
        }
        if (e.method == 8 && e.info.size > std::uint64_t(e.csize) * 1032 + 1024) {
            err = n + ": declared size exceeds deflate limit";
            return std::nullopt;
        }
        std::vector<std::uint8_t> comp(e.csize);
        if (!preadAll(fd_, comp.data(), comp.size(), dataOff)) {
            err = n + ": truncated data";
            return std::nullopt;
        }
        std::vector<std::uint8_t> out;
        if (e.method == 0) {
            if (e.csize != e.info.size) {
                err = n + ": stored entry size mismatch";
                return std::nullopt;
            }
            out = std::move(comp);
        } else if (e.method == 8) {
            out.resize(e.info.size);
            z_stream z{};
            if (inflateInit2(&z, -MAX_WBITS) != Z_OK) {
                err = n + ": inflateInit failed";
                return std::nullopt;
            }
            z.next_in = comp.data();
            z.avail_in = static_cast<uInt>(comp.size());
            std::uint8_t sink = 0; // zlib rejects a null output buffer even for empty entries
            z.next_out = out.empty() ? &sink : out.data();
            z.avail_out = static_cast<uInt>(out.size());
            const int rc = inflate(&z, Z_FINISH);
            const auto produced = z.total_out;
            inflateEnd(&z);
            if (rc != Z_STREAM_END || produced != out.size()) {
                err = n + ": inflate failed (zlib " + std::to_string(rc) + ", " + std::to_string(produced) +
                      "/" + std::to_string(out.size()) + " bytes)";
                return std::nullopt;
            }
        } else {
            err = n + ": unsupported compression method " + std::to_string(e.method);
            return std::nullopt;
        }
        const auto crc = static_cast<std::uint32_t>(crc32(0L, out.data(), static_cast<uInt>(out.size())));
        if (crc != e.crc) {
            err = std::format("{}: CRC mismatch (stored {:08x}, computed {:08x})", n, e.crc, crc);
            return std::nullopt;
        }
        return out;
    }

private:
    std::string name_;
    int fd_ = -1;
    std::uint64_t fileSize_ = 0;
    std::vector<Entry> entries_;
    std::unordered_map<std::string, std::size_t> index_;
};

class DirArchive final : public IArchive {
public:
    bool open(const fs::path& root, std::string& error)
    {
        root_ = root;
        name_ = root.string();
        std::error_code ec;
        if (!fs::is_directory(root, ec)) {
            error = root.string() + ": not a directory";
            return false;
        }
        fs::recursive_directory_iterator it(root, fs::directory_options::follow_directory_symlink |
                                                      fs::directory_options::skip_permission_denied, ec);
        if (ec) {
            error = root.string() + ": " + ec.message();
            return false;
        }
        for (; it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (it.depth() > 24) { // symlink loops
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            FileInfo fi;
            fi.originalPath = it->path().lexically_relative(root).generic_string(); // not fs::relative: keep symlinked dirs
            fi.path = normalisePath(fi.originalPath);
            fi.size = it->file_size(ec);
            fi.source = "dir:" + name_;
            files_.try_emplace(fi.path, std::move(fi));
        }
        return true;
    }

    std::string_view name() const override { return name_; }

    std::vector<FileInfo> list() const override
    {
        std::vector<FileInfo> out;
        out.reserve(files_.size());
        for (const auto& [k, v] : files_) out.push_back(v);
        return out;
    }

    bool contains(std::string_view p) const override { return files_.contains(normalisePath(p)); }

    std::optional<std::vector<std::uint8_t>> read(std::string_view p) const override
    {
        auto it = files_.find(normalisePath(p));
        if (it == files_.end()) return std::nullopt;
        const fs::path full = root_ / it->second.originalPath;
        const int fd = openRead(full);
        if (fd < 0) {
            log::error("cannot open {}: {}", full.string(), std::strerror(errno));
            return std::nullopt;
        }
        std::vector<std::uint8_t> out(static_cast<std::size_t>(fileSize(fd)));
        const bool ok = preadAll(fd, out.data(), out.size(), 0);
        closeFile(fd);
        if (!ok) {
            log::error("read error on {}", full.string());
            return std::nullopt;
        }
        return out;
    }

private:
    fs::path root_;
    std::string name_;
    std::map<std::string, FileInfo> files_;
};

} // namespace

std::unique_ptr<IArchive> openRodArchive(const fs::path& file, std::string& error)
{
    auto a = std::make_unique<ZipArchive>();
    if (!a->open(file, error)) return nullptr;
    return a;
}

std::unique_ptr<IArchive> openDirectory(const fs::path& root, std::string& error)
{
    auto a = std::make_unique<DirArchive>();
    if (!a->open(root, error)) return nullptr;
    return a;
}

std::vector<RodEntryCheck> verifyRodArchive(const IArchive& archive)
{
    std::vector<RodEntryCheck> out;
    const auto* zip = dynamic_cast<const ZipArchive*>(&archive);
    if (!zip) return out;
    out.reserve(zip->entries().size());
    for (const auto& e : zip->entries()) {
        RodEntryCheck c;
        c.info = e.info;
        c.method = e.method;
        c.compressedSize = e.csize;
        c.crc = e.crc;
        c.directory = e.directory;
        c.ok = e.directory || zip->readEntry(e, c.error).has_value();
        out.push_back(std::move(c));
    }
    return out;
}

std::vector<RodEntryCheck> describeRodArchive(const IArchive& archive)
{
    std::vector<RodEntryCheck> out;
    const auto* zip = dynamic_cast<const ZipArchive*>(&archive);
    if (!zip) return out;
    for (const auto& e : zip->entries())
        out.push_back({e.info, e.method, e.csize, e.crc, e.directory, true, {}});
    return out;
}

bool isRodArchive(const IArchive& archive) { return dynamic_cast<const ZipArchive*>(&archive) != nullptr; }

void Vfs::mount(std::unique_ptr<IArchive> source)
{
    if (source) sources_.push_back(std::move(source));
}

void Vfs::setSearchPaths(std::vector<std::string> dirs)
{
    searchPaths_.clear();
    for (auto& d : dirs)
        if (auto n = normalisePath(d); !n.empty()) searchPaths_.push_back(std::move(n));
}

std::optional<Vfs::Location> Vfs::locate(std::string_view path) const
{
    const std::string n = normalisePath(path);
    if (n.empty()) return std::nullopt;
    std::string candidate;
    for (const auto& s : sources_) {
        if (s->contains(n)) return Location{s.get(), n};
        for (const auto& dir : searchPaths_) {
            candidate.assign(dir).append(1, '/').append(n);
            if (s->contains(candidate)) return Location{s.get(), candidate};
        }
    }
    return std::nullopt;
}

std::optional<std::vector<std::uint8_t>> Vfs::read(std::string_view path) const
{
    auto loc = locate(path);
    if (!loc) return std::nullopt;
    return loc->source->read(loc->path);
}

std::optional<std::string> Vfs::readText(std::string_view path) const
{
    auto d = read(path);
    if (!d) return std::nullopt;
    return std::string(d->begin(), d->end());
}

bool Vfs::exists(std::string_view path) const { return locate(path).has_value(); }

std::vector<FileInfo> Vfs::list(std::string_view dirPrefix, bool recursive) const
{
    std::string prefix = normalisePath(dirPrefix);
    if (!prefix.empty()) prefix += '/';
    std::map<std::string, FileInfo> merged;
    for (const auto& s : sources_) {
        for (auto& f : s->list()) {
            if (!f.path.starts_with(prefix)) continue;
            if (!recursive && f.path.find('/', prefix.size()) != std::string::npos) continue;
            merged.try_emplace(f.path, std::move(f)); // earlier source wins
        }
    }
    std::vector<FileInfo> out;
    out.reserve(merged.size());
    for (auto& [k, v] : merged) out.push_back(std::move(v));
    return out;
}

} // namespace hr::core
