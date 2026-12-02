#include "devtools/selftest.h"

#include <chrono>
#include <cmath>
#include <fstream>
#include <map>

#include <nlohmann/json.hpp>
#include <zlib.h>

#include "core/image.h"
#include "core/ini.h"
#include "core/log.h"
#include "core/vfs.h"

namespace hr::devtools {

namespace fs = std::filesystem;
namespace log = hr::core::log;
using nlohmann::json;

namespace {

std::map<std::string, StepFn, std::less<>>& registry()
{
    static std::map<std::string, StepFn, std::less<>> r;
    return r;
}

std::string replaceAll(std::string s, std::string_view from, std::string_view to)
{
    for (std::size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size()) s.replace(p, from.size(), to);
    return s;
}

std::uint32_t parseCrc(const json& v)
{
    if (v.is_number_unsigned() || v.is_number_integer()) return v.get<std::uint32_t>();
    return static_cast<std::uint32_t>(std::stoul(v.get<std::string>(), nullptr, 16));
}

StepResult needVfs(Context& c)
{
    return c.vfs ? StepResult::pass() : StepResult::fail("no game data mounted (VFS unavailable)");
}

StepResult opVfsRead(Context& c, const json& a)
{
    if (auto r = needVfs(c); !r.ok) return r;
    const std::string path = a.at("path").get<std::string>();
    auto d = c.vfs->read(path);
    if (!d) return StepResult::fail(path + ": not found or unreadable");
    if (a.contains("size") && d->size() != a["size"].get<std::size_t>())
        return StepResult::fail(std::format("{}: size {} != expected {}", path, d->size(), a["size"].get<std::size_t>()));
    const auto crc = static_cast<std::uint32_t>(crc32(0L, d->data(), static_cast<uInt>(d->size())));
    if (a.contains("crc") && crc != parseCrc(a["crc"]))
        return StepResult::fail(std::format("{}: crc {:08x} != expected {:08x}", path, crc, parseCrc(a["crc"])));
    return StepResult::pass(std::format("{} bytes crc {:08x}", d->size(), crc));
}

StepResult opVfsListCount(Context& c, const json& a)
{
    if (auto r = needVfs(c); !r.ok) return r;
    const auto n = c.vfs->list(a.value("prefix", std::string{}), a.value("recursive", true)).size();
    if (a.contains("expect") && n != a["expect"].get<std::size_t>())
        return StepResult::fail(std::format("{} entries, expected {}", n, a["expect"].get<std::size_t>()));
    if (a.contains("min") && n < a["min"].get<std::size_t>()) return StepResult::fail(std::format("{} entries < min", n));
    if (a.contains("max") && n > a["max"].get<std::size_t>()) return StepResult::fail(std::format("{} entries > max", n));
    return StepResult::pass(std::format("{} entries", n));
}

StepResult opIniGet(Context& c, const json& a)
{
    if (auto r = needVfs(c); !r.ok) return r;
    const std::string path = a.at("path").get<std::string>();
    auto text = c.vfs->readText(path);
    if (!text) return StepResult::fail(path + ": not found");
    const bool spaceTab = a.value("delimiters", std::string("tab")) == "space_tab";
    core::Tokenizer t(*text, spaceTab ? core::Tokenizer::kSpaceTab : core::Tokenizer::kTab, a.value("lowercase", false));
    const std::string key = a.at("key").get<std::string>();
    auto v = t.value(key, a.value("index", std::size_t{1}));
    if (!v) return StepResult::fail(std::format("{}: key {} (token {}) not found", path, key, a.value("index", 1)));
    if (a.contains("expect") && *v != a["expect"].get<std::string>())
        return StepResult::fail(std::format("{} = '{}', expected '{}'", key, *v, a["expect"].get<std::string>()));
    if (a.contains("expect_int") && core::parseIntToken(*v) != a["expect_int"].get<int>())
        return StepResult::fail(std::format("{} = {}, expected {}", key, core::parseIntToken(*v), a["expect_int"].get<int>()));
    if (a.contains("expect_float") && std::abs(core::parseFloatToken(*v) - a["expect_float"].get<float>()) > 1e-4f)
        return StepResult::fail(std::format("{} = {}, expected {}", key, core::parseFloatToken(*v), a["expect_float"].get<float>()));
    return StepResult::pass(std::format("{} = '{}'", key, *v));
}

StepResult opImageDecode(Context& c, const json& a)
{
    if (auto r = needVfs(c); !r.ok) return r;
    const std::string path = a.at("path").get<std::string>();
    auto d = c.vfs->read(path);
    if (!d) return StepResult::fail(path + ": not found");
    std::string err;
    auto img = core::decodeImage(*d, path, err);
    if (!img) return StepResult::fail(path + ": " + err);
    if ((a.contains("width") && img->width != a["width"].get<std::uint32_t>()) ||
        (a.contains("height") && img->height != a["height"].get<std::uint32_t>()))
        return StepResult::fail(std::format("{}x{} differs from expected", img->width, img->height));
    return StepResult::pass(std::format("{}x{}", img->width, img->height));
}

StepResult opRenderFrames(Context& c, const json& a) { return c.renderFrames(a.value("n", a.value("count", 1))); }

StepResult opSleepFrames(Context& c, const json& a)
{
    if (!c.renderer || !c.drawFrame) return StepResult::pass("no renderer");
    const int n = a.value("n", a.value("count", 1));
    for (int i = 0; i < n; ++i) {
        if (c.pumpEvents) c.pumpEvents();
        c.drawFrame(*c.renderer);
    }
    return StepResult::pass();
}

StepResult ensureFrame(Context& c)
{
    if (!c.lastFrame.empty()) return StepResult::pass();
    return c.renderFrames(1);
}

StepResult opScreenshot(Context& c, const json& a)
{
    if (!c.renderer) return StepResult::fail("screenshot needs a renderer");
    if (auto r = ensureFrame(c); !r.ok) return r;
    const fs::path out = c.resolveOutput(a.at("path").get<std::string>());
    core::Image img{static_cast<std::uint32_t>(c.lastWidth), static_cast<std::uint32_t>(c.lastHeight), c.lastFrame};
    std::string err;
    if (!core::writePng(out, img, err)) return StepResult::fail(err);
    return StepResult::pass(out.string());
}

StepResult opCompareScreenshot(Context& c, const json& a)
{
    if (!c.renderer) return StepResult::fail("compare_screenshot needs a renderer");
    if (auto r = ensureFrame(c); !r.ok) return r;
    const fs::path ref = c.resolveInput(a.at("reference").get<std::string>());
    std::error_code ec;
    if (!fs::exists(ref, ec)) {
        if (a.value("update", false)) {
            core::Image img{static_cast<std::uint32_t>(c.lastWidth), static_cast<std::uint32_t>(c.lastHeight), c.lastFrame};
            std::string err;
            if (!core::writePng(ref, img, err)) return StepResult::fail(err);
            return StepResult::pass("reference created: " + ref.string());
        }
        return StepResult::fail("reference missing: " + ref.string());
    }
    std::string err;
    auto img = core::loadImageFile(ref, err);
    if (!img) return StepResult::fail(err);
    const auto d = compareRgba(c.lastFrame, c.lastWidth, c.lastHeight, img->rgba, static_cast<int>(img->width),
                               static_cast<int>(img->height));
    if (!d.sameSize)
        return StepResult::fail(std::format("size {}x{} != reference {}x{}", c.lastWidth, c.lastHeight, img->width, img->height));
    const double maxRmse = a.value("max_rmse", a.value("tolerance", 2.0));
    const double minPsnr = a.value("min_psnr", 0.0);
    const std::string m = std::format("rmse {:.3f} psnr {:.2f} dB max {:.0f}", d.rmse, d.psnr, d.maxAbs);
    if (d.rmse > maxRmse || d.psnr < minPsnr) return StepResult::fail(m);
    return StepResult::pass(m);
}

} // namespace

void registerOp(std::string name, StepFn fn) { registry()[std::move(name)] = std::move(fn); }

const StepFn* findOp(std::string_view name)
{
    auto it = registry().find(name);
    return it == registry().end() ? nullptr : &it->second;
}

std::vector<std::string> opNames()
{
    std::vector<std::string> out;
    for (const auto& [k, v] : registry()) out.push_back(k);
    return out;
}

void registerBuiltinOps()
{
    registerOp("vfs_read", opVfsRead);
    registerOp("vfs_list_count", opVfsListCount);
    registerOp("ini_get", opIniGet);
    registerOp("image_decode", opImageDecode);
    registerOp("render_frames", opRenderFrames);
    registerOp("sleep_frames", opSleepFrames);
    registerOp("screenshot", opScreenshot);
    registerOp("compare_screenshot", opCompareScreenshot);
}

StepResult Context::renderFrames(int n)
{
    if (!renderer) return StepResult::fail("no renderer");
    if (!drawFrame) return StepResult::fail("no frame callback installed");
    for (int i = 0; i < n; ++i) {
        if (pumpEvents) pumpEvents();
        drawFrame(*renderer);
    }
    if (!renderer->readback(lastFrame, lastWidth, lastHeight) || lastFrame.empty())
        return StepResult::fail("readback failed");
    return StepResult::pass(std::format("{} frames, {}x{}", n, lastWidth, lastHeight));
}

fs::path Context::resolveInput(const std::string& p) const
{
    fs::path q = replaceAll(p, "{backend}", backend);
    return q.is_absolute() ? q : scenarioDir / q;
}

fs::path Context::resolveOutput(const std::string& p) const
{
    fs::path q = replaceAll(p, "{backend}", backend);
    return q.is_absolute() || outputDir.empty() ? q : outputDir / q;
}

ImageDiff compareRgba(const std::vector<std::uint8_t>& a, int aw, int ah, const std::vector<std::uint8_t>& b, int bw,
                      int bh)
{
    ImageDiff d;
    const std::size_t n = static_cast<std::size_t>(aw) * ah;
    if (aw != bw || ah != bh || a.size() < n * 4 || b.size() < n * 4 || n == 0) return d;
    d.sameSize = true;
    double sum = 0;
    for (std::size_t i = 0; i < n; ++i) {
        for (int ch = 0; ch < 3; ++ch) {
            const double e = static_cast<double>(a[i * 4 + ch]) - b[i * 4 + ch];
            sum += e * e;
            d.maxAbs = std::max(d.maxAbs, std::abs(e));
        }
    }
    const double mse = sum / static_cast<double>(n * 3);
    d.rmse = std::sqrt(mse);
    d.psnr = mse == 0 ? INFINITY : 10.0 * std::log10(255.0 * 255.0 / mse);
    return d;
}

int runSelfTest(const fs::path& scenario, const std::optional<fs::path>& reportPath, Context base,
                const RunnerHooks& hooks)
{
    json spec;
    try {
        std::ifstream f(scenario);
        if (!f) {
            log::error("self-test: cannot open {}", scenario.string());
            return 2;
        }
        spec = json::parse(f, nullptr, true, /*ignore_comments=*/true);
    } catch (const json::exception& e) {
        log::error("self-test: {}: {}", scenario.string(), e.what());
        return 2;
    }
    const std::string name = spec.value("name", scenario.stem().string());
    const std::string rendererSel = spec.value("renderer", std::string("none"));
    WindowConfig wc;
    if (auto w = spec.find("window"); w != spec.end()) {
        wc.width = w->value("width", wc.width);
        wc.height = w->value("height", wc.height);
        wc.hidden = w->value("hidden", wc.hidden);
    }
    std::vector<std::string> backends;
    if (rendererSel == "both") backends = {"opengl", "vulkan"};
    else if (rendererSel == "opengl" || rendererSel == "vulkan" || rendererSel == "none") backends = {rendererSel};
    else {
        log::error("self-test {}: invalid renderer '{}'", name, rendererSel);
        return 2;
    }
    const json steps = spec.value("steps", json::array());
    for (const auto& s : steps) {
        if (!s.is_object() || !s.contains("op") || !findOp(s["op"].get<std::string>())) {
            log::error("self-test {}: unknown or missing op in step {}", name, s.dump());
            return 2;
        }
    }
    if (spec.value("requires_game", true) && !base.vfs) {
        std::printf("[SKIP] %s: game data not found\n", name.c_str());
        return 77;
    }
    if (base.scenarioDir.empty()) base.scenarioDir = scenario.parent_path();

    json report{{"name", name}, {"renderer", rendererSel}, {"runs", json::array()}};
    bool allOk = true;
    std::map<std::string, Context> finals;
    for (const auto& be : backends) {
        Context ctx = base;
        ctx.backend = be;
        json run{{"backend", be}, {"steps", json::array()}};
        std::unique_ptr<BackendSession> session;
        std::string err;
        if (be != "none") {
            session = hooks.openBackend
                          ? hooks.openBackend(be == "opengl" ? render::Backend::OpenGL : render::Backend::Vulkan, wc, err)
                          : nullptr;
            if (!session) {
                if (err.empty()) err = "no backend factory";
                std::printf("[FAIL] %s/%s: cannot open backend: %s\n", name.c_str(), be.c_str(), err.c_str());
                run["error"] = err;
                report["runs"].push_back(run);
                allOk = false;
                continue;
            }
            ctx.renderer = session->renderer();
            ctx.session = session.get();
        }
        if (hooks.prepare) hooks.prepare(ctx);
        int idx = 0;
        bool runOk = true;
        for (const auto& s : steps) {
            ++idx;
            const std::string op = s["op"].get<std::string>();
            const auto t0 = std::chrono::steady_clock::now();
            StepResult r;
            try {
                r = (*findOp(op))(ctx, s);
            } catch (const std::exception& e) {
                r = StepResult::fail(std::string("exception: ") + e.what());
            }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::printf("[%s] %s/%s #%d %s (%.1f ms) %s\n", r.ok ? "PASS" : "FAIL", name.c_str(), be.c_str(), idx,
                        op.c_str(), ms, r.message.c_str());
            std::fflush(stdout);
            run["steps"].push_back({{"op", op}, {"ok", r.ok}, {"message", r.message}, {"ms", ms}});
            if (!r.ok) {
                runOk = false;
                break; // later steps usually depend on earlier ones
            }
        }
        if (hooks.release) hooks.release(ctx);
        run["ok"] = runOk;
        allOk = allOk && runOk;
        report["runs"].push_back(run);
        finals.emplace(be, std::move(ctx));
    }
    if (auto cmp = spec.find("compare_backends"); cmp != spec.end() && finals.size() == 2) {
        const auto& a = finals.at("opengl");
        const auto& b = finals.at("vulkan");
        const auto d = compareRgba(a.lastFrame, a.lastWidth, a.lastHeight, b.lastFrame, b.lastWidth, b.lastHeight);
        const double maxRmse = cmp->value("max_rmse", 3.0);
        const double minPsnr = cmp->value("min_psnr", 0.0);
        const bool ok = d.sameSize && d.rmse <= maxRmse && d.psnr >= minPsnr;
        std::printf("[%s] %s compare opengl vs vulkan: %s rmse %.3f psnr %.2f dB max %.0f\n", ok ? "PASS" : "FAIL",
                    name.c_str(), d.sameSize ? "" : "SIZE MISMATCH", d.rmse, d.psnr, d.maxAbs);
        report["compare_backends"] = {{"ok", ok}, {"rmse", d.rmse}, {"psnr", std::isinf(d.psnr) ? 999.0 : d.psnr},
                                      {"max_abs", d.maxAbs}};
        allOk = allOk && ok;
    }
    report["ok"] = allOk;
    if (reportPath) {
        std::ofstream f(*reportPath);
        f << report.dump(2) << '\n';
        if (!f) log::error("cannot write self-test report {}", reportPath->string());
    }
    std::printf("%s %s\n", allOk ? "SELFTEST PASSED" : "SELFTEST FAILED", name.c_str());
    return allOk ? 0 : 1;
}

} // namespace hr::devtools
