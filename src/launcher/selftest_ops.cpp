// Launcher self-test ops (registered by the app; see launcher.h).
#include <fstream>
#include <memory>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include "core/paths.h"
#include "devtools/selftest.h"
#include "launcher/launcher.h"
#include "save/profile_io.h"

namespace hr::launcher {

namespace fs = std::filesystem;
using devtools::Context;
using devtools::StepResult;
using nlohmann::json;

namespace {

struct State {
    core::Settings settings;
    Paths paths;
    std::unique_ptr<Model> model;
    std::unique_ptr<Launcher> ui;
    ~State()
    {
        ui.reset(); // GPU textures go first
    }
};

State* state(Context& ctx)
{
    auto it = ctx.scratch.find("launcher");
    return it == ctx.scratch.end() ? nullptr : static_cast<State*>(it->second.get());
}

std::optional<Field> field(const json& a, std::string& err)
{
    const std::string id = a.value("field", "");
    auto f = fieldFromId(id);
    if (!f) err = "unknown launcher field '" + id + "'";
    return f;
}

std::string jsonText(const json& j) { return j.is_string() ? j.get<std::string>() : j.dump(); }

const char* resultName(Result r)
{
    switch (r) {
    case Result::None: return "none";
    case Result::Launch: return "launch";
    case Result::ConfigureControls: return "configure_controls";
    case Result::Quit: return "quit";
    }
    return "?";
}

// Hidden self-test windows: one per session.
void windowPixelSize(int& w, int& h)
{
    w = h = 0;
    int n = 0;
    if (SDL_Window** wins = SDL_GetWindows(&n)) {
        if (n > 0) SDL_GetWindowSizeInPixels(wins[0], &w, &h);
        SDL_free(wins);
    }
}

#define HR_LAUNCHER_STATE                                                                                              \
    State* st = state(ctx);                                                                                            \
    if (!st) return StepResult::fail("launcher_open first");

} // namespace

void registerSelfTestOps()
{
    // {"dir": "launcher_test", "game_dir": "<path>"|false}: fresh settings/saves in dir (wiped); game_dir false =
    // no folder (plain style), default = auto-detection ($HR_GAME_DIR first).
    devtools::registerOp("launcher_open", [](Context& ctx, const json& a) {
        ctx.scratch.erase("launcher");
        auto st = std::make_shared<State>();
        const fs::path dir = ctx.resolveOutput(a.value("dir", "launcher_test"));
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        st->paths = {dir / "settings.json", dir / "saves", dir / "input.json"};
        std::optional<fs::path> detected;
        const auto g = a.find("game_dir");
        if (g != a.end() && g->is_string()) detected = fs::path(g->get<std::string>());
        else if (g == a.end() || !g->is_boolean() || g->get<bool>()) detected = core::findGameDir({}, {}).found;
        st->model = std::make_unique<Model>(st->settings, st->paths, detected);
        if (detected && st->model->gameDirOk()) st->model->setGameDir(*detected); // stored like a user choice
        st->ui = std::make_unique<Launcher>(*st->model);
        if (ctx.renderer) {
            st->ui->attach(ctx.renderer);
            // Backend comparisons: the GPU line differs per backend by design.
            if (a.value("hide_device", false)) st->model->setDeviceInfo("", "", ctx.renderer->capabilities().maxAnisotropy);
            ctx.drawFrame = [ui = st->ui.get()](render::IRenderer&) {
                int w = 0, h = 0;
                windowPixelSize(w, h);
                ui->frame(w, h);
            };
        }
        const bool ok = st->model->gameDirOk();
        ctx.scratch["launcher"] = st;
        return StepResult::pass(std::format("settings in {}; game dir {}", dir.string(), ok ? "usable" : "not set"));
    });
    devtools::registerOp("launcher_set", [](Context& ctx, const json& a) {
        HR_LAUNCHER_STATE
        std::string err;
        auto f = field(a, err);
        if (!f) return StepResult::fail(err);
        const std::string v = jsonText(a.value("value", json("")));
        const bool ok = *f == Field::GameDir ? st->ui->setGameDir(v) : st->model->set(*f, v);
        if (!ok) return StepResult::fail(std::format("{} = '{}' rejected", fieldId(*f), v));
        return StepResult::pass(std::format("{} = {}", fieldId(*f), st->model->valueLabel(*f)));
    });
    devtools::registerOp("launcher_cycle", [](Context& ctx, const json& a) {
        HR_LAUNCHER_STATE
        std::string err;
        auto f = field(a, err);
        if (!f) return StepResult::fail(err);
        for (int i = 0, n = a.value("times", 1); i < n; ++i)
            if (!st->model->cycle(*f, a.value("dir", 1))) return StepResult::fail("not a choice field");
        return StepResult::pass(std::format("{} = {}", fieldId(*f), st->model->valueLabel(*f)));
    });
    // {"x","y"} canvas (800x600) or {"field"}: the centre of that item's "+" (rows) / whole rect (buttons).
    devtools::registerOp("launcher_click", [](Context& ctx, const json& a) {
        HR_LAUNCHER_STATE
        int x = a.value("x", -1), y = a.value("y", -1);
        if (a.contains("field")) {
            std::string err;
            auto f = field(a, err);
            if (!f) return StepResult::fail(err);
            st->ui->hover(0, 0); // builds the layout
            for (const auto& it : st->ui->layout())
                if (it.field == *f) {
                    const auto& r = it.plus.w > 0 && !a.value("minus", false) ? it.plus : (it.plus.w > 0 ? it.minus : it.rect);
                    x = r.x + r.w / 2;
                    y = r.y + r.h / 2;
                }
        }
        if (!st->ui->click(x, y, a.value("right", false))) return StepResult::fail(std::format("nothing at {},{}", x, y));
        return StepResult::pass(std::format("click {},{}", x, y));
    });
    devtools::registerOp("launcher_key", [](Context& ctx, const json& a) {
        HR_LAUNCHER_STATE
        const std::string k = a.value("key", "");
        const SDL_Keycode code = SDL_GetKeyFromName(k.c_str());
        if (code == SDLK_UNKNOWN) return StepResult::fail("unknown key " + k);
        for (int i = 0, n = a.value("times", 1); i < n; ++i) st->ui->key(code);
        const auto sel = st->ui->selected();
        return StepResult::pass(std::format("{} -> selected {}", k, sel ? fieldId(*sel) : "none"));
    });
    devtools::registerOp("launcher_activate", [](Context& ctx, const json& a) {
        HR_LAUNCHER_STATE
        std::string err;
        auto f = field(a, err);
        if (!f) return StepResult::fail(err);
        st->ui->activate(*f);
        return StepResult::pass(std::format("result {} {}", resultName(st->ui->result()), st->ui->message()));
    });
    // {"from": "<.iso|.zip|dir>", "dest": "out dir", "timeout": seconds}: the Import ISO/ZIP button's worker import,
    // polled like frame() does until it finishes; passes when the imported folder became the game folder.
    devtools::registerOp("launcher_import_cd", [](Context& ctx, const json& a) {
        HR_LAUNCHER_STATE
        const fs::path dest = ctx.resolveOutput(a.value("dest", "launcher_import_cd"));
        std::error_code ec;
        fs::remove_all(dest, ec);
        if (!st->ui->startImport(ctx.resolveInput(a.value("from", "")), dest)) return StepResult::fail("import running");
        const Uint64 end = SDL_GetTicks() + static_cast<Uint64>(a.value("timeout", 120)) * 1000;
        while (st->ui->importing() && SDL_GetTicks() < end) {
            SDL_Delay(20);
            st->ui->pollImport();
        }
        if (st->ui->importing()) return StepResult::fail("import timed out: " + st->ui->message());
        if (!st->model->gameDirOk() || st->model->value(Field::GameDir) != dest.string())
            return StepResult::fail(st->ui->message());
        return StepResult::pass(st->ui->message());
    });
    devtools::registerOp("launcher_import", [](Context& ctx, const json& a) {
        HR_LAUNCHER_STATE
        return StepResult::pass(st->model->importSaves(ctx.resolveInput(a.value("from", ""))));
    });
    // {"field", "value"} (choice id) or {"result": "launch"}.
    devtools::registerOp("launcher_expect", [](Context& ctx, const json& a) {
        HR_LAUNCHER_STATE
        if (a.contains("result")) {
            const std::string want = a["result"], got = resultName(st->ui->result());
            return want == got ? StepResult::pass("result " + got) : StepResult::fail("result " + got + ", want " + want);
        }
        std::string err;
        auto f = field(a, err);
        if (!f) return StepResult::fail(err);
        const std::string want = jsonText(a.value("value", json(""))), got = st->model->value(*f);
        if (got != want) return StepResult::fail(std::format("{} is '{}', want '{}'", fieldId(*f), got, want));
        return StepResult::pass(std::format("{} = {}", fieldId(*f), got));
    });
    // {"file": "settings.json", "pointer": "/renderer/backend", "equals": "vulkan"} or
    // {"file": "SETTINGS.CFG", "option": 8, "equals": 1} or {"file": "input.json", "pointer": ..., "equals": ...}.
    devtools::registerOp("launcher_expect_file", [](Context& ctx, const json& a) {
        HR_LAUNCHER_STATE
        const std::string file = a.value("file", "settings.json");
        if (file == "SETTINGS.CFG") {
            save::GameOptions o = save::GameOptions::defaults();
            const fs::path p = st->paths.saveDir / save::kSettingsFile;
            if (!fs::exists(p) || !o.load(p)) return StepResult::fail("cannot read " + p.string());
            const int opt = a.value("option", 0);
            const auto want = a.value("equals", 0u), got = o.get(opt);
            if (got != want) return StepResult::fail(std::format("option {} is {}, want {}", opt, got, want));
            return StepResult::pass(std::format("SETTINGS.CFG option {} = {}", opt, got));
        }
        const fs::path p = file == "input.json" ? st->paths.inputConfig : st->paths.settings;
        std::ifstream in(p);
        if (!in) return StepResult::fail("cannot read " + p.string());
        const json j = json::parse(in, nullptr, false);
        const json::json_pointer ptr(a.value("pointer", ""));
        if (j.is_discarded() || !j.contains(ptr)) return StepResult::fail(file + " has no " + ptr.to_string());
        const json& got = j.at(ptr);
        const json& want = a["equals"];
        const bool same = got.is_number() && want.is_number() ? std::abs(got.get<double>() - want.get<double>()) < 1e-4
                                                              : got == want;
        if (!same) return StepResult::fail(std::format("{}{} is {}, want {}", file, ptr.to_string(), got.dump(), want.dump()));
        return StepResult::pass(std::format("{}{} = {}", file, ptr.to_string(), got.dump()));
    });
    // A new model from the files on disk shows the same values as the live one (persistence round trip).
    devtools::registerOp("launcher_reload", [](Context& ctx, const json&) {
        HR_LAUNCHER_STATE
        core::Settings s;
        std::string err;
        if (!core::loadSettings(st->paths.settings, s, err)) return StepResult::fail("settings.json: " + err);
        Model fresh(s, st->paths);
        std::string diff;
        for (int i = 0; i < kFieldCount; ++i) {
            const auto f = static_cast<Field>(i);
            if (isButton(f) || f == Field::AudioDevice) continue; // device names depend on the machine
            if (fresh.value(f) != st->model->value(f))
                diff += std::format(" {}: '{}' vs '{}'", fieldId(f), fresh.value(f), st->model->value(f));
        }
        return diff.empty() ? StepResult::pass("all launcher values persisted") : StepResult::fail("lost:" + diff);
    });
}

} // namespace hr::launcher
