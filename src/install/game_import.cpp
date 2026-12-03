#include "install/game_import.h"

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <format>
#include <memory>
#include <set>

#include <libunshield.h>
#include <zlib.h>

#include "core/log.h"
#include "core/paths.h"

namespace hr::install {

namespace fs = std::filesystem;
namespace hlog = core::log;

namespace {

struct FileCloser {
    void operator()(std::FILE* f) const { std::fclose(f); }
};
using File = std::unique_ptr<std::FILE, FileCloser>;

#ifdef _WIN32
File openFile(const fs::path& p, const char* mode) { return File(::_wfopen(p.c_str(), fs::path(mode).c_str())); }
#else
File openFile(const fs::path& p, const char* mode) { return File(std::fopen(p.c_str(), mode)); }
#endif

std::string lower(std::string_view s)
{
    std::string r(s);
    for (char& c : r) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return r;
}

bool endsWithNoCase(std::string_view s, std::string_view suffix)
{
    return s.size() >= suffix.size() && lower(s.substr(s.size() - suffix.size())) == lower(suffix);
}

std::uint32_t le16(const unsigned char* p) { return static_cast<std::uint32_t>(p[0] | p[1] << 8); }
std::uint32_t le32(const unsigned char* p)
{
    return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
           static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}

bool readAt(std::FILE* f, std::uint64_t off, void* buf, std::size_t n)
{
    return fseeko(f, static_cast<off_t>(off), SEEK_SET) == 0 && std::fread(buf, 1, n, f) == n;
}

std::string writeError(const fs::path& p)
{
    if (errno == ENOSPC) return "Not enough disk space to write " + p.string();
    return std::format("Cannot write {}: {}", p.string(), std::strerror(errno));
}

// Streams size bytes at off of in to out (created/truncated).
bool copyRange(std::FILE* in, std::uint64_t off, std::uint64_t size, const fs::path& out, std::string& error)
{
    File o = openFile(out, "wb");
    if (!o) {
        error = writeError(out);
        return false;
    }
    if (fseeko(in, static_cast<off_t>(off), SEEK_SET) != 0) {
        error = "Cannot read the CD image (seek failed)";
        return false;
    }
    std::vector<char> buf(1 << 20);
    while (size > 0) {
        const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(size, buf.size()));
        if (std::fread(buf.data(), 1, n, in) != n) {
            error = "The CD image is truncated or unreadable";
            return false;
        }
        if (std::fwrite(buf.data(), 1, n, o.get()) != n) {
            error = writeError(out);
            return false;
        }
        size -= n;
    }
    if (std::fclose(o.release()) != 0) {
        error = writeError(out);
        return false;
    }
    return true;
}

// Removes the temporary folder on every path.
struct TempDir {
    fs::path path;
    ~TempDir()
    {
        std::error_code ec;
        if (!path.empty()) fs::remove_all(path, ec);
    }
};

// unshield's extraction naming (src/unshield.c extract_file): '\\' -> '/', " <>[]" and non-printables -> '_' in the
// group and directory part; file names only lose non-printables. The script and the Wine-verified layout use these.
std::string mangleDir(std::string_view s)
{
    std::string r(s);
    for (char& c : r) {
        if (c == '\\') c = '/';
        else if (c == ' ' || c == '<' || c == '>' || c == '[' || c == ']' || !std::isprint(static_cast<unsigned char>(c)))
            c = '_';
    }
    return r;
}

std::string mangleFile(std::string_view s)
{
    std::string r(s);
    for (char& c : r)
        if (!std::isprint(static_cast<unsigned char>(c))) c = '_';
    return r;
}

// File group (mangled) -> install path ("" = game folder). InstallShield data1.hdr component destinations, confirmed
// by a Wine install. Later groups overwrite earlier ones. Not installed: MPEG4 codec (system dir; title.avi is decoded
// natively), InstallShield engine/support files.
constexpr std::array<std::pair<std::string_view, std::string_view>, 10> kGroups{{
    {"Program_Files", ""},
    {"configs", "cfg"},
    {"Candycoats", "Images"},
    {"Paint_Shop", "paintshop"},
    {"covers", ""}, // covers/menu/magazine -> menu/magazine
    {"Manual", ""},
    {"ogg", "ogg"},
    {"videos", "videos"},
    {"modding", "modding"},
    {"web", "web"},
}};

constexpr std::string_view kNotHotRod = " (is this the Hot Rod: American Street Drag CD?)";

bool isCabinetName(std::string_view name) // data<N>.hdr / data<N>.cab
{
    const std::string n = lower(name);
    if (n.size() < 9 || !n.starts_with("data") || !(n.ends_with(".hdr") || n.ends_with(".cab"))) return false;
    for (std::size_t i = 4; i < n.size() - 4; ++i)
        if (!std::isdigit(static_cast<unsigned char>(n[i]))) return false;
    return true;
}

// Bounded case-insensitive search for data1.hdr (mounted CD or copied folder).
std::optional<fs::path> findHeader(const fs::path& root, int depth)
{
    if (auto p = core::findChildNoCase(root, "data1.hdr"); p && fs::is_regular_file(*p)) return p;
    if (depth == 0) return std::nullopt;
    std::error_code ec;
    for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
         it.increment(ec))
        if (it->is_directory(ec))
            if (auto p = findHeader(it->path(), depth - 1)) return p;
    return std::nullopt;
}

// Copies data1.hdr and data<N>.cab of the image into dir; returns the copied data1.hdr.
std::optional<fs::path> copyCabinetsFromIso(const fs::path& iso, const fs::path& dir, std::string& error,
                                            const Progress& progress)
{
    auto files = listIso(iso, error);
    if (!files) return std::nullopt;
    const auto hdr = std::find_if(files->begin(), files->end(), [](const IsoFile& f) {
        const auto slash = f.path.rfind('/');
        return lower(f.path.substr(slash == std::string::npos ? 0 : slash + 1)) == "data1.hdr";
    });
    if (hdr == files->end()) {
        error = "data1.hdr not found in " + iso.filename().string() + std::string(kNotHotRod);
        return std::nullopt;
    }
    const std::string folder = hdr->path.substr(0, hdr->path.rfind('/') + 1); // "" or "DIR/"
    std::vector<const IsoFile*> wanted;
    std::uint64_t total = 0;
    for (const auto& f : *files) {
        if (!f.path.starts_with(folder)) continue;
        const std::string_view name = std::string_view(f.path).substr(folder.size());
        if (name.find('/') != std::string_view::npos || !isCabinetName(name)) continue;
        wanted.push_back(&f);
        total += f.size;
    }
    File in = openFile(iso, "rb");
    if (!in) {
        error = std::format("Cannot open {}: {}", iso.string(), std::strerror(errno));
        return std::nullopt;
    }
    std::uint64_t done = 0;
    for (const IsoFile* f : wanted) {
        if (progress) progress("Reading the CD image", total ? static_cast<float>(done) / static_cast<float>(total) : 0.0f);
        const fs::path out = dir / lower(f->path.substr(folder.size()));
        if (!copyRange(in.get(), f->offset, f->size, out, error)) return std::nullopt;
        done += f->size;
    }
    return dir / "data1.hdr";
}

} // namespace

fs::path defaultImportDir() { return core::dataDir() / "game"; }

std::optional<std::vector<IsoFile>> listIso(const fs::path& iso, std::string& error)
{
    File f = openFile(iso, "rb");
    if (!f) {
        error = std::format("Cannot open {}: {}", iso.string(), std::strerror(errno));
        return std::nullopt;
    }
    std::error_code ec;
    const std::uint64_t imageSize = fs::file_size(iso, ec);
    const std::string notIso = iso.filename().string() + " is not an ISO9660 CD image";
    // Volume descriptors from sector 16; type 1 = primary, 255 = terminator.
    std::array<unsigned char, 2048> vd{};
    std::uint32_t block = 0;
    for (std::uint64_t s = 16; s < 64; ++s) {
        if (!readAt(f.get(), s * 2048, vd.data(), vd.size()) || std::memcmp(vd.data() + 1, "CD001", 5) != 0) break;
        if (vd[0] == 1) {
            block = le16(vd.data() + 128);
            break;
        }
        if (vd[0] == 255) break;
    }
    if (block < 512 || block > 2048 || (block & (block - 1)) != 0) {
        error = notIso;
        return std::nullopt;
    }
    struct Dir {
        std::string prefix;
        std::uint64_t extent, size;
        int depth;
    };
    const unsigned char* root = vd.data() + 156;
    std::vector<Dir> todo{{"", le32(root + 2), le32(root + 10), 0}};
    std::set<std::uint64_t> seen;
    std::vector<IsoFile> out;
    std::vector<unsigned char> buf;
    while (!todo.empty()) {
        const Dir d = todo.back();
        todo.pop_back();
        const std::uint64_t off = d.extent * block;
        if (d.depth > 16 || !seen.insert(d.extent).second || d.size > (16u << 20) || off + d.size > imageSize) {
            error = notIso + " (corrupt directory tree)";
            return std::nullopt;
        }
        buf.resize(d.size);
        if (!readAt(f.get(), off, buf.data(), buf.size())) {
            error = iso.filename().string() + " is truncated";
            return std::nullopt;
        }
        for (std::size_t p = 0; p < buf.size();) {
            const unsigned len = buf[p];
            if (len == 0) { // records never cross a block: continue in the next one
                p = (p / block + 1) * block;
                continue;
            }
            if (len < 34 || p + len > buf.size() || 33u + buf[p + 32] > len) {
                error = notIso + " (corrupt directory record)";
                return std::nullopt;
            }
            const unsigned char* r = buf.data() + p;
            p += len;
            std::string name(reinterpret_cast<const char*>(r + 33), r[32]);
            if (name.size() == 1 && (name[0] == 0 || name[0] == 1)) continue; // "." and ".."
            if (const auto semi = name.find(';'); semi != std::string::npos) name.resize(semi);
            if (!name.empty() && name.back() == '.') name.pop_back();
            if (name.empty() || name == ".." || name.find('/') != std::string::npos) continue;
            const std::uint64_t extent = le32(r + 2), size = le32(r + 10);
            if (r[25] & 2) {
                todo.push_back({d.prefix + name + "/", extent, size, d.depth + 1});
            } else {
                // shortcut: multi-extent files (flag 0x80, > 4 GiB) are not joined; the Hot Rod CD has none.
                if (extent * block + size > imageSize) {
                    error = iso.filename().string() + " is truncated (" + name + " lies past its end)";
                    return std::nullopt;
                }
                out.push_back({d.prefix + name, extent * block, size});
            }
        }
    }
    return out;
}

std::optional<std::string> extractZipMember(const fs::path& zip, std::string_view suffix, const fs::path& out,
                                            std::string& error, const Progress& progress)
{
    File f = openFile(zip, "rb");
    if (!f) {
        error = std::format("Cannot open {}: {}", zip.string(), std::strerror(errno));
        return std::nullopt;
    }
    std::error_code ec;
    const std::uint64_t fileSize = fs::file_size(zip, ec);
    const std::string notZip = zip.filename().string() + " is not a readable ZIP archive";
    // End of central directory: last 22 bytes + up to 64 KiB comment.
    const std::uint64_t tail = std::min<std::uint64_t>(fileSize, 22 + 65535);
    std::vector<unsigned char> t(tail);
    if (tail < 22 || !readAt(f.get(), fileSize - tail, t.data(), t.size())) {
        error = notZip;
        return std::nullopt;
    }
    std::size_t eocd = std::string::npos;
    for (std::size_t i = tail - 22 + 1; i-- > 0;)
        if (le32(&t[i]) == 0x06054b50u) {
            eocd = i;
            break;
        }
    if (eocd == std::string::npos) {
        error = notZip;
        return std::nullopt;
    }
    const std::uint32_t count = le16(&t[eocd + 10]), cdSize = le32(&t[eocd + 12]), cdOff = le32(&t[eocd + 16]);
    // shortcut: no ZIP64 (archives/members > 4 GiB); CD images are < 1 GiB.
    if (cdOff == 0xffffffffu || static_cast<std::uint64_t>(cdOff) + cdSize > fileSize) {
        error = notZip + " (ZIP64 or corrupt)";
        return std::nullopt;
    }
    std::vector<unsigned char> cd(cdSize);
    if (!readAt(f.get(), cdOff, cd.data(), cd.size())) {
        error = notZip;
        return std::nullopt;
    }
    for (std::size_t p = 0, i = 0; i < count; ++i) {
        if (p + 46 > cd.size() || le32(&cd[p]) != 0x02014b50u) {
            error = notZip + " (corrupt central directory)";
            return std::nullopt;
        }
        const unsigned char* e = &cd[p];
        const std::uint32_t method = le16(e + 10), crc = le32(e + 16), csize = le32(e + 20), usize = le32(e + 24);
        const std::uint32_t nameLen = le16(e + 28), local = le32(e + 42);
        const std::size_t next = p + 46 + nameLen + le16(e + 30) + le16(e + 32);
        if (p + 46 + nameLen > cd.size()) {
            error = notZip;
            return std::nullopt;
        }
        const std::string name(reinterpret_cast<const char*>(e + 46), nameLen);
        p = next;
        if (!endsWithNoCase(name, suffix)) continue;
        if (csize == 0xffffffffu || usize == 0xffffffffu || local == 0xffffffffu) {
            error = name + ": ZIP64 members are not supported";
            return std::nullopt;
        }
        if (method != 0 && method != 8) {
            error = std::format("{}: unsupported ZIP compression method {}", name, method);
            return std::nullopt;
        }
        std::array<unsigned char, 30> lh{};
        if (!readAt(f.get(), local, lh.data(), lh.size()) || le32(lh.data()) != 0x04034b50u) {
            error = notZip + " (corrupt local header)";
            return std::nullopt;
        }
        const std::uint64_t data = static_cast<std::uint64_t>(local) + 30 + le16(&lh[26]) + le16(&lh[28]);
        if (data + csize > fileSize || fseeko(f.get(), static_cast<off_t>(data), SEEK_SET) != 0) {
            error = zip.filename().string() + " is truncated";
            return std::nullopt;
        }
        File o = openFile(out, "wb");
        if (!o) {
            error = writeError(out);
            return std::nullopt;
        }
        z_stream zs{};
        if (method == 8 && inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
            error = "zlib initialisation failed";
            return std::nullopt;
        }
        const std::unique_ptr<z_stream, void (*)(z_stream*)> zguard(method == 8 ? &zs : nullptr,
                                                                     [](z_stream* s) { inflateEnd(s); });
        std::vector<unsigned char> inBuf(1 << 20), outBuf(1 << 20);
        uLong sum = crc32(0L, nullptr, 0);
        std::uint64_t left = csize, written = 0;
        bool end = false;
        while (!end) {
            const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(left, inBuf.size()));
            if (n > 0 && std::fread(inBuf.data(), 1, n, f.get()) != n) {
                error = zip.filename().string() + " is truncated";
                return std::nullopt;
            }
            left -= n;
            const auto emit = [&](const unsigned char* b, std::size_t k) {
                sum = crc32(sum, b, static_cast<uInt>(k));
                written += k;
                return std::fwrite(b, 1, k, o.get()) == k;
            };
            if (method == 0) {
                if (!emit(inBuf.data(), n)) {
                    error = writeError(out);
                    return std::nullopt;
                }
                end = left == 0;
            } else {
                zs.next_in = inBuf.data();
                zs.avail_in = static_cast<uInt>(n);
                do {
                    zs.next_out = outBuf.data();
                    zs.avail_out = static_cast<uInt>(outBuf.size());
                    const int rc = inflate(&zs, Z_NO_FLUSH);
                    if (rc != Z_OK && rc != Z_STREAM_END && !(rc == Z_BUF_ERROR && left > 0)) {
                        error = name + ": corrupt compressed data (damaged download?)";
                        return std::nullopt;
                    }
                    if (!emit(outBuf.data(), outBuf.size() - zs.avail_out)) {
                        error = writeError(out);
                        return std::nullopt;
                    }
                    end = rc == Z_STREAM_END;
                } while (!end && zs.avail_out == 0);
                if (!end && left == 0 && zs.avail_in == 0) {
                    error = name + ": compressed data ends early (damaged download?)";
                    return std::nullopt;
                }
            }
            if (progress && usize) progress("Unpacking " + name, static_cast<float>(written) / static_cast<float>(usize));
        }
        if (written != usize || sum != crc) {
            error = name + ": CRC/size mismatch (damaged download?)";
            return std::nullopt;
        }
        if (std::fclose(o.release()) != 0) {
            error = writeError(out);
            return std::nullopt;
        }
        return name;
    }
    error = std::format("No {} file inside {}", suffix, zip.filename().string());
    return std::nullopt;
}

ImportResult importGame(const fs::path& source, const fs::path& dest, const Progress& progress)
{
    ImportResult res;
    std::error_code ec;
    const std::string ext = lower(source.extension().string());
    const bool isDir = fs::is_directory(source, ec);
    if (!fs::exists(source, ec)) {
        res.error = source.string() + " does not exist";
        return res;
    }
    if (!isDir && ext != ".zip" && ext != ".iso") {
        res.error = source.filename().string() + " is not an .iso/.zip CD image or a folder";
        return res;
    }
    // A dest folder created here holds nothing but this import: remove it again when the import fails.
    struct DestGuard {
        const ImportResult& res;
        fs::path created;
        ~DestGuard()
        {
            std::error_code e;
            if (!res.ok && !created.empty()) fs::remove_all(created, e);
        }
    } destGuard{res, fs::exists(dest, ec) ? fs::path() : dest};
    fs::create_directories(dest, ec);
    if (!fs::is_directory(dest, ec)) {
        res.error = "Cannot create the game folder " + dest.string() + (ec ? ": " + ec.message() : std::string());
        return res;
    }
    TempDir tmp{dest / ".hotrod-import-tmp"};
    fs::remove_all(tmp.path, ec);
    if (!fs::create_directories(tmp.path, ec)) {
        res.error = "Cannot write to " + dest.string() + (ec ? ": " + ec.message() : std::string());
        return res;
    }

    std::optional<fs::path> hdr;
    if (isDir) {
        hdr = findHeader(source, 3);
        if (!hdr) res.error = "data1.hdr not found in " + source.string() + std::string(kNotHotRod);
    } else {
        fs::path iso = source;
        if (ext == ".zip") {
            iso = tmp.path / "cd.iso";
            if (!extractZipMember(source, ".iso", iso, res.error, progress)) return res;
        }
        hdr = copyCabinetsFromIso(iso, tmp.path, res.error, progress);
        if (ext == ".zip") fs::remove(iso, ec); // only the cabinets are needed from here on
    }
    if (!hdr) return res;

    unshield_set_log_level(UNSHIELD_LOG_LEVEL_LOWEST);
    const std::unique_ptr<Unshield, void (*)(Unshield*)> cab(unshield_open(hdr->string().c_str()), unshield_close);
    if (!cab) {
        res.error = "Cannot read the InstallShield cabinets" + std::string(kNotHotRod);
        return res;
    }
    // The cabinet must contain the data archive before anything is written to dest.
    const UnshieldFileGroup* program = nullptr;
    std::vector<std::pair<const UnshieldFileGroup*, std::string_view>> groups;
    std::size_t total = 0;
    for (const auto& [name, target] : kGroups) {
        const UnshieldFileGroup* g = nullptr;
        for (int i = 0, n = unshield_file_group_count(cab.get()); i < n && !g; ++i)
            if (const UnshieldFileGroup* c = unshield_file_group_get(cab.get(), i); c && c->name && mangleDir(c->name) == name)
                g = c;
        if (!g) {
            hlog::warn("import: file group {} missing", name);
            continue;
        }
        if (name == "Program_Files") program = g;
        groups.emplace_back(g, target);
        total += g->last_file >= g->first_file ? g->last_file - g->first_file + 1 : 0;
    }
    bool hasRod = false;
    if (program)
        for (unsigned i = program->first_file; i <= program->last_file && !hasRod; ++i) {
            const char* n = unshield_file_name(cab.get(), static_cast<int>(i));
            hasRod = n && lower(n) == "resource.rod";
        }
    if (!hasRod) {
        res.error = "resource.rod is missing from the cabinets" + std::string(kNotHotRod);
        return res;
    }

    const fs::path root = dest.lexically_normal();
    std::size_t done = 0;
    for (const auto& [g, target] : groups) {
        for (unsigned i = g->first_file; i <= g->last_file; ++i, ++done) {
            const int idx = static_cast<int>(i);
            if (!unshield_file_is_valid(cab.get(), idx)) continue;
            const char* name = unshield_file_name(cab.get(), idx);
            if (!name || !*name) continue;
            const int d = unshield_file_directory(cab.get(), idx);
            const char* dir = d >= 0 ? unshield_directory_name(cab.get(), d) : nullptr;
            const fs::path out = (root / target / mangleDir(dir ? dir : "") / mangleFile(name)).lexically_normal();
            const auto rel = out.lexically_relative(root);
            if (rel.empty() || *rel.begin() == "..") {
                res.error = std::string("Refusing to write outside the game folder: ") + name;
                return res;
            }
            if (progress) progress("Extracting game files", static_cast<float>(done) / static_cast<float>(total));
            fs::create_directories(out.parent_path(), ec);
            if (!unshield_file_save(cab.get(), idx, out.string().c_str())) {
                const auto space = fs::space(dest, ec);
                res.error = !ec && space.available < unshield_file_size(cab.get(), idx) + (1u << 20)
                                ? "Not enough disk space in " + dest.string()
                                : "Cannot extract " + rel.string() + " (damaged CD image or no write access?)";
                fs::remove(out, ec);
                return res;
            }
            ++res.files;
        }
    }
    if (!core::findDataFile(dest)) {
        res.error = "resource.rod is missing after the import";
        return res;
    }
    if (progress) progress("Done", 1.0f);
    res.ok = true;
    return res;
}

} // namespace hr::install
